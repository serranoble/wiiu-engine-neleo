#pragma once

/**
 * @file GameClock.hpp
 * @ingroup engine_core
 * @brief Reloj de simulación de gameplay con paso fijo, escala temporal y hit-stop.
 */

#include <algorithm>
#include <cstdint>

namespace Neleo {

/**
 * @brief Reloj jerárquico de simulación en tiempo real.
 *
 * Separa estrictamente el reloj de hardware (`RealTime`) del reloj de simulación de gameplay
 * (`GameplayTime`) y del acumulador de paso fijo para física (`Physics`), habilitando:
 * - Bullet-Time / Slow-Motion y Fast-Forward mediante `timeScale`.
 * - Hit-Stop / Freeze-Frame tras impactos o eventos clave sin congelar UI ni cámara.
 * - Single-Step Frame Advance determinista de 16.67 ms para depuración cuadro a cuadro.
 * - Factor de interpolación `alpha` en `[0, 1]` para suavizado visual entre pasos fijos.
 */
class GameClock {
public:
    static constexpr float FIXED_PHYSICS_DT = 1.0f / 60.0f; ///< Paso fijo de simulación física (60 Hz).
    static constexpr float MAX_RAW_DT = 0.1f;               ///< Tope máximo para delta crudo de hardware.
    static constexpr uint32_t MAX_PHYSICS_STEPS = 4;        ///< Máximo de pasos de física por fotograma.

    /// @brief Construye un GameClock con valores iniciales por defecto.
    constexpr GameClock() noexcept = default;

    /// @brief Reinicia todos los acumuladores, temporizadores y banderas del reloj.
    void Reset() noexcept {
        m_realTimeTotal = 0.0f;
        m_gameplayTimeTotal = 0.0f;
        m_realDelta = 0.0f;
        m_gameplayDelta = 0.0f;
        m_timeScale = 1.0f;
        m_hitStopTimer = 0.0f;
        m_physicsAccumulator = 0.0f;
        m_interpolationAlpha = 0.0f;
        m_physicsStepCount = 0;
        m_frameCount = 0;
        m_isPaused = false;
        m_singleStepRequested = false;
    }

    /**
     * @brief Avanza el reloj jerarquico un frame de renderizado.
     * @param rawHardwareDeltaSec Delta de hardware crudo en segundos.
     */
    void Tick(float rawHardwareDeltaSec) noexcept {
        m_realDelta = std::clamp(rawHardwareDeltaSec, 0.0f, MAX_RAW_DT);
        m_realTimeTotal += m_realDelta;
        ++m_frameCount;

        if (m_singleStepRequested) {
            m_singleStepRequested = false;
            m_gameplayDelta = FIXED_PHYSICS_DT;
            m_gameplayTimeTotal += m_gameplayDelta;
            m_physicsStepCount = 1;
            m_physicsAccumulator = 0.0f;
            m_interpolationAlpha = 1.0f;
            return;
        }

        if (m_isPaused) {
            m_gameplayDelta = 0.0f;
            m_physicsStepCount = 0;
            return;
        }

        if (m_hitStopTimer > 0.0f) {
            m_hitStopTimer = std::max(0.0f, m_hitStopTimer - m_realDelta);
            m_gameplayDelta = 0.0f;
            m_physicsStepCount = 0;
            return;
        }

        m_gameplayDelta = m_realDelta * m_timeScale;
        m_gameplayTimeTotal += m_gameplayDelta;
        m_physicsAccumulator += m_gameplayDelta;

        m_physicsStepCount = 0;
        while (m_physicsAccumulator >= FIXED_PHYSICS_DT && m_physicsStepCount < MAX_PHYSICS_STEPS) {
            m_physicsAccumulator -= FIXED_PHYSICS_DT;
            ++m_physicsStepCount;
        }

        if (m_physicsStepCount >= MAX_PHYSICS_STEPS && m_physicsAccumulator > FIXED_PHYSICS_DT) {
            m_physicsAccumulator = FIXED_PHYSICS_DT * 0.5f;
        }

        m_interpolationAlpha = std::clamp(m_physicsAccumulator / FIXED_PHYSICS_DT, 0.0f, 1.0f);
    }

    /**
     * @brief Ajusta la escala temporal de la simulación (sujetada a [0.05, 4.0]).
     * @param scale Factor multiplicador de tiempo (1.0 = velocidad normal).
     */
    void SetTimeScale(float scale) noexcept {
        m_timeScale = std::clamp(scale, 0.05f, 4.0f);
    }

    /// @brief Devuelve la escala temporal actual.
    /// @return Factor multiplicador de tiempo.
    [[nodiscard]] float GetTimeScale() const noexcept {
        return m_timeScale;
    }

    /**
     * @brief Activa un periodo de Hit-Stop (pausa breve de gameplay) si supera el restante actual.
     * @param durationSec Duración del Hit-Stop en segundos (máximo 1.0 s).
     */
    void TriggerHitStop(float durationSec) noexcept {
        if (durationSec > m_hitStopTimer) {
            m_hitStopTimer = std::clamp(durationSec, 0.0f, 1.0f);
        }
    }

    /// @brief Indica si el reloj se encuentra actualmente en estado de Hit-Stop.
    /// @return true si hay un periodo de Hit-Stop activo.
    [[nodiscard]] bool IsInHitStop() const noexcept {
        return m_hitStopTimer > 0.0f;
    }

    /// @brief Devuelve el tiempo restante de Hit-Stop en segundos.
    /// @return Segundos restantes de Hit-Stop.
    [[nodiscard]] float GetHitStopRemaining() const noexcept {
        return m_hitStopTimer;
    }

    /**
     * @brief Pausa o reanuda el reloj de simulación de gameplay.
     * @param paused true para pausar, false para reanudar.
     */
    void SetPaused(bool paused) noexcept {
        m_isPaused = paused;
    }

    /// @brief Indica si la simulación está pausada.
    /// @return true si el reloj está en pausa.
    [[nodiscard]] bool IsPaused() const noexcept {
        return m_isPaused;
    }

    /**
     * @brief Pausa la simulación y programa la ejecución exacta de un paso fijo (16.67 ms).
     */
    void RequestSingleStep() noexcept {
        m_isPaused = true;
        m_singleStepRequested = true;
    }

    /// @brief Devuelve el delta de tiempo real del último frame en segundos.
    /// @return Delta real en segundos.
    [[nodiscard]] float GetRealDelta() const noexcept {
        return m_realDelta;
    }

    /// @brief Devuelve el delta de tiempo de gameplay del último frame en segundos.
    /// @return Delta de gameplay en segundos.
    [[nodiscard]] float GetGameplayDelta() const noexcept {
        return m_gameplayDelta;
    }

    /// @brief Devuelve el tiempo real total acumulado en segundos.
    /// @return Tiempo real acumulado en segundos.
    [[nodiscard]] float GetRealTimeTotal() const noexcept {
        return m_realTimeTotal;
    }

    /// @brief Devuelve el tiempo de gameplay total acumulado en segundos.
    /// @return Tiempo de gameplay acumulado en segundos.
    [[nodiscard]] float GetGameplayTimeTotal() const noexcept {
        return m_gameplayTimeTotal;
    }

    /// @brief Devuelve el factor de interpolación visual en [0, 1] entre pasos físicos.
    /// @return Factor alfa de interpolación.
    [[nodiscard]] float GetInterpolationAlpha() const noexcept {
        return m_interpolationAlpha;
    }

    /// @brief Devuelve la cantidad de pasos físicos fijos a ejecutar en el frame actual.
    /// @return Número de pasos físicos pendientes.
    [[nodiscard]] uint32_t GetPhysicsStepCount() const noexcept {
        return m_physicsStepCount;
    }

    /// @brief Devuelve el número total de frames procesados por Tick().
    /// @return Conteo total de frames.
    [[nodiscard]] uint64_t GetFrameCount() const noexcept {
        return m_frameCount;
    }

private:
    float m_realTimeTotal{0.0f};
    float m_gameplayTimeTotal{0.0f};
    float m_realDelta{0.0f};
    float m_gameplayDelta{0.0f};
    float m_timeScale{1.0f};
    float m_hitStopTimer{0.0f};
    float m_physicsAccumulator{0.0f};
    float m_interpolationAlpha{0.0f};
    uint32_t m_physicsStepCount{0};
    uint64_t m_frameCount{0};
    bool m_isPaused{false};
    bool m_singleStepRequested{false};
};

} // namespace Neleo
