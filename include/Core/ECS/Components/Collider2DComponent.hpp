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
    Box    = 0, ///< Caja alineada a los ejes (AABB).
    Circle = 1, ///< Círculo definido por radio.
    OBB    = 2  ///< Caja orientada según la rotación de Transform2DComponent.
};

/**
 * @brief Componente POD de colisionador 2D con soporte de triggers y plataformas one-way.
 */
struct Collider2DComponent {
    Collider2DShape shape{Collider2DShape::Box}; ///< Forma geométrica del colisionador.
    float halfW{16.0f};                         ///< Semiancho para formas Box y OBB.
    float halfH{16.0f};                         ///< Semialto para formas Box y OBB.
    float radius{16.0f};                        ///< Radio para forma Circle.
    float offsetX{0.0f};                        ///< Desplazamiento local en X respecto al pivote.
    float offsetY{0.0f};                        ///< Desplazamiento local en Y respecto al pivote.
    uint16_t layerMask{0x0001u};                ///< Máscara de capa a la que pertenece.
    uint16_t collidesWithMask{0xFFFFu};         ///< Máscara de capas con las que colisiona.
    bool isTrigger{false};                      ///< true si actúa como volumen detector sin respuesta física.
    bool isOneWayPlatform{false};               ///< true si solo colisiona al caer desde arriba.
    bool triggeredThisStep{false};              ///< true si detectó solapamiento durante el último paso.
};

} // namespace Neleo
