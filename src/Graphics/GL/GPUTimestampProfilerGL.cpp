#include "Graphics/GPUTimestampProfiler.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include <algorithm>
#include <cmath>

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
        m_glStartQueries[r].fill(0u);
        m_glEndQueries[r].fill(0u);
    }

    m_supported = false;
    m_queriesAllocated = false;
    m_useTimeElapsedFallback = false;

    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        const bool hasTimestamp = (gl.GenQueries && gl.QueryCounter && gl.GetQueryObjectui64v);
        const bool hasTimeElapsed = (gl.GenQueries && gl.BeginQuery && gl.EndQuery && gl.GetQueryObjectui64v);
        if (hasTimestamp || hasTimeElapsed) {
            for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
                gl.GenQueries(static_cast<GL::GLsizei>(MAX_PASSES), m_glStartQueries[r].data());
                gl.GenQueries(static_cast<GL::GLsizei>(MAX_PASSES), m_glEndQueries[r].data());
            }
            m_queriesAllocated = (m_glStartQueries[0][0] != 0u);
            m_useTimeElapsedFallback = !hasTimestamp;
            m_supported = m_queriesAllocated;
        }
    }

    m_initialized = true;
    return true;
}

void GPUTimestampProfiler::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
    if (m_queriesAllocated && GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (gl.DeleteQueries) {
            for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
                gl.DeleteQueries(static_cast<GL::GLsizei>(MAX_PASSES), m_glStartQueries[r].data());
                gl.DeleteQueries(static_cast<GL::GLsizei>(MAX_PASSES), m_glEndQueries[r].data());
                m_glStartQueries[r].fill(0u);
                m_glEndQueries[r].fill(0u);
            }
        }
    }
    m_queriesAllocated = false;
    m_supported = false;
    m_lastPassUs.fill(0.0f);
    m_totalGpuMs = 0.0f;
    m_initialized = false;
}

void GPUTimestampProfiler::BeginFrame() noexcept {
    if (!m_initialized) {
        return;
    }
    m_writeRing = (m_writeRing + 1u) % RING_FRAMES;
    m_readRing = 1u - m_writeRing;

    const auto& gl = GL::GetFunctions();
    float totalUs = 0.0f;
    uint32_t count = 0u;

    for (uint32_t i = 0u; i < MAX_PASSES; ++i) {
        if (m_passSubmitted[m_readRing][i] && m_queriesAllocated && gl.GetQueryObjectui64v) {
            if (!m_useTimeElapsedFallback) {
                GL::GLuint avail0 = 0u;
                GL::GLuint avail1 = 0u;
                if (gl.GetQueryObjectuiv) {
                    gl.GetQueryObjectuiv(m_glStartQueries[m_readRing][i], GL::GL_QUERY_RESULT_AVAILABLE_VAL, &avail0);
                    gl.GetQueryObjectuiv(m_glEndQueries[m_readRing][i], GL::GL_QUERY_RESULT_AVAILABLE_VAL, &avail1);
                } else {
                    avail0 = 1u;
                    avail1 = 1u;
                }
                if (avail0 != 0u && avail1 != 0u) {
                    uint64_t t0 = 0u;
                    uint64_t t1 = 0u;
                    gl.GetQueryObjectui64v(m_glStartQueries[m_readRing][i], GL::GL_QUERY_RESULT_VAL, &t0);
                    gl.GetQueryObjectui64v(m_glEndQueries[m_readRing][i], GL::GL_QUERY_RESULT_VAL, &t1);
                    const double us = (t1 >= t0) ? (static_cast<double>(t1 - t0) * 0.001) : 0.0;
                    const float fus = static_cast<float>(us);
                    m_lastPassUs[i] = (std::isfinite(fus) && fus >= 0.0f) ? fus : 0.0f;
                }
            } else {
                GL::GLuint avail = 0u;
                if (gl.GetQueryObjectuiv) {
                    gl.GetQueryObjectuiv(m_glEndQueries[m_readRing][i], GL::GL_QUERY_RESULT_AVAILABLE_VAL, &avail);
                } else {
                    avail = 1u;
                }
                if (avail != 0u) {
                    uint64_t ns = 0u;
                    gl.GetQueryObjectui64v(m_glEndQueries[m_readRing][i], GL::GL_QUERY_RESULT_VAL, &ns);
                    const float fus = static_cast<float>(static_cast<double>(ns) * 0.001);
                    m_lastPassUs[i] = (std::isfinite(fus) && fus >= 0.0f) ? fus : 0.0f;
                }
            }
            totalUs += m_lastPassUs[i];
            EngineProfiler::Instance().SetRecordedPassGpuUs(i, m_lastPassUs[i]);
            count = i + 1u;
        } else {
            m_lastPassUs[i] = 0.0f;
        }
        m_passSubmitted[m_writeRing][i] = false;
    }

    m_totalGpuMs = std::isfinite(totalUs) ? (totalUs * 0.001f) : 0.0f;
    m_lastPassCount = count;
    m_currentPassCount = 0u;
}

void GPUTimestampProfiler::BeginPass(uint32_t passIndex, const char* name) noexcept {
    if (!m_initialized || passIndex >= MAX_PASSES) {
        return;
    }
    if (name) {
        m_passNames[passIndex] = name;
    }
    m_passSubmitted[m_writeRing][passIndex] = true;
    m_currentPassCount = std::max(m_currentPassCount, passIndex + 1u);

    if (!m_queriesAllocated || !GL::IsLoaded()) {
        return;
    }
    const auto& gl = GL::GetFunctions();
    if (!m_useTimeElapsedFallback && gl.QueryCounter && m_glStartQueries[m_writeRing][passIndex] != 0u) {
        gl.QueryCounter(m_glStartQueries[m_writeRing][passIndex], GL::GL_TIMESTAMP_VAL);
    } else if (m_useTimeElapsedFallback && gl.BeginQuery && m_glEndQueries[m_writeRing][passIndex] != 0u) {
        gl.BeginQuery(GL::GL_TIME_ELAPSED_VAL, m_glEndQueries[m_writeRing][passIndex]);
    }
}

void GPUTimestampProfiler::EndPass(uint32_t passIndex) noexcept {
    if (!m_initialized || passIndex >= MAX_PASSES || !m_queriesAllocated || !GL::IsLoaded()) {
        return;
    }
    const auto& gl = GL::GetFunctions();
    if (!m_useTimeElapsedFallback && gl.QueryCounter && m_glEndQueries[m_writeRing][passIndex] != 0u) {
        gl.QueryCounter(m_glEndQueries[m_writeRing][passIndex], GL::GL_TIMESTAMP_VAL);
    } else if (m_useTimeElapsedFallback && gl.EndQuery) {
        gl.EndQuery(GL::GL_TIME_ELAPSED_VAL);
    }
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
