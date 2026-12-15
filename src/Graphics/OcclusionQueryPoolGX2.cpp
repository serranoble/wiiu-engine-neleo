#include "Graphics/OcclusionQueryPool.hpp"
#include "Core/Window.hpp"
#include <algorithm>
#include <cmath>

#if defined(__WIIU__) || defined(__wiiu__)
#include <proc_ui/procui.h>
#endif

namespace Neleo::Graphics {

namespace {

bool ProjectAABBToNDC(const SpatialAABB& b,
                      const Matrix4x4& vp,
                      float& outMinX,
                      float& outMinY,
                      float& outMaxX,
                      float& outMaxY,
                      float& outMinZ,
                      float& outMaxZ) noexcept {
    outMinX = 1e30f;
    outMinY = 1e30f;
    outMaxX = -1e30f;
    outMaxY = -1e30f;
    outMinZ = 1e30f;
    outMaxZ = -1e30f;

    for (uint32_t c = 0u; c < 8u; ++c) {
        const float px = (c & 1u) ? b.max.x : b.min.x;
        const float py = (c & 2u) ? b.max.y : b.min.y;
        const float pz = (c & 4u) ? b.max.z : b.min.z;

        const float cx = vp.m[0] * px + vp.m[4] * py + vp.m[8]  * pz + vp.m[12];
        const float cy = vp.m[1] * px + vp.m[5] * py + vp.m[9]  * pz + vp.m[13];
        const float cz = vp.m[2] * px + vp.m[6] * py + vp.m[10] * pz + vp.m[14];
        const float cw = vp.m[3] * px + vp.m[7] * py + vp.m[11] * pz + vp.m[15];
        if (cw <= 0.05f) {
            return false;
        }
        const float invW = 1.0f / cw;
        const float nx = cx * invW;
        const float ny = cy * invW;
        const float nz = cz * invW;
        outMinX = std::min(outMinX, nx);
        outMinY = std::min(outMinY, ny);
        outMaxX = std::max(outMaxX, nx);
        outMaxY = std::max(outMaxY, ny);
        outMinZ = std::min(outMinZ, nz);
        outMaxZ = std::max(outMaxZ, nz);
    }
    return true;
}

} // namespace

bool OcclusionQueryPool::Initialize() noexcept {
    if (m_initialized) {
        return true;
    }
    m_writeRing = 0u;
    m_readRing = 1u;
    m_activeQueriesLastFrame = 0u;
    m_activeQueriesThisFrame = 0u;
    m_lastVisible.fill(true);
    m_hasLastResult.fill(false);
    for (uint32_t r = 0u; r < RING_FRAMES; ++r) {
        m_submittedInRing[r].fill(false);
        m_pendingVisible[r].fill(true);
    }
    m_swDepth.fill(1.0f);
    m_initialized = true;
    return true;
}

void OcclusionQueryPool::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
    m_lastVisible.fill(true);
    m_hasLastResult.fill(false);
    m_initialized = false;
}

void OcclusionQueryPool::BeginFrame() noexcept {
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
#endif

    m_writeRing = (m_writeRing + 1u) % RING_FRAMES;
    m_readRing = 1u - m_writeRing;

    uint32_t resolved = 0u;
    for (uint32_t i = 0u; i < MAX_QUERIES; ++i) {
        if (m_submittedInRing[m_readRing][i]) {
            m_lastVisible[i] = m_pendingVisible[m_readRing][i];
            m_hasLastResult[i] = true;
            ++resolved;
        }
        m_submittedInRing[m_writeRing][i] = false;
        m_pendingVisible[m_writeRing][i] = true;
    }
    m_activeQueriesLastFrame = resolved;
    m_activeQueriesThisFrame = 0u;
    m_swDepth.fill(1.0f);
}

void OcclusionQueryPool::BeginQuery(uint32_t slot) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES) {
        return;
    }
    if (!m_submittedInRing[m_writeRing][slot]) {
        m_submittedInRing[m_writeRing][slot] = true;
        ++m_activeQueriesThisFrame;
    }
}

void OcclusionQueryPool::EndQuery(uint32_t slot) noexcept {
    (void)slot;
}

void OcclusionQueryPool::SubmitOccluderBox(const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept {
    if (!m_initialized) {
        return;
    }
    float minX, minY, maxX, maxY, minZ, maxZ;
    if (!ProjectAABBToNDC(worldBounds, viewProj, minX, minY, maxX, maxY, minZ, maxZ)) {
        return;
    }
    if (maxX < -1.0f || minX > 1.0f || maxY < -1.0f || minY > 1.0f || maxZ > 1.0f) {
        return;
    }

    // Margen conservador interno del 15% para evitar falsa oclusion en bordes oblicuos
    const float insetX = (maxX - minX) * 0.15f;
    const float insetY = (maxY - minY) * 0.15f;
    const float cMinX = std::clamp(minX + insetX, -1.0f, 1.0f);
    const float cMaxX = std::clamp(maxX - insetX, -1.0f, 1.0f);
    const float cMinY = std::clamp(minY + insetY, -1.0f, 1.0f);
    const float cMaxY = std::clamp(maxY - insetY, -1.0f, 1.0f);
    if (cMinX >= cMaxX || cMinY >= cMaxY) {
        return;
    }

    const uint32_t px0 = static_cast<uint32_t>(std::clamp((cMinX * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_W), 0.0f, static_cast<float>(SW_ZBUF_W - 1u)));
    const uint32_t px1 = static_cast<uint32_t>(std::clamp((cMaxX * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_W), 0.0f, static_cast<float>(SW_ZBUF_W - 1u)));
    const uint32_t py0 = static_cast<uint32_t>(std::clamp((cMinY * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_H), 0.0f, static_cast<float>(SW_ZBUF_H - 1u)));
    const uint32_t py1 = static_cast<uint32_t>(std::clamp((cMaxY * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_H), 0.0f, static_cast<float>(SW_ZBUF_H - 1u)));
    const float occZ = std::clamp(maxZ, -1.0f, 1.0f);

    for (uint32_t y = py0; y <= py1; ++y) {
        float* row = &m_swDepth[y * SW_ZBUF_W];
        for (uint32_t x = px0; x <= px1; ++x) {
            if (occZ < row[x]) {
                row[x] = occZ;
            }
        }
    }
}

void OcclusionQueryPool::TestQueryBox(uint32_t slot, const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES) {
        return;
    }
    if (!m_submittedInRing[m_writeRing][slot]) {
        m_submittedInRing[m_writeRing][slot] = true;
        ++m_activeQueriesThisFrame;
    }

    float minX, minY, maxX, maxY, minZ, maxZ;
    if (!ProjectAABBToNDC(worldBounds, viewProj, minX, minY, maxX, maxY, minZ, maxZ)) {
        m_pendingVisible[m_writeRing][slot] = true;
        return;
    }
    if (maxX < -1.0f || minX > 1.0f || maxY < -1.0f || minY > 1.0f) {
        m_pendingVisible[m_writeRing][slot] = true;
        return;
    }

    const uint32_t px0 = static_cast<uint32_t>(std::clamp((std::max(minX, -1.0f) * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_W), 0.0f, static_cast<float>(SW_ZBUF_W - 1u)));
    const uint32_t px1 = static_cast<uint32_t>(std::clamp((std::min(maxX,  1.0f) * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_W), 0.0f, static_cast<float>(SW_ZBUF_W - 1u)));
    const uint32_t py0 = static_cast<uint32_t>(std::clamp((std::max(minY, -1.0f) * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_H), 0.0f, static_cast<float>(SW_ZBUF_H - 1u)));
    const uint32_t py1 = static_cast<uint32_t>(std::clamp((std::min(maxY,  1.0f) * 0.5f + 0.5f) * static_cast<float>(SW_ZBUF_H), 0.0f, static_cast<float>(SW_ZBUF_H - 1u)));

    bool anyVisible = false;
    const float testZ = minZ - 0.002f;
    for (uint32_t y = py0; y <= py1 && !anyVisible; ++y) {
        const float* row = &m_swDepth[y * SW_ZBUF_W];
        for (uint32_t x = px0; x <= px1; ++x) {
            if (testZ <= row[x]) {
                anyVisible = true;
                break;
            }
        }
    }
    m_pendingVisible[m_writeRing][slot] = anyVisible;
}

void OcclusionQueryPool::MarkConservativeVisible(uint32_t slot) noexcept {
    if (!m_initialized || slot >= MAX_QUERIES) {
        return;
    }
    m_lastVisible[slot] = true;
    m_hasLastResult[slot] = false;
    m_pendingVisible[m_writeRing][slot] = true;
    m_submittedInRing[m_writeRing][slot] = false;
}

bool OcclusionQueryPool::IsVisibleLastFrame(uint32_t slot) const noexcept {
    if (!m_initialized || slot >= MAX_QUERIES || !m_hasLastResult[slot]) {
        return true; // Conservador cuando no hay resultado previo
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
