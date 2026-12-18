#pragma once

/**
 * @file SpriteAnimatorComponent.hpp
 * @ingroup engine_core
 * @brief Componente de animación flipbook 2D para sprites.
 */

#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Modo de reproducción de un clip de animación 2D.
 */
enum class SpriteAnimPlaybackMode : uint8_t {
    Loop     = 0, ///< Reproducción cíclica continua.
    Once     = 1, ///< Reproducción única hasta el último fotograma.
    PingPong = 2  ///< Reproducción alternante hacia adelante y hacia atrás.
};

/**
 * @brief Clip de animación flipbook definido sobre regiones consecutivas de un TextureAtlas2D.
 */
struct SpriteAnimClip {
    uint32_t startRegion{0u};                                  ///< Índice de la primera región en el atlas.
    uint32_t frameCount{1u};                                   ///< Número de fotogramas consecutivos del clip.
    float fps{12.0f};                                          ///< Velocidad de reproducción en fotogramas por segundo.
    SpriteAnimPlaybackMode mode{SpriteAnimPlaybackMode::Loop}; ///< Modo de reproducción del clip.
};

/**
 * @brief Componente de máquina de reproducción flipbook Zero-Alloc para entidades 2D.
 */
struct SpriteAnimatorComponent {
    static constexpr uint32_t MAX_CLIPS = 16u; ///< Máximo de clips almacenables por animador.

    std::array<SpriteAnimClip, MAX_CLIPS> clips{}; ///< Arreglo fijo de clips registrados.
    uint32_t clipCount{0u};                        ///< Número de clips actualmente registrados.
    uint32_t activeClip{0u};                       ///< Índice del clip en reproducción.
    uint32_t currentFrame{0u};                     ///< Fotograma actual dentro del clip activo.
    float timer{0.0f};                             ///< Acumulador de tiempo para avance de fotograma.
    int8_t direction{1};                           ///< Dirección de avance (+1 o -1 en modo PingPong).
    bool playing{true};                            ///< true si la animación está reproduciéndose.
    bool finished{false};                          ///< true si un clip en modo Once finalizó.
    uint32_t eventFrameMask{0u};                   ///< Máscara de bits de fotogramas que disparan evento.
    bool eventTriggeredThisStep{false};            ///< true si se disparó un evento de fotograma en este paso.

    /**
     * @brief Añade un clip de animación al componente.
     * @param startReg Índice inicial de región en el atlas.
     * @param frames Cantidad de fotogramas consecutivos.
     * @param fps Velocidad de reproducción en fotogramas por segundo.
     * @param mode Modo de reproducción.
     * @return Índice del clip añadido o -1 si está lleno.
     */
    int32_t AddClip(uint32_t startReg,
                    uint32_t frames,
                    float fps,
                    SpriteAnimPlaybackMode mode = SpriteAnimPlaybackMode::Loop) noexcept {
        if (clipCount >= MAX_CLIPS || frames == 0u) {
            return -1;
        }
        const uint32_t idx = clipCount++;
        clips[idx] = SpriteAnimClip{startReg, frames, (fps > 0.0f) ? fps : 12.0f, mode};
        return static_cast<int32_t>(idx);
    }

    /**
     * @brief Inicia o cambia la reproducción al clip especificado.
     * @param clipIdx Índice del clip.
     * @param restart Si es true, reinicia el temporizador y el fotograma actual.
     */
    void Play(uint32_t clipIdx, bool restart = false) noexcept {
        if (clipIdx >= clipCount) {
            return;
        }
        if (activeClip != clipIdx || restart) {
            activeClip = clipIdx;
            currentFrame = 0u;
            timer = 0.0f;
            direction = 1;
            finished = false;
        }
        playing = true;
    }

    /**
     * @brief Detiene la reproducción del animador.
     */
    void Stop() noexcept {
        playing = false;
    }
};

} // namespace Neleo
