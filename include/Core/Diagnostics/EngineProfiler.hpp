#pragma once

/**
 * @file EngineProfiler.hpp
 * @ingroup engine_core
 * @brief Perfilador de CPU/GPU por zonas y pases de renderizado sin heap.
 */

#include "Platform/PlatformClock.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Zonas fijas de perfilado CPU sin asignaciones dinámicas.
 *
 * Indizado directo O(1) sin hashing de cadenas ni asignaciones en heap.
 */
enum class ProfileZone : uint8_t {
    FrameUpdate  = 0u, ///< Actualización lógica de la escena y sistemas.
    Render3D     = 1u, ///< Pase completo de renderizado 3D.
    QueueFlush   = 2u, ///< Vaciado y envío de comandos de la cola de render.
    Render2D     = 3u, ///< Renderizado de interfaz y primitivas 2D.
    PostFX       = 4u, ///< Pases de postprocesado y tone mapping.
    ShadowPass   = 5u, ///< Generación de mapas de sombras.
    DepthPrePass = 6u, ///< Pase previo de profundidad (Z-Prepass).
    OpaquePBR    = 7u, ///< Renderizado de geometría opaca PBR.
    SkyboxWater  = 8u, ///< Renderizado de cielo y superficies de agua.
    Count        = 9u  ///< Número total de zonas de perfilado.
};

/**
 * @brief Entrada estática de un pase ejecutado en el RenderGraph para telemetría jerárquica.
 */
struct RecordedPassEntry {
    const char* name{nullptr};              ///< Nombre legible del pase.
    ProfileZone zone{ProfileZone::Render3D};///< Zona de perfilado asociada.
    float lastUs{0.0f};                     ///< Tiempo de CPU del último frame en microsegundos.
    float lastGpuUs{0.0f};                  ///< Tiempo de GPU del último frame en microsegundos.
    bool enabled{true};                     ///< Indica si el pase estuvo activo en el frame.
};

/**
 * @brief Profiler CPU jerárquico ligero y determinista.
 *
 * Mantiene acumulador del frame actual, último frame (us), media móvil exponencial (us)
 * y registro de pases ejecutados por frame sin asignaciones dinámicas.
 * Diseñado con afinidad estricta al hilo principal (Main/Render thread).
 */
class EngineProfiler {
public:
    static constexpr uint32_t ZONE_COUNT = static_cast<uint32_t>(ProfileZone::Count); ///< Número total de zonas fijas.
    static constexpr uint32_t MAX_RECORDED_PASSES = 16u;                              ///< Máximo de pases registrados por frame.

    /// @brief Obtiene la instancia singleton del profiler.
    /// @return Referencia a la instancia única de EngineProfiler.
    static EngineProfiler& Instance() noexcept {
        static EngineProfiler s_instance;
        return s_instance;
    }

    EngineProfiler(const EngineProfiler&) = delete;
    EngineProfiler& operator=(const EngineProfiler&) = delete;
    EngineProfiler(EngineProfiler&&) = delete;
    EngineProfiler& operator=(EngineProfiler&&) = delete;

    /// @brief Cierra las mediciones del frame anterior, actualiza medias móviles y reinicia acumuladores.
    void BeginFrame() noexcept {
        const uint64_t freq = PlatformClock::GetPerformanceFrequency();
        const double ticksToUs = (freq > 0u) ? (1000000.0 / static_cast<double>(freq)) : 0.0;

        for (uint32_t i = 0u; i < ZONE_COUNT; ++i) {
            const float lastUs = static_cast<float>(static_cast<double>(m_currentTicks[i]) * ticksToUs);
            m_lastUs[i] = lastUs;
            if (m_smoothedUs[i] <= 0.001f) {
                m_smoothedUs[i] = lastUs;
            } else {
                m_smoothedUs[i] = m_smoothedUs[i] * 0.88f + lastUs * 0.12f;
            }
            m_currentTicks[i] = 0u;
        }
        m_recordedPassCount = 0u;
        ++m_frameIndex;
    }

    /// @brief Reinicia todos los contadores, medias móviles y pases registrados.
    void ResetAll() noexcept {
        m_currentTicks.fill(0u);
        m_lastUs.fill(0.0f);
        m_smoothedUs.fill(0.0f);
        m_recordedPasses.fill(RecordedPassEntry{});
        m_recordedPassCount = 0u;
        m_frameIndex = 0u;
    }

    /// @brief Limpia la lista de pases registrados para el frame actual.
    void ClearRecordedPasses() noexcept {
        m_recordedPassCount = 0u;
        for (auto& e : m_recordedPasses) {
            e.lastGpuUs = 0.0f;
        }
    }

    /**
     * @brief Registra la ejecución de un pase del RenderGraph.
     * @param name Nombre del pase (usa el nombre de la zona si es nullptr).
     * @param zone Zona de perfilado asociada.
     * @param ticks Duración en ticks de reloj de alto rendimiento.
     * @param enabled Indica si el pase se ejecutó activamente.
     */
    void RecordPassExecution(const char* name, ProfileZone zone, uint64_t ticks, bool enabled = true) noexcept {
        if (m_recordedPassCount >= MAX_RECORDED_PASSES) {
            return;
        }
        const uint64_t freq = PlatformClock::GetPerformanceFrequency();
        const double ticksToUs = (freq > 0u) ? (1000000.0 / static_cast<double>(freq)) : 0.0;
        RecordedPassEntry& entry = m_recordedPasses[m_recordedPassCount++];
        entry.name = name ? name : GetZoneName(zone);
        entry.zone = zone;
        entry.lastUs = static_cast<float>(static_cast<double>(ticks) * ticksToUs);
        entry.enabled = enabled;
    }

    /**
     * @brief Asigna el tiempo de GPU medido para un pase previamente registrado.
     * @param idx Índice del pase en el registro del frame.
     * @param gpuUs Tiempo de GPU en microsegundos.
     */
    void SetRecordedPassGpuUs(uint32_t idx, float gpuUs) noexcept {
        if (idx < MAX_RECORDED_PASSES) {
            m_recordedPasses[idx].lastGpuUs = (gpuUs >= 0.0f) ? gpuUs : 0.0f;
        }
    }

    /// @brief Suma el tiempo de GPU de todos los pases registrados en el frame.
    /// @return Tiempo total de GPU en microsegundos.
    [[nodiscard]] float GetTotalGpuPassUs() const noexcept {
        float total = 0.0f;
        const uint32_t count = (m_recordedPassCount < MAX_RECORDED_PASSES) ? m_recordedPassCount : MAX_RECORDED_PASSES;
        for (uint32_t i = 0u; i < count; ++i) {
            total += m_recordedPasses[i].lastGpuUs;
        }
        return total;
    }

    /// @brief Devuelve la cantidad de pases registrados en el frame actual.
    /// @return Número de pases registrados.
    [[nodiscard]] uint32_t GetRecordedPassCount() const noexcept { return m_recordedPassCount; }

    /**
     * @brief Obtiene la entrada de un pase registrado por índice.
     * @param idx Índice del pase.
     * @return Referencia constante a RecordedPassEntry (o entrada vacía si está fuera de rango).
     */
    [[nodiscard]] const RecordedPassEntry& GetRecordedPass(uint32_t idx) const noexcept {
        static constexpr RecordedPassEntry kEmpty{};
        return (idx < m_recordedPassCount) ? m_recordedPasses[idx] : kEmpty;
    }

    /**
     * @brief Acumula ticks de reloj en una zona de perfilado.
     * @param zone Zona destino.
     * @param ticks Ticks transcurridos.
     */
    void AddZoneTicks(ProfileZone zone, uint64_t ticks) noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        if (idx < ZONE_COUNT) {
            m_currentTicks[idx] += ticks;
        }
    }

    /**
     * @brief Obtiene la media móvil exponencial de una zona en microsegundos.
     * @param zone Zona a consultar.
     * @return Tiempo suavizado en microsegundos.
     */
    [[nodiscard]] float GetSmoothedUs(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_smoothedUs[idx] : 0.0f;
    }

    /**
     * @brief Obtiene la duración del último frame completado para una zona.
     * @param zone Zona a consultar.
     * @return Tiempo en microsegundos.
     */
    [[nodiscard]] float GetLastUs(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_lastUs[idx] : 0.0f;
    }

    /**
     * @brief Obtiene los ticks acumulados en el frame en curso para una zona.
     * @param zone Zona a consultar.
     * @return Ticks acumulados.
     */
    [[nodiscard]] uint64_t GetCurrentTicks(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_currentTicks[idx] : 0u;
    }

    /// @brief Devuelve el índice monotónico del frame actual.
    /// @return Índice del frame en curso.
    [[nodiscard]] uint32_t GetFrameIndex() const noexcept { return m_frameIndex; }

    /**
     * @brief Obtiene el nombre corto legible de una zona de perfilado.
     * @param zone Zona a consultar.
     * @return Cadena constante con el nombre.
     */
    [[nodiscard]] static constexpr const char* GetZoneName(ProfileZone zone) noexcept {
        switch (zone) {
            case ProfileZone::FrameUpdate:  return "UPDATE";
            case ProfileZone::Render3D:     return "3D";
            case ProfileZone::QueueFlush:   return "FLUSH";
            case ProfileZone::Render2D:     return "2D";
            case ProfileZone::PostFX:       return "POSTFX";
            case ProfileZone::ShadowPass:   return "SHADOW";
            case ProfileZone::DepthPrePass: return "ZPRE";
            case ProfileZone::OpaquePBR:    return "PBR";
            case ProfileZone::SkyboxWater:  return "SKY/W";
            default:                        return "UNK";
        }
    }

    /**
     * @brief Obtiene la zona padre en la jerarquía de perfilado.
     * @param zone Zona hija a consultar.
     * @return Zona padre, o ProfileZone::Count si es una zona raíz.
     */
    [[nodiscard]] static constexpr ProfileZone GetZoneParent(ProfileZone zone) noexcept {
        switch (zone) {
            case ProfileZone::QueueFlush:
            case ProfileZone::ShadowPass:
            case ProfileZone::DepthPrePass:
            case ProfileZone::OpaquePBR:
            case ProfileZone::SkyboxWater:
                return ProfileZone::Render3D;
            default:
                return ProfileZone::Count;
        }
    }

    /**
     * @brief Obtiene la profundidad jerárquica de una zona (0 = raíz, 1 = subzona).
     * @param zone Zona a consultar.
     * @return Nivel de profundidad.
     */
    [[nodiscard]] static constexpr uint32_t GetZoneDepth(ProfileZone zone) noexcept {
        return (GetZoneParent(zone) == ProfileZone::Count) ? 0u : 1u;
    }

private:
    EngineProfiler() noexcept = default;
    ~EngineProfiler() = default;

    std::array<uint64_t, ZONE_COUNT> m_currentTicks{};
    std::array<float, ZONE_COUNT> m_lastUs{};
    std::array<float, ZONE_COUNT> m_smoothedUs{};
    std::array<RecordedPassEntry, MAX_RECORDED_PASSES> m_recordedPasses{};
    uint32_t m_recordedPassCount{0u};
    uint32_t m_frameIndex{0u};
};

/**
 * @brief Guarda RAII Zero-Alloc para medir una zona de codigo en microsegundos.
 */
class ScopedProfileZone {
public:
    /**
     * @brief Inicia la medición de la zona indicada.
     * @param zone Zona de perfilado a medir.
     */
    explicit ScopedProfileZone(ProfileZone zone) noexcept
        : m_zone(zone), m_startTicks(PlatformClock::GetPerformanceCounter()) {}

    /// @brief Finaliza la medición y acumula los ticks transcurridos en EngineProfiler.
    ~ScopedProfileZone() noexcept {
        const uint64_t endTicks = PlatformClock::GetPerformanceCounter();
        const uint64_t delta = (endTicks >= m_startTicks) ? (endTicks - m_startTicks) : 0u;
        EngineProfiler::Instance().AddZoneTicks(m_zone, delta);
    }

    ScopedProfileZone(const ScopedProfileZone&) = delete;
    ScopedProfileZone& operator=(const ScopedProfileZone&) = delete;
    ScopedProfileZone(ScopedProfileZone&&) = delete;
    ScopedProfileZone& operator=(ScopedProfileZone&&) = delete;

private:
    ProfileZone m_zone;
    uint64_t m_startTicks;
};

/// @brief Macro auxiliar interna de concatenación de tokens.
#define NELEO_PROFILE_SCOPE_CONCAT_IMPL(a, b) a##b
/// @brief Macro auxiliar de concatenación de tokens con expansión previa.
#define NELEO_PROFILE_SCOPE_CONCAT(a, b) NELEO_PROFILE_SCOPE_CONCAT_IMPL(a, b)
/// @brief Declara una guarda RAII ScopedProfileZone para medir el ámbito actual.
#define NELEO_PROFILE_SCOPE(zone) ::Neleo::ScopedProfileZone NELEO_PROFILE_SCOPE_CONCAT(neleoProfScope_, __LINE__)(zone)

} // namespace Neleo
