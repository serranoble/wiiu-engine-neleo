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
    const TextureAtlas2D* atlas{nullptr}; ///< Atlas de texturas 2D de la capa de fondo.
    uint32_t regionIndex{0u};             ///< Índice de región dentro del atlas.
    float scrollFactorX{0.5f};            ///< Factor de desplazamiento horizontal respecto a la cámara.
    float scrollFactorY{0.5f};            ///< Factor de desplazamiento vertical respecto a la cámara.
    float tileWidth{1280.0f};             ///< Ancho de mosaico en píxeles para repetición.
    float tileHeight{720.0f};             ///< Alto de mosaico en píxeles para repetición.
    float offsetX{0.0f};                  ///< Desplazamiento base horizontal en píxeles.
    float offsetY{0.0f};                  ///< Desplazamiento base vertical en píxeles.
    ColorRGBA tint{255, 255, 255, 255};   ///< Color de tinte multiplicativo RGBA.
    int8_t sortingLayer{-50};             ///< Capa de ordenamiento principal (por defecto al fondo).
    int16_t orderInLayer{0};              ///< Orden relativo dentro de la misma capa.
    bool repeatX{true};                   ///< true para repetir horizontalmente de forma infinita.
    bool repeatY{false};                  ///< true para repetir verticalmente de forma infinita.
    bool visible{true};                   ///< true si la capa es visible.
};

} // namespace Neleo
