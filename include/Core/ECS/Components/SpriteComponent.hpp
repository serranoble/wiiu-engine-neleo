#pragma once

/**
 * @file SpriteComponent.hpp
 * @ingroup engine_core
 * @brief Componente de sprite 2D para entidades del ECSWorld.
 */

#include "Graphics/Color.hpp"
#include <cstdint>

struct GX2Texture;

namespace Neleo {

class TextureAtlas2D;

/**
 * @brief Componente POD de sprite 2D con referencia a atlas/textura, ordenación y mezcla.
 */
struct SpriteComponent {
    const TextureAtlas2D* atlas{nullptr};
    const GX2Texture* texture{nullptr};
    uint32_t regionIndex{0u};
    float width{32.0f};
    float height{32.0f};
    float pivotX{0.5f};
    float pivotY{0.5f};
    ColorRGBA tint{255, 255, 255, 255};
    int8_t sortingLayer{0};
    int16_t orderInLayer{0};
    uint8_t blendMode{0u}; ///< 0=Alpha, 1=PremultipliedAlpha, 2=Additive, 3=Multiply
    bool flipX{false};
    bool flipY{false};
    bool visible{true};
};

} // namespace Neleo
