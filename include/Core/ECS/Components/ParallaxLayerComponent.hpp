#pragma once

/**
 * @file ParallaxLayerComponent.hpp
 * @ingroup engine_core
 * @brief Componente de capa de fondo con desplazamiento por paralaje 2D.
 */

#include "Graphics/Color.hpp"
#include <cstdint>

namespace Neleo {

class TextureAtlas2D;

/**
 * @brief Componente POD para fondos 2D multicapa con factor de desplazamiento y repetición infinita.
 */
struct ParallaxLayerComponent {
    const TextureAtlas2D* atlas{nullptr};
    uint32_t regionIndex{0u};
    float scrollFactorX{0.5f};
    float scrollFactorY{0.5f};
    float tileWidth{1280.0f};
    float tileHeight{720.0f};
    float offsetX{0.0f};
    float offsetY{0.0f};
    ColorRGBA tint{255, 255, 255, 255};
    int8_t sortingLayer{-50};
    int16_t orderInLayer{0};
    bool repeatX{true};
    bool repeatY{false};
    bool visible{true};
};

} // namespace Neleo
