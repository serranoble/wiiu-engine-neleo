#pragma once

/**
 * @file EngineConfig.hpp
 * @ingroup engine_core
 * @brief Configuración global persistente del motor (general, gráficos, audio, controles y red).
 */

#include "Core/Config/PlatformTier.hpp"
#include <cstddef>
#include <cstdint>
#include <array>

namespace Neleo {

/**
 * @brief Modos de filtrado de textura en hardware gráfico.
 */
enum class TextureFilterMode : uint8_t {
    Point = 0,    ///< Filtrado por vecino más cercano (sin interpolación).
    Bilinear = 1, ///< Filtrado bilineal estándar.
    Aniso2x = 2,  ///< Filtrado anisotrópico 2x.
    Aniso4x = 3,  ///< Filtrado anisotrópico 4x.
    Aniso8x = 4,  ///< Filtrado anisotrópico 8x.
    Aniso16x = 5  ///< Filtrado anisotrópico 16x.
};

/**
 * @brief Resolución nativa canónica del motor.
 */
enum class ResolutionMode : uint8_t {
    Res720p = 0,  ///< 1280x720 (nativo estándar Wii U).
    Res1080p = 1, ///< 1920x1080 (Full HD Scanbuffer).
    Res480p = 2,  ///< 854x480 (GamePad DRC).
    Res648p = 3   ///< 1152x648 (modo intermedio).
};

/**
 * @brief Parámetros de renderizado y silicio gráfico del motor.
 */
struct GraphicsConfig {
    ResolutionMode resolution{ResolutionMode::Res720p};                          ///< Resolución de salida activa.
    TextureFilterMode textureFilter{TextureFilterMode::Aniso4x};                 ///< Modo de filtrado de texturas.
    QualityTier qualityTier{PlatformCapabilities::GetNativeDefaultTier()};       ///< Nivel de calidad gráfico activo.
    bool vsyncEnabled{true};                                                     ///< Sincronización vertical activada.
    bool showOSDTelemetry{true};                                                 ///< Visibilidad inicial de telemetría OSD.

    /// @brief Obtiene el nombre legible del modo de filtrado actual.
    /// @return Cadena constante con el nombre del filtro.
    [[nodiscard]] const char* GetFilterName() const noexcept;

    /// @brief Obtiene el nombre legible de la resolución actual.
    /// @return Cadena constante con la resolución.
    [[nodiscard]] const char* GetResolutionName() const noexcept;

    /// @brief Obtiene el perfil de presupuestos asociado al Tier activo.
    /// @return Estructura TierBudgetProfile correspondiente.
    [[nodiscard]] TierBudgetProfile GetActiveTierProfile() const noexcept {
        return PlatformCapabilities::GetProfile(qualityTier);
    }

    /// @brief Obtiene el nombre legible del Tier de calidad activo.
    /// @return Cadena constante con el nombre del Tier.
    [[nodiscard]] const char* GetQualityTierName() const noexcept {
        return GetActiveTierProfile().tierName;
    }
};

/**
 * @brief Parámetros de audio y canales de sonido.
 */
struct AudioConfig {
    float masterVolume{0.80f}; ///< Volumen maestro en el rango [0.0, 1.0].
    bool bgmEnabled{true};     ///< Habilita la reproducción de música de fondo.
    float bgmVolume{0.65f};    ///< Volumen de música de fondo en [0.0, 1.0].
    bool sfxEnabled{true};     ///< Habilita la reproducción de efectos de sonido.
    float sfxVolume{1.00f};    ///< Volumen de efectos de sonido en [0.0, 1.0].
};

/**
 * @brief Parámetros de periféricos, hápticos y vibración.
 */
struct ControlsConfig {
    bool rumbleEnabled{true};                ///< Habilita la vibración háptica de mandos.
    float rumbleIntensity{1.0f};             ///< Intensidad de vibración (0.3f, 0.7f o 1.0f).
    float deadzoneRadius{0.18f};             ///< Radio de zona muerta de sticks analógicos.
    bool allowGlobalPauseShortcut{true};     ///< Permite pausar globalmente con botón Plus/Start.
    bool allowResourceMonitorShortcut{true}; ///< Permite alternar el OSD de telemetría con Minus/Tab.
};

/**
 * @brief Parámetros generales y de localización del motor.
 */
struct GeneralConfig {
    char language[16]{"es"}; ///< Código de idioma activo (ej. "es", "en").
};

/**
 * @brief Parámetros de red y servidor local/LAN.
 */
struct NetConfig {
    char serverIp[48]{"127.0.0.1"}; ///< Dirección IP del servidor destino.
    uint16_t tcpPort{7777u};        ///< Puerto TCP de control.
    uint16_t udpPort{7778u};        ///< Puerto UDP de datos en tiempo real.
};

/**
 * @brief Callback de notificación de cambios sin asignación dinámica en heap.
 * @param config Referencia constante a la configuración actualizada.
 * @param userData Puntero opaco de usuario.
 */
using ConfigChangeCallback = void(*)(const class EngineConfig&, void* userData);

/**
 * @brief Gestor central de configuración del motor y persistencia no volátil.
 *
 * Centraliza las variables de configuración en categorías tipadas globales,
 * proporciona persistencia en formato INI sobre almacenamiento no volátil
 * e implementa notificación desacoplada a subsistemas activos.
 */
class EngineConfig {
public:
    /// @brief Obtiene la instancia singleton de configuración del motor.
    /// @return Referencia a la instancia única de EngineConfig.
    static EngineConfig& Instance() noexcept {
        static EngineConfig instance;
        return instance;
    }

    /// @brief Alias abreviado para Instance().
    /// @return Referencia a la instancia única de EngineConfig.
    static EngineConfig& Get() noexcept {
        return Instance();
    }

    EngineConfig(const EngineConfig&) = delete;
    EngineConfig& operator=(const EngineConfig&) = delete;
    EngineConfig(EngineConfig&&) = delete;
    EngineConfig& operator=(EngineConfig&&) = delete;

    GeneralConfig general;   ///< Configuración general y de idioma.
    GraphicsConfig graphics; ///< Configuración gráfica y de calidad.
    AudioConfig audio;       ///< Configuración de audio y volúmenes.
    ControlsConfig controls; ///< Configuración de controles y vibración.
    NetConfig network;       ///< Configuración de red TCP/UDP.

    /// @brief Obtiene la configuración general (constante).
    /// @return Referencia constante a GeneralConfig.
    [[nodiscard]] const GeneralConfig& GetGeneral() const noexcept { return general; }
    /// @brief Obtiene la configuración general (mutable).
    /// @return Referencia mutable a GeneralConfig.
    [[nodiscard]] GeneralConfig& GetGeneral() noexcept { return general; }
    /// @brief Obtiene la configuración de controles (constante).
    /// @return Referencia constante a ControlsConfig.
    [[nodiscard]] const ControlsConfig& GetControls() const noexcept { return controls; }
    /// @brief Obtiene la configuración de controles (mutable).
    /// @return Referencia mutable a ControlsConfig.
    [[nodiscard]] ControlsConfig& GetControls() noexcept { return controls; }
    /// @brief Obtiene la configuración de red (constante).
    /// @return Referencia constante a NetConfig.
    [[nodiscard]] const NetConfig& GetNetwork() const noexcept { return network; }
    /// @brief Obtiene la configuración de red (mutable).
    /// @return Referencia mutable a NetConfig.
    [[nodiscard]] NetConfig& GetNetwork() noexcept { return network; }

    /**
     * @brief Carga la configuración desde un archivo INI.
     * @param filepath Ruta opcional del archivo (usa la ruta por defecto si es nullptr).
     * @return true si el archivo se leyó y aplicó correctamente.
     */
    bool LoadFromFile(const char* filepath = nullptr);

    /**
     * @brief Guarda la configuración actual en un archivo INI de forma síncrona.
     * @param filepath Ruta opcional del archivo (usa la ruta por defecto si es nullptr).
     * @return true si la escritura fue exitosa.
     */
    bool SaveToFile(const char* filepath = nullptr);

    /**
     * @brief Guarda la configuración actual en un archivo INI de forma asíncrona.
     * @param filepath Ruta opcional del archivo (usa la ruta por defecto si es nullptr).
     * @return true si la tarea asíncrona fue encolada correctamente.
     */
    bool SaveToFileAsync(const char* filepath = nullptr) const;

    /// @brief Restaura todas las categorías de configuración a sus valores por defecto.
    void ResetToDefaults() noexcept;

    /// @brief Aplica los parámetros actuales a todos los subsistemas del motor.
    void ApplyToSubsystems();

    /**
     * @brief Registra un observador pasivo sin asignaciones dinámicas.
     * @param cb Función callback a invocar cuando cambie la configuración.
     * @param userData Puntero opaco pasado al callback.
     * @return ID único del observador para posterior desregistro.
     */
    uint32_t RegisterChangeCallback(ConfigChangeCallback cb, void* userData = nullptr) noexcept;

    /**
     * @brief Desregistra un observador por su ID de forma segura.
     * @param id Identificador devuelto por RegisterChangeCallback().
     */
    void UnregisterChangeCallback(uint32_t id) noexcept;

    /// @brief Notifica a todos los observadores registrados que la configuración cambió.
    void NotifyChanged();

    /// @brief Obtiene la ruta por defecto del archivo INI de configuración.
    /// @return Cadena constante con la ruta canónica.
    [[nodiscard]] static const char* GetDefaultConfigPath() noexcept;

private:
    EngineConfig() noexcept;
    ~EngineConfig() = default;
    [[nodiscard]] size_t FormatIni(char* outBuf, size_t capacity) const noexcept;

    struct ObserverSlot {
        uint32_t id{0};
        ConfigChangeCallback callback{nullptr};
        void* userData{nullptr};
    };

    static constexpr size_t MAX_OBSERVERS = 16;
    std::array<ObserverSlot, MAX_OBSERVERS> m_observers{};
    uint32_t m_nextObserverId{1};
    bool m_isApplying{false};
};

} // namespace Neleo
