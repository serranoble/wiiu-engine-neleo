#pragma once

/**
 * @file EngineProfiler.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de EngineProfiler.
 */

#include "Platform/PlatformClock.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief [OPT-461] Zonas fijas de perfilado CPU Zero-Alloc (GEA Cap. 9.8).
 * Indizado directo O(1) sin hashing de strings ni asignaciones en heap.
 */
enum class ProfileZone : uint8_t {
    FrameUpdate  = 0u,
    Render3D     = 1u,
    QueueFlush   = 2u,
    Render2D     = 3u,
    PostFX       = 4u,
    ShadowPass   = 5u,
    DepthPrePass = 6u,
    OpaquePBR    = 7u,
    SkyboxWater  = 8u,
    Count        = 9u
};

/**
 * @brief Entrada estatica de un pase ejecutado en el RenderGraph para telemetria jerarquica (Zero-Alloc).
 */
struct RecordedPassEntry {
    const char* name{nullptr};
    ProfileZone zone{ProfileZone::Render3D};
    float lastUs{0.0f};
    float lastGpuUs{0.0f};
    bool enabled{true};
};

/**
 * @brief [OPT-461 / OPT-474] Profiler CPU jerarquico ligero y determinista (Wii U OSGetSystemTime / Win32 QPC).
 * Mantiene acumulador del frame actual, ultimo frame (us), media movil exponencial (us)
 * y registro de pases ejecutados por frame sin asignaciones dinamicas.
 * Disenado con afinidad estricta al hilo principal (Main/Render thread, Zero-Alloc lock-free).
 */
class EngineProfiler {
public:
    static constexpr uint32_t ZONE_COUNT = static_cast<uint32_t>(ProfileZone::Count);
    static constexpr uint32_t MAX_RECORDED_PASSES = 16u;

    static EngineProfiler& Instance() noexcept {
        static EngineProfiler s_instance;
        return s_instance;
    }

    EngineProfiler(const EngineProfiler&) = delete;
    EngineProfiler& operator=(const EngineProfiler&) = delete;
    EngineProfiler(EngineProfiler&&) = delete;
    EngineProfiler& operator=(EngineProfiler&&) = delete;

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

    void ResetAll() noexcept {
        m_currentTicks.fill(0u);
        m_lastUs.fill(0.0f);
        m_smoothedUs.fill(0.0f);
        m_recordedPasses.fill(RecordedPassEntry{});
        m_recordedPassCount = 0u;
        m_frameIndex = 0u;
    }

    void ClearRecordedPasses() noexcept {
        m_recordedPassCount = 0u;
        for (auto& e : m_recordedPasses) {
            e.lastGpuUs = 0.0f;
        }
    }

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

    void SetRecordedPassGpuUs(uint32_t idx, float gpuUs) noexcept {
        if (idx < MAX_RECORDED_PASSES) {
            m_recordedPasses[idx].lastGpuUs = (gpuUs >= 0.0f) ? gpuUs : 0.0f;
        }
    }

    [[nodiscard]] float GetTotalGpuPassUs() const noexcept {
        float total = 0.0f;
        const uint32_t count = (m_recordedPassCount < MAX_RECORDED_PASSES) ? m_recordedPassCount : MAX_RECORDED_PASSES;
        for (uint32_t i = 0u; i < count; ++i) {
            total += m_recordedPasses[i].lastGpuUs;
        }
        return total;
    }

    [[nodiscard]] uint32_t GetRecordedPassCount() const noexcept { return m_recordedPassCount; }

    [[nodiscard]] const RecordedPassEntry& GetRecordedPass(uint32_t idx) const noexcept {
        static constexpr RecordedPassEntry kEmpty{};
        return (idx < m_recordedPassCount) ? m_recordedPasses[idx] : kEmpty;
    }

    void AddZoneTicks(ProfileZone zone, uint64_t ticks) noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        if (idx < ZONE_COUNT) {
            m_currentTicks[idx] += ticks;
        }
    }

    [[nodiscard]] float GetSmoothedUs(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_smoothedUs[idx] : 0.0f;
    }

    [[nodiscard]] float GetLastUs(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_lastUs[idx] : 0.0f;
    }

    [[nodiscard]] uint64_t GetCurrentTicks(ProfileZone zone) const noexcept {
        const uint32_t idx = static_cast<uint32_t>(zone);
        return (idx < ZONE_COUNT) ? m_currentTicks[idx] : 0u;
    }

    [[nodiscard]] uint32_t GetFrameIndex() const noexcept { return m_frameIndex; }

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
    explicit ScopedProfileZone(ProfileZone zone) noexcept
        : m_zone(zone), m_startTicks(PlatformClock::GetPerformanceCounter()) {}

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

#define NELEO_PROFILE_SCOPE_CONCAT_IMPL(a, b) a##b
#define NELEO_PROFILE_SCOPE_CONCAT(a, b) NELEO_PROFILE_SCOPE_CONCAT_IMPL(a, b)
#define NELEO_PROFILE_SCOPE(zone) ::Neleo::ScopedProfileZone NELEO_PROFILE_SCOPE_CONCAT(neleoProfScope_, __LINE__)(zone)

} // namespace Neleo
