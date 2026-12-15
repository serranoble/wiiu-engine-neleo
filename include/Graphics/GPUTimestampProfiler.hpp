#pragma once

/**
 * @file GPUTimestampProfiler.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de GPUTimestampProfiler.
 */

#include <array>
#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief [RTR4 Ola 5 - Cap. 18.1-18.3] Profiler de GPU por pase (Zero-Alloc, 1 frame de latencia).
 *
 * - Windows OpenGL 3.3 Core: GL_TIMESTAMP (glQueryCounter) con fallback a GL_TIME_ELAPSED.
 * - Wii U GX2: GX2GetLastSubmittedTimeStamp / GX2GetRetiredTimeStamp + OSGetSystemTime / OSTimerClockSpeed.
 */
class GPUTimestampProfiler {
public:
    static constexpr uint32_t MAX_PASSES = 16u;
    static constexpr uint32_t RING_FRAMES = 2u;

    GPUTimestampProfiler() noexcept = default;
    ~GPUTimestampProfiler() { Shutdown(); }

    GPUTimestampProfiler(const GPUTimestampProfiler&) = delete;
    GPUTimestampProfiler& operator=(const GPUTimestampProfiler&) = delete;
    GPUTimestampProfiler(GPUTimestampProfiler&&) = delete;
    GPUTimestampProfiler& operator=(GPUTimestampProfiler&&) = delete;

    bool Initialize() noexcept;
    void Shutdown() noexcept;

    void BeginFrame() noexcept;
    void BeginPass(uint32_t passIndex, const char* name = nullptr) noexcept;
    void EndPass(uint32_t passIndex) noexcept;
    void EndFrame() noexcept;

    [[nodiscard]] float GetLastPassGpuUs(uint32_t passIndex) const noexcept;
    [[nodiscard]] float GetTotalGpuMs() const noexcept { return m_totalGpuMs; }
    [[nodiscard]] uint32_t GetRecordedPassCount() const noexcept { return m_lastPassCount; }
    [[nodiscard]] const char* GetPassName(uint32_t passIndex) const noexcept;
    [[nodiscard]] bool IsSupported() const noexcept { return m_supported; }
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

private:
    bool m_initialized{false};
    bool m_supported{false};
    uint32_t m_writeRing{0u};
    uint32_t m_readRing{1u};
    uint32_t m_lastPassCount{0u};
    uint32_t m_currentPassCount{0u};
    float m_totalGpuMs{0.0f};

    std::array<float, MAX_PASSES> m_lastPassUs{};
    std::array<const char*, MAX_PASSES> m_passNames{};
    std::array<std::array<bool, MAX_PASSES>, RING_FRAMES> m_passSubmitted{};

#if defined(__WIIU__) || defined(__wiiu__)
    uint64_t m_prevRetiredTs{0u};
    uint64_t m_prevSubmittedTs{0u};
    std::array<uint64_t, MAX_PASSES> m_passStartTicks{};
    std::array<std::array<float, MAX_PASSES>, RING_FRAMES> m_ringPassUs{};
#else
    std::array<std::array<uint32_t, MAX_PASSES>, RING_FRAMES> m_glStartQueries{};
    std::array<std::array<uint32_t, MAX_PASSES>, RING_FRAMES> m_glEndQueries{};
    bool m_useTimeElapsedFallback{false};
    bool m_queriesAllocated{false};
#endif
};

} // namespace Neleo::Graphics
