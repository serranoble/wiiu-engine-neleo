#pragma once

/**
 * @file RigidBody2DComponent.hpp
 * @ingroup engine_core
 * @brief Componente de cuerpo rígido 2D para simulación física a 60 Hz.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Tipo de cuerpo físico 2D.
 */
enum class Body2DType : uint8_t {
    Static    = 0, ///< Cuerpo estático inamovible de masa infinita.
    Kinematic = 1, ///< Cuerpo cinemático movido por velocidad sin respuesta a fuerzas.
    Dynamic   = 2  ///< Cuerpo dinámico afectado por gravedad, fuerzas e impulsos.
};

/**
 * @brief Componente POD de dinámica 2D (velocidad, masa, restitución, fricción y gravedad).
 */
struct RigidBody2DComponent {
    Body2DType type{Body2DType::Dynamic}; ///< Tipo de cuerpo físico 2D.
    float vx{0.0f};                       ///< Velocidad lineal en el eje X.
    float vy{0.0f};                       ///< Velocidad lineal en el eje Y.
    float forceX{0.0f};                   ///< Fuerza acumulada en el eje X para el paso actual.
    float forceY{0.0f};                   ///< Fuerza acumulada en el eje Y para el paso actual.
    float mass{1.0f};                     ///< Masa del cuerpo en kilogramos.
    float invMass{1.0f};                  ///< Inversa de la masa (0.0 para cuerpos estáticos/cinemáticos).
    float restitution{0.1f};              ///< Coeficiente de restitución elástica [0.0, 1.0].
    float friction{0.4f};                 ///< Coeficiente de fricción superficial.
    float linearDamping{0.02f};           ///< Amortiguamiento lineal aplicado por segundo.
    float gravityScale{1.0f};             ///< Multiplicador de gravedad aplicado al cuerpo.
    bool grounded{false};                 ///< true si el cuerpo se encuentra apoyado sobre una superficie.

    /**
     * @brief Establece la masa del cuerpo y recalcula invMass.
     * @param m Masa en kilogramos (si <= 1e-5, invMass pasa a 0).
     */
    void SetMass(float m) noexcept {
        if (m > 1e-5f) {
            mass = m;
            invMass = 1.0f / m;
        } else {
            mass = 0.0f;
            invMass = 0.0f;
        }
    }

    /**
     * @brief Aplica un impulso lineal instantáneo al cuerpo si es dinámico.
     * @param ix Componente X del impulso.
     * @param iy Componente Y del impulso.
     */
    void ApplyImpulse(float ix, float iy) noexcept {
        if (type != Body2DType::Dynamic) return;
        vx += ix * invMass;
        vy += iy * invMass;
    }

    /**
     * @brief Acumula una fuerza continua para el paso de simulación actual.
     * @param fx Componente X de la fuerza.
     * @param fy Componente Y de la fuerza.
     */
    void ApplyForce(float fx, float fy) noexcept {
        if (type != Body2DType::Dynamic) return;
        forceX += fx;
        forceY += fy;
    }
};

} // namespace Neleo
