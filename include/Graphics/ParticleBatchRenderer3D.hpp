#pragma once

/**
 * @file ParticleBatchRenderer3D.hpp
 * @ingroup engine_graphics
 * @brief Descriptor de instancia para lotes de partículas suaves instanciadas en GPU.
 */

#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief Instancia compacta de partícula suave o estela estirada por velocidad (48 bytes).
 *
 * Se empaqueta en un ring buffer triple-buffering alineado a 256 bytes para emitir
 * hasta 1024 billboards suaves en una sola llamada de dibujo instanciada.
 */
struct alignas(16) SoftParticleInstance {
    float posRadius[4]{0.0f, 0.0f, 0.0f, 0.5f};   ///< Posición mundo (xyz) y radio base del billboard (w).
    float colorAlpha[4]{1.0f, 1.0f, 1.0f, 1.0f};  ///< Color lineal RGB y opacidad alfa (w).
    float stretchSoft[4]{0.0f, 0.0f, 0.0f, 0.8f}; ///< Vector de estiramiento por velocidad (xyz) y rango de soft-fade (w; <0 aditivo).
};
static_assert(sizeof(SoftParticleInstance) == 48u, "SoftParticleInstance debe medir exactamente 48 bytes");

} // namespace Neleo::Graphics
