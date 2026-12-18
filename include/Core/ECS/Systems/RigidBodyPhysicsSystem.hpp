#pragma once

/**
 * @file RigidBodyPhysicsSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de simulación de cuerpos rígidos 3D con broadphase y solver secuencial.
 */

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/ColliderComponent.hpp"
#include "Core/ECS/Components/RigidBodyComponent.hpp"
#include "Core/ECS/Components/KinematicCharacterComponent.hpp"
#include "Core/Physics/SpatialHashGrid.hpp"

namespace Neleo {

/**
 * @brief Contacto físico generado en la fase estrecha entre dos entidades rígidas o estáticas.
 * Almacena impulsos acumulados para Sequential Impulses con fricción de Coulomb (Erin Catto GDC).
 */
struct RigidBodyContact {
    Entity entityA{Entity::Null};             ///< Primera entidad involucrada en el contacto.
    Entity entityB{Entity::Null};             ///< Segunda entidad involucrada en el contacto.
    int16_t proxyIdxA{-1};                  ///< Índice cacheado O(1) en m_proxies para evitar búsqueda lineal en solver.
    int16_t proxyIdxB{-1};                  ///< Índice cacheado O(1) en m_proxies para entityB.
    Point3D normal{0.0f, 1.0f, 0.0f};       ///< Vector unitario normal que apunta desde A hacia B.
    Point3D contactPoint{0.0f, 0.0f, 0.0f}; ///< Punto representativo de contacto en coordenadas de mundo.
    float penetration{0.0f};                ///< Profundidad de interpenetración métrica (>= 0).
    float normalImpulseSum{0.0f};           ///< Impulso normal acumulado (clamping >= 0).
    float tangentImpulseSum1{0.0f};         ///< Impulso tangencial acumulado eje 1 (fricción).
    float tangentImpulseSum2{0.0f};         ///< Impulso tangencial acumulado eje 2 (fricción).
};

/**
 * @brief Clasificación de articulaciones y restricciones físicas entre cuerpos rígidos.
 */
enum class PhysicsConstraintType : uint8_t {
    Distance      = 0, ///< Restricción de distancia XPBD entre dos anclajes (cadenas, barras).
    BallSocketPin = 1, ///< Junta esférica/anclaje puntual (péndulos, pivotes, ragdolls).
    Spring        = 2, ///< Muelle elástico amortiguado (Ley de Hooke + amortiguamiento viscoso).
    Hinge         = 3  ///< Articulación de bisagra (pivote 3D + alineación de eje + límites angulares opcionales).
};

/**
 * @brief Restricción bilateral o elástica entre entityA y entityB (o mundo si entityB == Entity::Null).
 */
struct PhysicsConstraint {
    PhysicsConstraintType type{PhysicsConstraintType::Distance}; ///< Tipo de restricción o articulación física.
    Entity entityA{Entity::Null};           ///< Primera entidad restringida.
    Entity entityB{Entity::Null};           ///< Si es Entity::Null, localAnchorB representa la posición fija en mundo.
    Point3D localAnchorA{0.0f, 0.0f, 0.0f}; ///< Desplazamiento en espacio local de entityA.
    Point3D localAnchorB{0.0f, 0.0f, 0.0f}; ///< Desplazamiento en espacio local de entityB (o mundo si entityB es inválido).
    Point3D localAxisA{0.0f, 1.0f, 0.0f};   ///< Eje local de bisagra en entityA (normalizado).
    Point3D localAxisB{0.0f, 1.0f, 0.0f};   ///< Eje local de bisagra en entityB o mundo.
    Point3D localRefAxisA{1.0f, 0.0f, 0.0f}; ///< Eje de referencia ortogonal a localAxisA para medir ángulo de giro.
    Point3D localRefAxisB{1.0f, 0.0f, 0.0f}; ///< Eje de referencia ortogonal a localAxisB.
    float restLength{1.0f};                 ///< Longitud de reposo para restricciones Distance y Spring.
    float compliance{0.0f};                 ///< Inversa de rigidez XPBD (0.0 = unión rígida).
    float stiffness{40.0f};                 ///< Constante elástica k para Spring (N/m).
    float damping{4.0f};                    ///< Amortiguamiento viscoso c para Spring (N*s/m).
    bool enableLimits{false};               ///< true para restringir el giro de Hinge a [minAngleRad, maxAngleRad].
    float minAngleRad{-3.14159265f};        ///< Límite angular inferior en radianes.
    float maxAngleRad{3.14159265f};         ///< Límite angular superior en radianes.
    bool active{true};                      ///< Indica si la restricción está activa en el solver.

    /**
     * @brief Factoría para construir una restricción Hinge (bisagra) con ejes ortogonales de referencia.
     * @param bodyA Primera entidad participante.
     * @param bodyB Segunda entidad participante (o Entity::Invalid() para anclaje al mundo).
     * @param anchorA Punto de anclaje local en bodyA.
     * @param anchorB Punto de anclaje local en bodyB (o en mundo si bodyB es inválida).
     * @param axisA Eje de giro local en bodyA.
     * @param axisB Eje de giro local en bodyB.
     * @param useLimits Habilita límites angulares de giro.
     * @param minRad Ángulo mínimo permitido en radianes.
     * @param maxRad Ángulo máximo permitido en radianes.
     * @param constraintCompliance Elasticidad (compliance) de la restricción.
     * @return Estructura PhysicsConstraint configurada como bisagra.
     */
    [[nodiscard]] static PhysicsConstraint MakeHinge(Entity bodyA,
                                                     Entity bodyB,
                                                     const Point3D& anchorA,
                                                     const Point3D& anchorB,
                                                     const Point3D& axisA,
                                                     const Point3D& axisB,
                                                     bool useLimits = false,
                                                     float minRad = -3.14159265f,
                                                     float maxRad = 3.14159265f,
                                                     float constraintCompliance = 0.0f) noexcept {
        auto computeOrtho = [](const Point3D& axis) noexcept -> Point3D {
            const Point3D n = axis.Normalized();
            const Point3D candidate = (std::abs(n.x) < 0.9f) ? Point3D{1.0f, 0.0f, 0.0f} : Point3D{0.0f, 0.0f, 1.0f};
            return Point3D::Cross(n, candidate).Normalized();
        };

        PhysicsConstraint c{};
        c.type = PhysicsConstraintType::Hinge;
        c.entityA = bodyA;
        c.entityB = bodyB;
        c.localAnchorA = anchorA;
        c.localAnchorB = anchorB;
        c.localAxisA = axisA.Normalized();
        c.localAxisB = axisB.Normalized();
        c.localRefAxisA = computeOrtho(c.localAxisA);
        c.localRefAxisB = computeOrtho(c.localAxisB);
        c.enableLimits = useLimits;
        c.minAngleRad = (minRad <= maxRad) ? minRad : maxRad;
        c.maxAngleRad = (minRad <= maxRad) ? maxRad : minRad;
        c.compliance = constraintCompliance;
        c.active = true;
        return c;
    }
};

/**
 * @brief Métricas instantáneas de rendimiento y estado del solver físico (Cap. 14).
 */
struct PhysicsTelemetry {
    uint32_t activeBodies{0};       ///< Número de cuerpos dinámicos activos (despiertos).
    uint32_t sleepingBodies{0};     ///< Número de cuerpos en estado de hibernación.
    uint32_t activeContacts{0};     ///< Número de contactos resueltos en el último paso.
    uint32_t activeConstraints{0};  ///< Número de restricciones activas en el último paso.
    uint32_t solverIterations{8};   ///< Iteraciones configuradas del solver secuencial de impulsos.
    uint32_t substeps{2};           ///< Subpasos configurados por frame.
};

/**
 * @brief Subsistema completo de dinámica de cuerpos rígidos, restricciones y personajes.
 *
 * Implementación Data-Oriented C++20 sin asignaciones dinámicas por frame (0 heap allocs):
 * - Sub-stepping fijo con integración Semi-Implicit Euler e integración de cuaterniones SO(3).
 * - Detección estrecha analítica: Sphere-Sphere, Sphere-AABB y AABB-AABB (SAT 3 ejes).
 * - Solver iterativo Sequential Impulses (Erin Catto) con fricción de Coulomb y Baumgarte stabilization.
 * - Restricciones posicionales XPBD (Distance, BallSocketPin) y muelles elásticos (Hooke + Damping).
 * - Hibernación automática (Sleeping / Island Deactivation) y acoplamiento bidireccional con KCC.
 */
class RigidBodyPhysicsSystem {
public:
    static constexpr size_t MAX_BODY_PROXIES = 128; ///< Capacidad máxima de proxies de cuerpos por paso.
    static constexpr size_t MAX_CONTACTS     = 256; ///< Capacidad máxima de contactos simultáneos.
    static constexpr size_t MAX_CONSTRAINTS  = 64;  ///< Capacidad máxima de restricciones simultáneas.

    /** @brief Constructor por defecto. */
    RigidBodyPhysicsSystem() = default;

    /**
     * @brief Avanza los personajes cinemáticos (KCC) sobre un plano de laboratorio en groundY
     *        antes del acoplamiento bidireccional con cuerpos rígidos.
     * @param world Mundo ECS con los personajes cinemáticos.
     * @param dt Paso de tiempo en segundos.
     * @param groundY Altura del plano de suelo de laboratorio.
     */
    static void UpdateKinematicCharactersFlat(ECSWorld& world, float dt, float groundY = 0.0f) noexcept;

    /**
     * @brief Avanza la simulación física sobre el mundo ECS usando sub-stepping e impulsos secuenciales.
     * @param world Mundo ECS con los cuerpos rígidos y colisionadores.
     * @param dt Paso de tiempo en segundos.
     */
    void Update(ECSWorld& world, float dt) noexcept;

    /**
     * @brief Elimina todas las restricciones y contactos activos almacenados.
     */
    void Clear() noexcept;

    /**
     * @brief Registra una restricción (distancia, pivote esférico o muelle) en el buffer pre-alocado.
     * @param constraint Restricción física a registrar.
     * @return Índice de restricción si se registró correctamente, o -1 si la capacidad está llena.
     */
    int32_t AddConstraint(const PhysicsConstraint& constraint) noexcept;

    /**
     * @brief Despierta todos los cuerpos rígidos dinámicos del mundo (útil al alterar gravedad o reiniciar).
     * @param world Mundo ECS cuyos cuerpos se despertarán.
     */
    static void WakeAllBodies(ECSWorld& world) noexcept;

    /**
     * @brief Aplica una onda expansiva radial impulsiva sobre todos los cuerpos dinámicos dentro de un radio.
     * @param world Mundo ECS sobre el que aplicar la explosión.
     * @param center Centro de la explosión en espacio de mundo.
     * @param radius Radio máximo de afectación en metros.
     * @param peakImpulse Impulso máximo en el centro de la explosión.
     * @param upwardBoost Impulso vertical adicional para elevar cuerpos.
     */
    static void ApplyRadialExplosion(ECSWorld& world,
                                     const Point3D& center,
                                     float radius,
                                     float peakImpulse,
                                     float upwardBoost = 0.35f) noexcept;

    /**
     * @brief Prueba estrecha AABB vs AABB (SAT 3 ejes de mínima penetración) con punto de contacto.
     * @param centerA Centro del primer AABB.
     * @param halfExtA Semiejes del primer AABB.
     * @param centerB Centro del segundo AABB.
     * @param halfExtB Semiejes del segundo AABB.
     * @param outNormalAB Normal de separación desde A hacia B.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectAABBAABB(const Point3D& centerA, const Point3D& halfExtA,
                                                const Point3D& centerB, const Point3D& halfExtB,
                                                Point3D& outNormalAB,
                                                Point3D& outContactPoint,
                                                float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha Esfera vs Esfera con cálculo de punto de contacto.
     * @param centerA Centro de la primera esfera.
     * @param radiusA Radio de la primera esfera.
     * @param centerB Centro de la segunda esfera.
     * @param radiusB Radio de la segunda esfera.
     * @param outNormalAB Normal de separación desde A hacia B.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectSphereSphere(const Point3D& centerA, float radiusA,
                                                    const Point3D& centerB, float radiusB,
                                                    Point3D& outNormalAB,
                                                    Point3D& outContactPoint,
                                                    float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha Esfera vs AABB con normal desde la esfera (A) hacia la caja (B).
     * @param sphereCenter Centro de la esfera.
     * @param sphereRadius Radio de la esfera.
     * @param boxCenter Centro del AABB.
     * @param boxHalfExtents Semiejes del AABB.
     * @param outNormalAB Normal de separación desde la esfera hacia el AABB.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectSphereAABB(const Point3D& sphereCenter, float sphereRadius,
                                                  const Point3D& boxCenter, const Point3D& boxHalfExtents,
                                                  Point3D& outNormalAB,
                                                  Point3D& outContactPoint,
                                                  float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha Esfera vs OBB con normal desde la esfera (A) hacia el OBB (B).
     * @param sphereCenter Centro de la esfera.
     * @param sphereRadius Radio de la esfera.
     * @param obbCenter Centro del OBB.
     * @param obbHalfExtents Semiejes del OBB.
     * @param obbOrientation Orientación del OBB.
     * @param outNormalAB Normal de separación desde la esfera hacia el OBB.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectSphereOBB(const Point3D& sphereCenter, float sphereRadius,
                                                 const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                                 const Quaternion& obbOrientation,
                                                 Point3D& outNormalAB,
                                                 Point3D& outContactPoint,
                                                 float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha OBB vs OBB (SAT 15 ejes) con normal desde A hacia B.
     * @param centerA Centro del primer OBB.
     * @param halfExtA Semiejes del primer OBB.
     * @param orientA Orientación del primer OBB.
     * @param centerB Centro del segundo OBB.
     * @param halfExtB Semiejes del segundo OBB.
     * @param orientB Orientación del segundo OBB.
     * @param outNormalAB Normal de separación desde A hacia B.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectOBBOBB(const Point3D& centerA, const Point3D& halfExtA,
                                              const Quaternion& orientA,
                                              const Point3D& centerB, const Point3D& halfExtB,
                                              const Quaternion& orientB,
                                              Point3D& outNormalAB,
                                              Point3D& outContactPoint,
                                              float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha OBB vs AABB con normal desde OBB (A) hacia AABB (B).
     * @param obbCenter Centro del OBB.
     * @param obbHalfExtents Semiejes del OBB.
     * @param obbOrientation Orientación del OBB.
     * @param aabbCenter Centro del AABB.
     * @param aabbHalfExtents Semiejes del AABB.
     * @param outNormalAB Normal de separación desde el OBB hacia el AABB.
     * @param outContactPoint Punto de contacto estimado en espacio de mundo.
     * @param outPenetration Profundidad de penetración.
     * @return true si existe intersección.
     */
    [[nodiscard]] static bool IntersectOBBAABB(const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                               const Quaternion& obbOrientation,
                                               const Point3D& aabbCenter, const Point3D& aabbHalfExtents,
                                               Point3D& outNormalAB,
                                               Point3D& outContactPoint,
                                               float& outPenetration) noexcept;

    /**
     * @brief Establece el vector de aceleración gravitacional del mundo físico.
     * @param gravity Vector de gravedad en m/s².
     */
    void SetGravity(const Point3D& gravity) noexcept { m_gravity = gravity; }

    /**
     * @brief Obtiene el vector de gravedad actual.
     * @return Referencia constante al vector de gravedad.
     */
    [[nodiscard]] const Point3D& GetGravity() const noexcept { return m_gravity; }

    /**
     * @brief Configura el número de iteraciones del solver de impulsos (acotado a [1, 24]).
     * @param iterations Número de iteraciones por subpaso.
     */
    void SetSolverIterations(uint32_t iterations) noexcept {
        m_solverIterations = (iterations > 0U && iterations <= 24U) ? iterations : 8U;
    }

    /**
     * @brief Configura el número de subpasos de integración por frame (acotado a [1, 8]).
     * @param substeps Número de subpasos.
     */
    void SetSubsteps(uint32_t substeps) noexcept {
        m_substeps = (substeps > 0U && substeps <= 8U) ? substeps : 2U;
    }

    /**
     * @brief Obtiene la telemetría instantánea del último paso de simulación.
     * @return Referencia constante a PhysicsTelemetry.
     */
    [[nodiscard]] const PhysicsTelemetry& GetTelemetry() const noexcept { return m_telemetry; }

    /**
     * @brief Obtiene el número de contactos activos generados en el último paso.
     * @return Cantidad de contactos.
     */
    [[nodiscard]] size_t GetContactCount() const noexcept { return m_contactCount; }

    /**
     * @brief Obtiene el arreglo de contactos del último paso.
     * @return Puntero constante al arreglo de contactos.
     */
    [[nodiscard]] const RigidBodyContact* GetContacts() const noexcept { return m_contacts.data(); }

    /**
     * @brief Obtiene el número de restricciones registradas.
     * @return Cantidad de restricciones.
     */
    [[nodiscard]] size_t GetConstraintCount() const noexcept { return m_constraintCount; }

    /**
     * @brief Obtiene el arreglo de restricciones registradas.
     * @return Puntero constante al arreglo de restricciones.
     */
    [[nodiscard]] const PhysicsConstraint* GetConstraints() const noexcept { return m_constraints.data(); }

private:
    struct BodyProxy {
        Entity entity{Entity::Null};
        TransformComponent* transform{nullptr};
        ColliderComponent* collider{nullptr};
        RigidBodyComponent* rigidBody{nullptr};
        bool isDynamic{false};
        bool isStaticImmovable{true};
    };

    void BuildProxyList(ECSWorld& world) noexcept;
    [[nodiscard]] int32_t FindProxyIndex(Entity entity) const noexcept;
    void ApplySpringForces(float dt) noexcept;
    void IntegrateVelocities(float dt) noexcept;
    void GenerateContacts() noexcept;
    void ResolveKCCInteractions(ECSWorld& world, float dt) noexcept;
    void SolveVelocityContacts(float dt) noexcept;
    void SolveXPBDConstraints(float dt) noexcept;
    void IntegratePositions(float dt) noexcept;
    void UpdateSleepingAndClearAccumulators(ECSWorld& world, float dt) noexcept;

    Point3D m_gravity{0.0f, -9.81f, 0.0f};
    uint32_t m_solverIterations{8};
    uint32_t m_substeps{2};

    std::array<BodyProxy, MAX_BODY_PROXIES> m_proxies{};
    size_t m_proxyCount{0};

    std::array<RigidBodyContact, MAX_CONTACTS> m_contacts{};
    size_t m_contactCount{0};

    std::array<PhysicsConstraint, MAX_CONSTRAINTS> m_constraints{};
    size_t m_constraintCount{0};

    // [OPT-275] Rejilla espacial hash Zero-Alloc para fase ancha (Broadphase)
    SpatialHashGrid m_broadphaseGrid{4.0f};

    PhysicsTelemetry m_telemetry{};
};

} // namespace Neleo
