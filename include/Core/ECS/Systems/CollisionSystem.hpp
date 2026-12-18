#pragma once

/**
 * @file CollisionSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de detección de colisiones analíticas, raycast, swept-sphere y triggers.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/ColliderComponent.hpp"
#include "Core/ECS/Components/TriggerComponent.hpp"
#include "Core/ECS/Components/KinematicCharacterComponent.hpp"

namespace Neleo {

/**
 * @brief Resultado de consulta analítica de raycast contra primitivas de colisión.
 */
struct RaycastHit {
    bool hit{false};                     ///< true si el rayo impactó contra la primitiva.
    float distance{0.0f};                ///< Distancia desde el origen del rayo hasta el punto de impacto.
    Point3D point{0.0f, 0.0f, 0.0f};     ///< Punto de impacto en espacio de mundo.
    Point3D normal{0.0f, 1.0f, 0.0f};    ///< Normal unitaria de la superficie en el punto de impacto.
};

/**
 * @brief Resultado de consulta continua CCD (Swept Sphere).
 */
struct SweptSphereHit {
    bool hit{false};                          ///< true si la esfera barrida colisionó en el intervalo [0, 1].
    float toi{1.0f};                          ///< Tiempo de impacto normalizado (Time of Impact) en [0, 1].
    Point3D contactPoint{0.0f, 0.0f, 0.0f};   ///< Punto de contacto en espacio de mundo.
    Point3D contactNormal{0.0f, 1.0f, 0.0f};  ///< Normal unitaria de contacto apuntando hacia el exterior.
};

/**
 * @brief Sistema ECS de Detección y Resolución de Colisiones y Triggers (CollisionSystem).
 * 
 * @author Wii U Game Engine Architecture Team
 * @date Noviembre 2026 (Hito 116 & 119)
 * 
 * @par Fundamentos Matemáticos y Literatura de Referencia:
 * 1. **Christer Ericson** (*Real-Time Collision Detection*, Morgan Kaufmann 2004):
 *    - Cap. 4.3.1: "Testing Intersecting Spheres".
 *    - Cap. 5.1.3: "Closest Point on AABB to Point" & "Testing Sphere Against AABB".
 *    - Cap. 7.1: "Minimum Translation Vector (MTV) Penetration Resolution".
 * 2. **James Arvo** (*Graphics Gems*, Academic Press 1990):
 *    - "A Simple Method for Box-Sphere Intersection Testing" (Clamping analítico por coordenadas ortogonales).
 * 3. **Jason Gregory** (*Game Engine Architecture*, 3ª Edición):
 *    - Cap. 13.5: "Kinematic Character Controllers & Tangential Slide Response"
 *      (v' = v - (v · n)n).
 *    - Cap. 13.7 & 16: "Trigger Volumes & Edge-Triggered State Machines".
 * 
 * @par Invariantes de Rendimiento y Silicio:
 * - **Cero Asignaciones de Memoria:** 0 bytes `malloc`/`new` por fotograma en bucle a 60 FPS.
 * - **Estabilidad Numérica:** Guarda defensiva contra divisiones por cero en vectores normales nulos.
 * - **Deslizamiento Suave:** Resuelve la expulsión y cancela la componente normal de velocidad evitando atascos en esquinas.
 */
class CollisionSystem {
public:
    /**
     * @brief Ejecuta el pase por frame de resolución física de penetración y evaluación de triggers sobre el mundo ECS.
     * 
     * @param world Referencia al mundo `ECSWorld` activo.
     * @param dt Delta time en segundos transcurridos desde el último frame (~0.0166s).
     */
    static void Update(ECSWorld& world, float dt) noexcept;

    /**
     * @brief Prueba analítica exacta de intersección Esfera contra Esfera.
     * 
     * @author Christer Ericson (Real-Time Collision Detection, Cap. 4.3.1)
     * @param centerA Centro tridimensional de la primera esfera en espacio de mundo.
     * @param radiusA Radio métrico de la primera esfera (rA > 0).
     * @param centerB Centro tridimensional de la segunda esfera.
     * @param radiusB Radio métrico de la segunda esfera (rB > 0).
     * @param[out] outNormal Vector normal unitario de contacto apuntando desde B hacia A.
     * @param[out] outPenetration Profundidad de penetración escalar (rA + rB) - ||cA - cB||.
     * @return true si las esferas se solapan o intersectan; false si están separadas.
     */
    static bool IntersectSphereSphere(const Point3D& centerA, float radiusA,
                                      const Point3D& centerB, float radiusB,
                                      Point3D& outNormal, float& outPenetration) noexcept;

    /**
     * @brief Prueba analítica de intersección Esfera contra Caja AABB.
     * 
     * @author James Arvo (Graphics Gems 1990) / Christer Ericson (Cap. 5.1.3)
     * @param sphereCenter Centro tridimensional de la esfera en espacio de mundo.
     * @param sphereRadius Radio métrico de la esfera (r > 0).
     * @param boxMin Esquina mínima (min_x, min_y, min_z) de la caja AABB.
     * @param boxMax Esquina máxima (max_x, max_y, max_z) de la caja AABB.
     * @param[out] outNormal Vector normal unitario de expulsión (MTV) apuntando hacia el exterior del AABB.
     * @param[out] outPenetration Magnitud de penetración resuelta en metros.
     * @return true si la esfera penetra o toca el volumen del AABB; false si es completamente externa.
     * 
     * @note Maneja analíticamente tanto el caso exterior (la esfera colisiona con una cara, arista o vértice)
     * como el caso interior crítico (el centro de la esfera está dentro del AABB, expulsando por la cara más próxima).
     */
    static bool IntersectSphereAABB(const Point3D& sphereCenter, float sphereRadius,
                                    const Point3D& boxMin, const Point3D& boxMax,
                                    Point3D& outNormal, float& outPenetration) noexcept;

    /**
     * @brief Prueba analítica de intersección Esfera contra Caja Orientada (OBB).
     *
     * Transforma el centro de la esfera al espacio local del OBB, delega en `IntersectSphereAABB`
     * y rota la normal MTV resultante al espacio de mundo.
     *
     * @param sphereCenter Centro tridimensional de la esfera en espacio de mundo.
     * @param sphereRadius Radio métrico de la esfera (r > 0).
     * @param obbCenter Centro del OBB en espacio de mundo.
     * @param obbHalfExtents Semiextensiones locales del OBB.
     * @param obbOrientation Cuaternión de orientación del OBB.
     * @param[out] outNormal Vector normal unitario de expulsión (MTV) apuntando desde el OBB hacia la esfera.
     * @param[out] outPenetration Magnitud de penetración resuelta en metros.
     * @return true si hay solapamiento geométrico; false en caso contrario.
     */
    [[nodiscard]] static bool IntersectSphereOBB(const Point3D& sphereCenter, float sphereRadius,
                                                 const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                                 const Quaternion& obbOrientation,
                                                 Point3D& outNormal, float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha OBB contra OBB mediante Teorema de Ejes Separadores (SAT 15 ejes).
     *
     * Evalúa los 3 ejes de A, los 3 ejes de B y los 9 productos cruz Ai x Bj con salida
     * temprana al primer eje separador y guarda anti-paralelismo.
     *
     * @param centerA Centro del OBB A en espacio de mundo.
     * @param halfExtA Semiextensiones locales del OBB A.
     * @param orientA Orientación del OBB A.
     * @param centerB Centro del OBB B en espacio de mundo.
     * @param halfExtB Semiextensiones locales del OBB B.
     * @param orientB Orientación del OBB B.
     * @param[out] outNormal Vector normal unitario MTV apuntando desde B hacia A.
     * @param[out] outPenetration Profundidad de penetración mínima en metros.
     * @return true si ambos OBB intersectan; false si existe eje separador.
     */
    [[nodiscard]] static bool IntersectOBBOBB(const Point3D& centerA, const Point3D& halfExtA,
                                              const Quaternion& orientA,
                                              const Point3D& centerB, const Point3D& halfExtB,
                                              const Quaternion& orientB,
                                              Point3D& outNormal, float& outPenetration) noexcept;

    /**
     * @brief Prueba estrecha OBB contra AABB mediante SAT.
     * @param obbCenter Centro del OBB en espacio de mundo.
     * @param obbHalfExtents Semiextensiones locales del OBB.
     * @param obbOrientation Orientación del OBB.
     * @param aabbMin Esquina mínima de la caja AABB.
     * @param aabbMax Esquina máxima de la caja AABB.
     * @param[out] outNormal Vector normal unitario MTV apuntando desde el AABB hacia el OBB.
     * @param[out] outPenetration Profundidad de penetración mínima en metros.
     * @return true si intersectan; false en caso contrario.
     */
    [[nodiscard]] static bool IntersectOBBAABB(const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                               const Quaternion& obbOrientation,
                                               const Point3D& aabbMin, const Point3D& aabbMax,
                                               Point3D& outNormal, float& outPenetration) noexcept;

    /**
     * @brief Raycast analítico por método de slabs en espacio local del OBB.
     *
     * Maneja rayos paralelos a caras y origen interior (`distance = 0.0f`).
     *
     * @param rayOrigin Origen del rayo en espacio de mundo.
     * @param rayDir Dirección normalizada del rayo.
     * @param maxDist Distancia máxima de evaluación.
     * @param obbCenter Centro del OBB en espacio de mundo.
     * @param obbHalfExtents Semiextensiones locales del OBB.
     * @param obbOrientation Orientación del OBB.
     * @param[out] outHit Resultado del impacto si existe intersección.
     * @return true si el rayo impactó el OBB dentro de maxDist; false en caso contrario.
     */
    [[nodiscard]] static bool RaycastOBB(const Point3D& rayOrigin, const Point3D& rayDir, float maxDist,
                                         const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                         const Quaternion& obbOrientation,
                                         RaycastHit& outHit) noexcept;

    /**
     * @brief Prueba continua CCD (Swept Sphere vs AABB) con cálculo de TOI en [0, 1].
     * @param startCenter Posición inicial del centro de la esfera.
     * @param endCenter Posición final del centro de la esfera.
     * @param radius Radio de la esfera.
     * @param boxMin Esquina mínima de la caja AABB.
     * @param boxMax Esquina máxima de la caja AABB.
     * @param[out] outHit Resultado continuo con tiempo y normal de impacto.
     * @return true si ocurrió impacto en [0, 1]; false en caso contrario.
     */
    [[nodiscard]] static bool SweepSphereAABB(const Point3D& startCenter,
                                              const Point3D& endCenter,
                                              float radius,
                                              const Point3D& boxMin,
                                              const Point3D& boxMax,
                                              SweptSphereHit& outHit) noexcept;

    /**
     * @brief Prueba continua CCD (Swept Sphere vs OBB) en espacio local del OBB.
     * @param startCenter Posición inicial del centro de la esfera.
     * @param endCenter Posición final del centro de la esfera.
     * @param radius Radio de la esfera.
     * @param obbCenter Centro del OBB en espacio de mundo.
     * @param obbHalfExtents Semiextensiones locales del OBB.
     * @param obbOrientation Orientación del OBB.
     * @param[out] outHit Resultado continuo con tiempo y normal de impacto.
     * @return true si ocurrió impacto en [0, 1]; false en caso contrario.
     */
    [[nodiscard]] static bool SweepSphereOBB(const Point3D& startCenter,
                                             const Point3D& endCenter,
                                             float radius,
                                             const Point3D& obbCenter,
                                             const Point3D& obbHalfExtents,
                                             const Quaternion& obbOrientation,
                                             SweptSphereHit& outHit) noexcept;
};

} // namespace Neleo
