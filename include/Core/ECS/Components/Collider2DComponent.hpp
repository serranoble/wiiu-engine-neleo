#pragma once

/**
 * @file Collider2DComponent.hpp
 * @ingroup engine_core
 * @brief Componente de colisión 2D para entidades ECS.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Forma geométrica de un colisionador 2D.
 */
enum class Collider2DShape : uint8_t {
    Box    = 0,
    Circle = 1,
    OBB    = 2
};

/**
 * @brief Componente POD de colisionador 2D con soporte de triggers y plataformas one-way.
 */
struct Collider2DComponent {
    Collider2DShape shape{Collider2DShape::Box};
    float halfW{16.0f};
    float halfH{16.0f};
    float radius{16.0f};
    float offsetX{0.0f};
    float offsetY{0.0f};
    uint16_t layerMask{0x0001u};
    uint16_t collidesWithMask{0xFFFFu};
    bool isTrigger{false};
    bool isOneWayPlatform{false};
    bool triggeredThisStep{false};
};

} // namespace Neleo
