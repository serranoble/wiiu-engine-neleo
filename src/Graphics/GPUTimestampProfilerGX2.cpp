#include "Graphics/GPUTimestampProfiler.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/Window.hpp"
#include <algorithm>
#include <cmath>

#if defined(__WIIU__) || defined(__wiiu__)
#include <coreinit/time.h>
#include <gx2/event.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo::Graphics {

bool GPUTimestampProfiler::Initialize() noexcept {
    if (m_initialized) {
        return true;
    }
    m_writeRing = 0u;
    m_readRing = 1u;
    m_lastPassCount = 0u;
    m_currentPassCount = 0u;
    m_totalGpuMs = 0.0f;
    m_lastPassUs.fill(0.0f);
    m_passNames.fill(nullptr);
    for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
        m_passSubmitted[r].fill(false);
        m_ringPassUs[r].fill(0.0f);
    }
    m_passStartTicks.fill(0u);
    m_prevRetiredTs = 0u;
    m_prevSubmittedTs = 0u;
    m_supported = true;
    m_initialized = true;
    return true;
}

void GPUTimestampProfiler::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    (void)Window::HasForeground();
    (void)Window::IsExitingProcUI();
#endif
    m_lastPassUs.fill(0.0f);
    m_totalGpuMs = 0.0f;
    m_initialized = false;
}

void GPUTimestampProfiler::BeginFrame() noexcept {
    if (!m_initialized) {
        return;
    }
    if (!Window::HasForeground() || Window::IsExitingProcUI()) {
        return;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    if (ProcUIInShutdown()) {
        return;
    }

    m_writeRing = (m_writeRing + 1u) % RING_FRAMES;
    m_readRing = 1u - m_writeRing;

    const uint64_t retiredNow = static_cast<uint64_t>(GX2GetRetiredTimeStamp());
    const uint64_t submittedNow = static_cast<uint64_t>(GX2GetLastSubmittedTimeStamp());
    const uint64_t timerFreq = static_cast<uint64_t>(OSTimerClockSpeed);
    const double ticksToUs = (timerFreq > 0u) ? (1000000.0 / static_cast<double>(timerFreq)) : 0.0;

    float retiredFrameUs = 0.0f;
    if (m_prevRetiredTs > 0u && retiredNow >= m_prevRetiredTs) {
        retiredFrameUs = static_cast<float>(static_cast<double>(retiredNow - m_prevRetiredTs) * ticksToUs);
        if (!std::isfinite(retiredFrameUs) || retiredFrameUs < 0.0f || retiredFrameUs > 200000.0f) {
            retiredFrameUs = 0.0f;
        }
    }
    m_prevRetiredTs = retiredNow;
    m_prevSubmittedTs = submittedNow;

    float sumUs = 0.0f;
    uint32_t count = 0u;
    for (uint32_t i = 0u; i < MAX_PASSES; ++i) {
        if (m_passSubmitted[m_readRing][i]) {
            const float v = m_ringPassUs[m_readRing][i];
            m_lastPassUs[i] = std::isfinite(v) ? std::max(0.0f, v) : 0.0f;
            sumUs += m_lastPassUs[i];
            EngineProfiler::Instance().SetRecordedPassGpuUs(i, m_lastPassUs[i]);
            count = i + 1u;
        } else {
            m_lastPassUs[i] = 0.0f;
        }
        m_passSubmitted[m_writeRing][i] = false;
        m_ringPassUs[m_writeRing][i] = 0.0f;
    }

    const float totalUs = (sumUs > 0.01f) ? sumUs : retiredFrameUs;
    m_totalGpuMs = std::isfinite(totalUs) ? (totalUs * 0.001f) : 0.0f;
    m_lastPassCount = count;
    m_currentPassCount = 0u;
#else
    (void)m_prevRetiredTs;
    (void)m_prevSubmittedTs;
#endif
}

void GPUTimestampProfiler::BeginPass(uint32_t passIndex, const char* name) noexcept {
    if (!m_initialized || passIndex >= MAX_PASSES) {
        return;
    }
    if (!Window::HasForeground() || Window::IsExitingProcUI()) {
        return;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    if (ProcUIInShutdown()) {
        return;
    }
    if (name) {
        m_passNames[passIndex] = name;
    }
    m_passStartTicks[passIndex] = static_cast<uint64_t>(OSGetSystemTime());
    m_passSubmitted[m_writeRing][passIndex] = true;
    m_currentPassCount = std::max(m_currentPassCount, passIndex + 1u);
#else
    (void)name;
#endif
}

void GPUTimestampProfiler::EndPass(uint32_t passIndex) noexcept {
    if (!m_initialized || passIndex >= MAX_PASSES) {
        return;
    }
    if (!Window::HasForeground() || Window::IsExitingProcUI()) {
        return;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    if (ProcUIInShutdown() || !m_passSubmitted[m_writeRing][passIndex]) {
        return;
    }
    const uint64_t endCpuTs = static_cast<uint64_t>(OSGetSystemTime());
    const uint64_t subEnd = static_cast<uint64_t>(GX2GetLastSubmittedTimeStamp());
    const uint64_t startTs = m_passStartTicks[passIndex];
    const uint64_t timerFreq = static_cast<uint64_t>(OSTimerClockSpeed);
    const double ticksToUs = (timerFreq > 0u) ? (1000000.0 / static_cast<double>(timerFreq)) : 0.0;
    const uint64_t deltaTicks = (endCpuTs >= startTs) ? (endCpuTs - startTs) : 0u;
    float us = static_cast<float>(static_cast<double>(deltaTicks) * ticksToUs);
    if (subEnd > m_prevSubmittedTs) {
        const float subUs = static_cast<float>(static_cast<double>(subEnd - m_prevSubmittedTs) * ticksToUs);
        if (std::isfinite(subUs) && subUs > 0.0f && subUs < 50000.0f) {
            us = std::max(us, subUs * 0.25f);
        }
    }
    m_ringPassUs[m_writeRing][passIndex] = (std::isfinite(us) && us >= 0.0f) ? us : 0.0f;
#endif
}

void GPUTimestampProfiler::EndFrame() noexcept {
}

float GPUTimestampProfiler::GetLastPassGpuUs(uint32_t passIndex) const noexcept {
    if (!m_initialized || passIndex >= MAX_PASSES) {
        return 0.0f;
    }
    return m_lastPassUs[passIndex];
}

const char* GPUTimestampProfiler::GetPassName(uint32_t passIndex) const noexcept {
    return (passIndex < MAX_PASSES && m_passNames[passIndex]) ? m_passNames[passIndex] : "PASS";
}

} // namespace Neleo::Graphics
