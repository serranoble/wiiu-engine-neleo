#pragma once

/**
 * @file RumbleManager.hpp
 * @ingroup engine_input
 * @brief Gestor centralizado de vibración y presets hápticos para Wii U y XInput.
 */

#include <cstdint>
#include <cstddef>
#include <algorithm>

namespace Neleo {

/**
 * @brief Identificador de ranura de jugador o dispositivo físico para hápticos.
 */
enum class PlayerIndex : uint8_t {
    Player1 = 0, ///< Ranura del jugador 1.
    Player2 = 1, ///< Ranura del jugador 2.
    Player3 = 2, ///< Ranura del jugador 3.
    Player4 = 3, ///< Ranura del jugador 4.
    GamePad = 4  ///< Canal directo para el GamePad DRC (o alias de Player1 cuando usa GamePad).
};

/**
 * @brief [Jason Gregory Cap. 8.2: "Haptic Feedback & Rumble"]
 * Presets hápticos predefinidos con duraciones e intensidades calibradas.
 */
enum class RumblePreset : uint8_t {
    SubtleTick = 0,     // 0.08s, 25% (Confirmaciones táctiles en UI/Menú)
    JumpLand = 1,       // 0.15s, 50% (Impacto de aterrizaje de KCC)
    DamageImpact = 2,   // 0.35s, 85% (Colisiones violentas o daño de avatar)
    HeavyExplosion = 3  // 0.60s, 100% (Explosiones o eventos cinemáticos)
};

/**
 * @brief [Jason Gregory Cap. 8.2 & 8.4]
 * Gestor Central de Vibración y Hápticos Multiplataforma (Wii U / Windows XInput).
 * 
 * Controla de forma no bloqueante los actuadores de rotación excéntrica (ERM)
 * del GamePad DRC (VPAD), Wii Remote y Wii U Pro Controller (WPAD), así como
 * mandos nativos en escritorio (XInput). Implementa apagado automático de seguridad
 * y respeto a la configuración global de EngineConfig.
 */
class RumbleManager {
public:
    /**
     * @brief Obtiene la instancia única del gestor de vibración.
     * @return Referencia al singleton RumbleManager.
     */
    static RumbleManager& Instance() noexcept {
        static RumbleManager instance;
        return instance;
    }

    RumbleManager(const RumbleManager&) = delete;
    RumbleManager& operator=(const RumbleManager&) = delete;
    RumbleManager(RumbleManager&&) = delete;
    RumbleManager& operator=(RumbleManager&&) = delete;

    /** @brief Inicializa el gestor de vibración y apaga los actuadores por seguridad. */
    void Init();

    /**
     * @brief Actualiza los temporizadores de vibración y modulación por pulsos.
     * @param dt Tiempo transcurrido desde el último fotograma en segundos.
     */
    void Update(float dt);

    /** @brief Detiene inmediatamente la vibración en todos los canales activos. */
    void StopAll() noexcept;

    /** @brief Detiene todos los actuadores y cierra el gestor de vibración. */
    void Shutdown() noexcept;

    /**
     * @brief Dispara vibración háptica en el jugador o dispositivo indicado.
     * @param player Slot de jugador (Player1 a Player4 o GamePad)
     * @param intensity Intensidad normalizada [0.0f, 1.0f]
     * @param durationSeconds Duración en segundos (ej. 0.2f)
     */
    void TriggerRumble(PlayerIndex player, float intensity, float durationSeconds);

    /**
     * @brief Dispara un preset háptico canónico.
     * @param player Ranura de jugador o dispositivo destino.
     * @param preset Preset háptico predefinido.
     */
    void PlayPreset(PlayerIndex player, RumblePreset preset);

    /**
     * @brief Detiene la vibración en un jugador específico de inmediato.
     * @param player Ranura de jugador o dispositivo destino.
     */
    void StopRumble(PlayerIndex player) noexcept;

    /**
     * @brief Indica si un canal de vibración se encuentra activo actualmente.
     * @param player Ranura de jugador o dispositivo consultado.
     * @return true si el actuador tiene vibración pendiente.
     */
    [[nodiscard]] bool IsRumbling(PlayerIndex player) const noexcept;

private:
    RumbleManager() = default;
    ~RumbleManager() = default;

    void SetHardwareRumble(PlayerIndex player, float intensity, bool active) noexcept;

    struct RumbleChannel {
        float remainingTime{0.0f};
        float pulseInterval{0.0f};
        float intensity{0.0f};
        bool isActuatorOn{false};
    };

    static constexpr size_t NUM_CHANNELS = 5; // 4 jugadores + 1 GamePad dedicado
    RumbleChannel m_channels[NUM_CHANNELS]{};
    bool m_initialized{false};
};

} // namespace Neleo
