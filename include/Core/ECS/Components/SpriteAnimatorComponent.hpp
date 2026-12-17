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
    Loop     = 0,
    Once     = 1,
    PingPong = 2
};

/**
 * @brief Clip de animación flipbook definido sobre regiones consecutivas de un TextureAtlas2D.
 */
struct SpriteAnimClip {
    uint32_t startRegion{0u};
    uint32_t frameCount{1u};
    float fps{12.0f};
    SpriteAnimPlaybackMode mode{SpriteAnimPlaybackMode::Loop};
};

/**
 * @brief Componente de máquina de reproducción flipbook Zero-Alloc para entidades 2D.
 */
struct SpriteAnimatorComponent {
    static constexpr uint32_t MAX_CLIPS = 16u;

    std::array<SpriteAnimClip, MAX_CLIPS> clips{};
    uint32_t clipCount{0u};
    uint32_t activeClip{0u};
    uint32_t currentFrame{0u};
    float timer{0.0f};
    int8_t direction{1};
    bool playing{true};
    bool finished{false};
    uint32_t eventFrameMask{0u};
    bool eventTriggeredThisStep{false};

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
