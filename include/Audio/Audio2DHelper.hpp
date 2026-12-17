#pragma once

/**
 * @file Audio2DHelper.hpp
 * @ingroup engine_audio
 * @brief Cálculo de paneo estéreo y atenuación por distancia para audio 2D.
 */

#include <algorithm>
#include <cmath>

namespace Neleo {

/**
 * @brief Parámetros de mezcla estéreo 2D (ganancia y paneo).
 */
struct Audio2DMix {
    float gain{1.0f}; ///< Ganancia normalizada [0..1].
    float pan{0.0f};  ///< Paneo estéreo [-1=izquierda, 0=centro, +1=derecha].
};

/**
 * @brief Calcula la ganancia y el paneo estéreo de una fuente sonora 2D respecto al oyente.
 * @param listenerX Coordenada X del oyente (normalmente centro de Camera2D).
 * @param listenerY Coordenada Y del oyente.
 * @param sourceX Coordenada X de la fuente sonora.
 * @param sourceY Coordenada Y de la fuente sonora.
 * @param maxDistance Distancia máxima de audición (ganancia = 0 más allá).
 * @param panRange Distancia horizontal para alcanzar paneo completo [-1..+1].
 * @return Estructura Audio2DMix con gain y pan acotados.
 */
[[nodiscard]] inline Audio2DMix ComputeStereoMix2D(float listenerX,
                                                   float listenerY,
                                                   float sourceX,
                                                   float sourceY,
                                                   float maxDistance = 800.0f,
                                                   float panRange = 450.0f) noexcept {
    const float dx = sourceX - listenerX;
    const float dy = sourceY - listenerY;
    const float dist = std::sqrt(dx * dx + dy * dy);

    Audio2DMix mix{};
    if (maxDistance > 1.0f) {
        mix.gain = std::clamp(1.0f - (dist / maxDistance), 0.0f, 1.0f);
    } else {
        mix.gain = 0.0f;
    }

    if (panRange > 1.0f) {
        mix.pan = std::clamp(dx / panRange, -1.0f, 1.0f);
    } else {
        mix.pan = 0.0f;
    }
    return mix;
}

} // namespace Neleo
