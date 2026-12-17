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
    Static    = 0,
    Kinematic = 1,
    Dynamic   = 2
};

/**
 * @brief Componente POD de dinámica 2D (velocidad, masa, restitución, fricción y gravedad).
 */
struct RigidBody2DComponent {
    Body2DType type{Body2DType::Dynamic};
    float vx{0.0f};
    float vy{0.0f};
    float forceX{0.0f};
    float forceY{0.0f};
    float mass{1.0f};
    float invMass{1.0f};
    float restitution{0.1f};
    float friction{0.4f};
    float linearDamping{0.02f};
    float gravityScale{1.0f};
    bool grounded{false};

    void SetMass(float m) noexcept {
        if (m > 1e-5f) {
            mass = m;
            invMass = 1.0f / m;
        } else {
            mass = 0.0f;
            invMass = 0.0f;
        }
    }

    void ApplyImpulse(float ix, float iy) noexcept {
        if (type != Body2DType::Dynamic) return;
        vx += ix * invMass;
        vy += iy * invMass;
    }

    void ApplyForce(float fx, float fy) noexcept {
        if (type != Body2DType::Dynamic) return;
        forceX += fx;
        forceY += fy;
    }
};

} // namespace Neleo
