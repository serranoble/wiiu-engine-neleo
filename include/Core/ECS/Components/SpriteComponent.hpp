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
    const TextureAtlas2D* atlas{nullptr}; ///< Atlas de texturas 2D opcional.
    const GX2Texture* texture{nullptr};   ///< Textura directa opcional si no se usa atlas.
    uint32_t regionIndex{0u};             ///< Índice de región dentro del atlas.
    float width{32.0f};                   ///< Ancho del sprite en píxeles.
    float height{32.0f};                  ///< Alto del sprite en píxeles.
    float pivotX{0.5f};                   ///< Pivote horizontal normalizado [0.0, 1.0].
    float pivotY{0.5f};                   ///< Pivote vertical normalizado [0.0, 1.0].
    ColorRGBA tint{255, 255, 255, 255};   ///< Color de tinte multiplicativo RGBA.
    int8_t sortingLayer{0};               ///< Capa de ordenamiento principal.
    int16_t orderInLayer{0};              ///< Orden relativo dentro de la misma capa.
    uint8_t blendMode{0u};                ///< Modo de mezcla: 0=Alpha, 1=PremultipliedAlpha, 2=Additive, 3=Multiply.
    bool flipX{false};                    ///< true para invertir horizontalmente las UVs.
    bool flipY{false};                    ///< true para invertir verticalmente las UVs.
    bool visible{true};                   ///< true si el sprite es visible para renderizado.
};

} // namespace Neleo
