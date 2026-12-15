#include "Graphics/OcclusionQueryPool.hpp"
#include "Graphics/GL/GLFunctions.hpp"

namespace Neleo::Graphics {

bool OcclusionQueryPool::Initialize() noexcept {
    if (m_initialized) {
        return true;
    }
    m_writeRing = 0u;
    m_readRing = 1u;
    m_activeQueriesLastFrame = 0u;
    m_activeQueriesThisFrame = 0u;
    m_activeQuerySlot = MAX_QUERIES;
    m_lastVisible.fill(true);
    m_hasLastResult.fill(false);
    for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
        m_submittedInRing[r].fill(false);
        m_pendingVisible[r].fill(true);
        m_glQueries[r].fill(0u);
    }

    m_queriesAllocated = false;
    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (gl.GenQueries && gl.BeginQuery && gl.EndQuery && gl.GetQueryObjectuiv) {
            for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
                gl.GenQueries(static_cast<GL::GLsizei>(MAX_QUERIES), m_glQueries[r].data());
            }
            m_queriesAllocated = (m_glQueries[0][0] != 0u) && (m_glQueries[1][0] != 0u);
        }
    }

    m_initialized = true;
    return true;
}

void OcclusionQueryPool::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
    if (m_queriesAllocated && GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (m_activeQuerySlot != MAX_QUERIES && gl.EndQuery) {
            gl.EndQuery(GL::GL_ANY_SAMPLES_PASSED_VAL);
            m_activeQuerySlot = MAX_QUERIES;
        }
        if (gl.DeleteQueries) {
            for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
                gl.DeleteQueries(static_cast<GL::GLsizei>(MAX_QUERIES), m_glQueries[r].data());
                m_glQueries[r].fill(0u);
            }
        }
    }
    m_activeQuerySlot = MAX_QUERIES;
    m_queriesAllocated = false;
    m_lastVisible.fill(true);
    m_hasLastResult.fill(false);
    m_initialized = false;
}

void OcclusionQueryPool::BeginFrame() noexcept {
    if (!m_initialized) {
        return;
    }

    const auto& gl = GL::GetFunctions();
    if (m_queriesAllocated && GL::IsLoaded() && m_activeQuerySlot != MAX_QUERIES && gl.EndQuery) {
        gl.EndQuery(GL::GL_ANY_SAMPLES_PASSED_VAL);
    }
    m_activeQuerySlot = MAX_QUERIES;

    m_writeRing = (m_writeRing + 1u) % RING_FRAMES;
    m_readRing = 1u - m_writeRing;

    uint32_t resolved = 0u;
    for (uint32_t i = 0u; i < MAX_QUERIES; ++i) {
        if (m_submittedInRing[m_readRing][i]) {
            if (m_queriesAllocated && m_glQueries[m_readRing][i] != 0u && gl.GetQueryObjectuiv) {
                GL::GLuint available = 0u;
                gl.GetQueryObjectuiv(m_glQueries[m_readRing][i], GL::GL_QUERY_RESULT_AVAILABLE_VAL, &available);
                if (available != 0u) {
                    GL::GLuint passed = 1u;
                    gl.GetQueryObjectuiv(m_glQueries[m_readRing][i], GL::GL_QUERY_RESULT_VAL, &passed);
                    m_lastVisible[i] = (passed != 0u);
                    m_hasLastResult[i] = true;
                } else if (!m_hasLastResult[i]) {
                    m_lastVisible[i] = true; // Conservador si aun no hay resultado previo
                }
            } else {
                m_lastVisible[i] = true;
                m_hasLastResult[i] = true;
            }
            ++resolved;
        }
        m_submittedInRing[m_writeRing][i] = false;
        m_pendingVisible[m_writeRing][i] = true;
    }

    m_activeQueriesLastFrame = resolved;
    m_activeQueriesThisFrame = 0u;
}

void OcclusionQueryPool::BeginQuery(uint32_t slot) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES || m_activeQuerySlot != MAX_QUERIES) {
        return;
    }
    if (!m_submittedInRing[m_writeRing][slot]) {
        m_submittedInRing[m_writeRing][slot] = true;
        ++m_activeQueriesThisFrame;
    }
    m_activeQuerySlot = slot;
    if (m_queriesAllocated && GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (gl.BeginQuery && m_glQueries[m_writeRing][slot] != 0u) {
            gl.BeginQuery(GL::GL_ANY_SAMPLES_PASSED_VAL, m_glQueries[m_writeRing][slot]);
        }
    }
}

void OcclusionQueryPool::EndQuery(uint32_t slot) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES || m_activeQuerySlot != slot) {
        return;
    }
    if (m_queriesAllocated && GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (gl.EndQuery && m_glQueries[m_writeRing][slot] != 0u) {
            gl.EndQuery(GL::GL_ANY_SAMPLES_PASSED_VAL);
        }
    }
    m_activeQuerySlot = MAX_QUERIES;
}

void OcclusionQueryPool::SubmitOccluderBox(const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept {
    (void)worldBounds;
    (void)viewProj;
}

void OcclusionQueryPool::TestQueryBox(uint32_t slot, const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept {
    (void)slot;
    (void)worldBounds;
    (void)viewProj;
}

void OcclusionQueryPool::MarkConservativeVisible(uint32_t slot) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES) {
        return;
    }
    if (m_activeQuerySlot == slot) {
        EndQuery(slot);
    }
    m_lastVisible[slot] = true;
    m_hasLastResult[slot] = false;
    m_pendingVisible[m_writeRing][slot] = true;
    m_submittedInRing[m_writeRing][slot] = false;
}

bool OcclusionQueryPool::IsVisibleLastFrame(uint32_t slot) const noexcept {
    if (!m_initialized || slot >= MAX_QUERIES || !m_hasLastResult[slot]) {
        return true;
    }
    return m_lastVisible[slot];
}

uint32_t OcclusionQueryPool::GetCulledCount() const noexcept {
    if (!m_initialized) {
        return 0u;
    }
    uint32_t culled = 0u;
    for (uint32_t i = 0u; i < MAX_QUERIES; ++i) {
        if (m_hasLastResult[i] && !m_lastVisible[i]) {
            ++culled;
        }
    }
    return culled;
}

} // namespace Neleo::Graphics
