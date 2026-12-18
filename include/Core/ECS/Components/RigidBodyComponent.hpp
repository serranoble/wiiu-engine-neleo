#pragma once

/**
 * @file RigidBodyComponent.hpp
 * @ingroup engine_core
 * @brief Componente de cuerpo rígido 3D con estado inercial, velocidades, fuerzas y fricción.
 */

#include <cstdint>
#include <algorithm>
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Clasificación cinemática del cuerpo rígido dentro del mundo físico.
 * (Jason Gregory, Game Engine Architecture, 3rd Ed., Cap. 14.3 "Rigid Body Dynamics").
 */
enum class RigidBodyMotionType : uint8_t {
    Static    = 0, ///< Masa infinita; nunca integrado ni movido por fuerzas o impulsos.
    Kinematic = 1, ///< Movido explícitamente por lógica o animación; masa infinita ante dinámicos.
    Dynamic   = 2  ///< Simulado completamente por fuerzas, torques, gravedad, contactos y restricciones.
};

/**
 * @brief Componente de cuerpo rígido 3D para simulación física.
 *
 * Almacena estado inercial (masa e inversa de tensor de inercia local), orientación
 * en SO(3) mediante cuaternión, velocidades lineal/angular, acumuladores de fuerza/torque,
 * propiedades de material (restitución y fricción de Coulomb) e hibernación (sleeping).
 */
struct RigidBodyComponent {
    RigidBodyMotionType motionType{RigidBodyMotionType::Dynamic}; ///< Clasificación cinemática del cuerpo.

    float mass{1.0f};                             ///< Masa en kilogramos.
    float invMass{1.0f};                          ///< Inversa de la masa (0.0 para Static/Kinematic).
    Point3D invInertiaLocal{1.0f, 1.0f, 1.0f};    ///< Diagonal inversa del tensor de inercia en espacio local.

    Quaternion orientation{Quaternion::Identity()}; ///< Orientación actual en SO(3).

    Point3D linearVelocity{0.0f, 0.0f, 0.0f};     ///< Velocidad lineal en m/s.
    Point3D angularVelocity{0.0f, 0.0f, 0.0f};    ///< Velocidad angular en rad/s.

    Point3D forceAccum{0.0f, 0.0f, 0.0f};         ///< Acumulador de fuerza lineal en Newtons.
    Point3D torqueAccum{0.0f, 0.0f, 0.0f};        ///< Acumulador de torque en N*m.

    float restitution{0.35f};                     ///< Coeficiente de restitución elástica [0.0, 1.0].
    float friction{0.55f};                        ///< Coeficiente de fricción de Coulomb.
    float linearDamping{0.12f};                   ///< Amortiguamiento lineal.
    float angularDamping{0.25f};                  ///< Amortiguamiento angular.
    float gravityScale{1.0f};                     ///< Factor multiplicador de gravedad.

    float sleepTimer{0.0f};                       ///< Tiempo acumulado en reposo antes de hibernar.
    bool isSleeping{false};                       ///< true si el cuerpo está hibernando.
    bool canSleep{true};                          ///< true si se permite la hibernación automática.
    bool enableCCD{false};                        ///< true para habilitar detección continua de colisiones.
    float ccdMotionThreshold{0.25f};              ///< Umbral de desplazamiento para activar CCD.

    /**
     * @brief Despierta el cuerpo rígido e invalida el contador de hibernación.
     */
    inline void WakeUp() noexcept {
        isSleeping = false;
        sleepTimer = 0.0f;
    }

    /**
     * @brief Aplica una fuerza lineal continua aplicada al centro de masa (Newtons).
     * @param f Vector de fuerza en espacio de mundo.
     */
    inline void ApplyCentralForce(const Point3D& f) noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) return;
        WakeUp();
        forceAccum = forceAccum + f;
    }

    /**
     * @brief Aplica una fuerza en un punto del mundo generando fuerza lineal y torque r x F.
     * @param f Vector de fuerza en espacio de mundo.
     * @param worldPoint Punto de aplicación en espacio de mundo.
     * @param centerOfMass Centro de masa del cuerpo en espacio de mundo.
     */
    inline void ApplyForceAtPoint(const Point3D& f, const Point3D& worldPoint, const Point3D& centerOfMass) noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) return;
        WakeUp();
        forceAccum = forceAccum + f;
        const Point3D r = worldPoint - centerOfMass;
        torqueAccum = torqueAccum + Point3D::Cross(r, f);
    }

    /**
     * @brief Aplica un impulso lineal instantáneo J al centro de masa (N*s).
     * @param j Vector de impulso lineal.
     */
    inline void ApplyLinearImpulse(const Point3D& j) noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) return;
        WakeUp();
        linearVelocity = linearVelocity + (j * invMass);
    }

    /**
     * @brief Aplica un impulso angular instantáneo L en espacio de mundo.
     * @param lWorld Vector de impulso angular en espacio de mundo.
     */
    inline void ApplyAngularImpulse(const Point3D& lWorld) noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) return;
        WakeUp();
        angularVelocity = angularVelocity + ComputeWorldInvInertia(lWorld);
    }

    /**
     * @brief Aplica un impulso instantáneo J en un brazo de palanca rWorld desde el centro de masa.
     * @param j Vector de impulso lineal.
     * @param rWorld Vector de desplazamiento desde el centro de masa hasta el punto de aplicación.
     */
    inline void ApplyImpulseAtOffset(const Point3D& j, const Point3D& rWorld) noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) return;
        WakeUp();
        linearVelocity = linearVelocity + (j * invMass);
        angularVelocity = angularVelocity + ComputeWorldInvInertia(Point3D::Cross(rWorld, j));
    }

    /**
     * @brief Transforma un vector angular desde espacio de mundo a través de I_world^{-1} = R * I_local^{-1} * R^T.
     * @param vWorld Vector angular en espacio de mundo.
     * @return Vector resultante multiplicado por la inercia inversa en mundo.
     */
    [[nodiscard]] inline Point3D ComputeWorldInvInertia(const Point3D& vWorld) const noexcept {
        if (motionType != RigidBodyMotionType::Dynamic || invMass <= 0.0f) {
            return Point3D{0.0f, 0.0f, 0.0f};
        }
        const Quaternion qNorm = orientation.Normalized();
        const Point3D vLocal = qNorm.Conjugate().Rotate(vWorld);
        const Point3D scaledLocal{
            vLocal.x * invInertiaLocal.x,
            vLocal.y * invInertiaLocal.y,
            vLocal.z * invInertiaLocal.z
        };
        return qNorm.Rotate(scaledLocal);
    }

    /**
     * @brief Crea un cuerpo rígido estático (masa e inercia infinitas).
     * @param rest Coeficiente de restitución [0, 1].
     * @param fric Coeficiente de fricción [0, 1.5].
     * @return Instancia configurada como cuerpo estático.
     */
    [[nodiscard]] static RigidBodyComponent MakeStatic(float rest = 0.35f, float fric = 0.65f) noexcept {
        RigidBodyComponent rb;
        rb.motionType = RigidBodyMotionType::Static;
        rb.mass = 0.0f;
        rb.invMass = 0.0f;
        rb.invInertiaLocal = Point3D{0.0f, 0.0f, 0.0f};
        rb.restitution = std::clamp(rest, 0.0f, 1.0f);
        rb.friction = std::clamp(fric, 0.0f, 1.5f);
        rb.canSleep = false;
        return rb;
    }

    /**
     * @brief Crea un cuerpo rígido cinemático (movido por juego/KCC, masa infinita ante cuerpos dinámicos).
     * @param rest Coeficiente de restitución [0, 1].
     * @param fric Coeficiente de fricción [0, 1.5].
     * @return Instancia configurada como cuerpo cinemático.
     */
    [[nodiscard]] static RigidBodyComponent MakeKinematic(float rest = 0.3f, float fric = 0.5f) noexcept {
        RigidBodyComponent rb = MakeStatic(rest, fric);
        rb.motionType = RigidBodyMotionType::Kinematic;
        return rb;
    }

    /**
     * @brief Crea un cuerpo rígido dinámico con tensor de inercia de esfera sólida (I = 2/5 m r^2).
     * @param massVal Masa del cuerpo en kilogramos.
     * @param radius Radio de la esfera en metros.
     * @param rest Coeficiente de restitución [0, 1].
     * @param fric Coeficiente de fricción [0, 1.5].
     * @return Instancia configurada como esfera dinámica.
     */
    [[nodiscard]] static RigidBodyComponent MakeDynamicSphere(float massVal, float radius,
                                                              float rest = 0.45f, float fric = 0.45f) noexcept {
        const float m = (massVal > 0.001f) ? massVal : 1.0f;
        const float r = (radius > 0.01f) ? radius : 0.1f;
        const float inertia = 0.4f * m * r * r;
        const float invI = 1.0f / inertia;

        RigidBodyComponent rb;
        rb.motionType = RigidBodyMotionType::Dynamic;
        rb.mass = m;
        rb.invMass = 1.0f / m;
        rb.invInertiaLocal = Point3D{invI, invI, invI};
        rb.restitution = std::clamp(rest, 0.0f, 1.0f);
        rb.friction = std::clamp(fric, 0.0f, 1.5f);
        return rb;
    }

    /**
     * @brief Crea un cuerpo rígido dinámico con tensor de inercia de caja sólida homogénea.
     * @param massVal Masa del cuerpo en kilogramos.
     * @param halfExtents Semiejes (mitad de ancho, alto y profundidad) en metros.
     * @param rest Coeficiente de restitución [0, 1].
     * @param fric Coeficiente de fricción [0, 1.5].
     * @return Instancia configurada como caja dinámica.
     */
    [[nodiscard]] static RigidBodyComponent MakeDynamicBox(float massVal, const Point3D& halfExtents,
                                                           float rest = 0.25f, float fric = 0.65f) noexcept {
        const float m = (massVal > 0.001f) ? massVal : 1.0f;
        const float w = 2.0f * ((halfExtents.x > 0.01f) ? halfExtents.x : 0.1f);
        const float h = 2.0f * ((halfExtents.y > 0.01f) ? halfExtents.y : 0.1f);
        const float d = 2.0f * ((halfExtents.z > 0.01f) ? halfExtents.z : 0.1f);

        const float factor = m / 12.0f;
        const float ix = factor * (h * h + d * d);
        const float iy = factor * (w * w + d * d);
        const float iz = factor * (w * w + h * h);

        RigidBodyComponent rb;
        rb.motionType = RigidBodyMotionType::Dynamic;
        rb.mass = m;
        rb.invMass = 1.0f / m;
        rb.invInertiaLocal = Point3D{1.0f / ix, 1.0f / iy, 1.0f / iz};
        rb.restitution = std::clamp(rest, 0.0f, 1.0f);
        rb.friction = std::clamp(fric, 0.0f, 1.5f);
        return rb;
    }
};

} // namespace Neleo
