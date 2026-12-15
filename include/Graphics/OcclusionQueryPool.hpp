#pragma once

/**
 * @file OcclusionQueryPool.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de OcclusionQueryPool.
 */

#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief [RTR4 Ola 5 - Cap. 19.7] Pool de Occlusion Culling con doble buffer (1 frame de latencia, Zero-Alloc).
 *
 * - Windows OpenGL 3.3 Core: GL_ANY_SAMPLES_PASSED hardware occlusion queries.
 * - Wii U GX2: Conservative Software Z-Buffer Occlusion (64x36) con 1 frame de latencia
 *   (WUT no expone GX2BeginOcclusionQuery) y guarda ProcUI/Foreground.
 */
class OcclusionQueryPool {
public:
    static constexpr uint32_t MAX_QUERIES = 64u;
    static constexpr uint32_t RING_FRAMES = 2u;
    static constexpr uint32_t SW_ZBUF_W = 64u;
    static constexpr uint32_t SW_ZBUF_H = 36u;

    OcclusionQueryPool() noexcept = default;
    ~OcclusionQueryPool() { Shutdown(); }

    OcclusionQueryPool(const OcclusionQueryPool&) = delete;
    OcclusionQueryPool& operator=(const OcclusionQueryPool&) = delete;
    OcclusionQueryPool(OcclusionQueryPool&&) = delete;
    OcclusionQueryPool& operator=(OcclusionQueryPool&&) = delete;

    bool Initialize() noexcept;
    void Shutdown() noexcept;

    void BeginFrame() noexcept;
    void BeginQuery(uint32_t slot) noexcept;
    void EndQuery(uint32_t slot) noexcept;

    void SubmitOccluderBox(const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept;
    void TestQueryBox(uint32_t slot, const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept;
    void MarkConservativeVisible(uint32_t slot) noexcept;

    [[nodiscard]] bool IsVisibleLastFrame(uint32_t slot) const noexcept;
    [[nodiscard]] uint32_t GetCulledCount() const noexcept;
    [[nodiscard]] uint32_t GetActiveQueryCount() const noexcept { return m_activeQueriesLastFrame; }
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

private:
    bool m_initialized{false};
    uint32_t m_writeRing{0u};
    uint32_t m_readRing{1u};
    uint32_t m_activeQueriesLastFrame{0u};
    uint32_t m_activeQueriesThisFrame{0u};

    std::array<bool, MAX_QUERIES> m_lastVisible{};
    std::array<bool, MAX_QUERIES> m_hasLastResult{};
    std::array<std::array<bool, MAX_QUERIES>, RING_FRAMES> m_submittedInRing{};
    std::array<std::array<bool, MAX_QUERIES>, RING_FRAMES> m_pendingVisible{};

#if defined(__WIIU__) || defined(__wiiu__)
    std::array<float, SW_ZBUF_W * SW_ZBUF_H> m_swDepth{};
#else
    std::array<std::array<uint32_t, MAX_QUERIES>, RING_FRAMES> m_glQueries{};
    uint32_t m_activeQuerySlot{MAX_QUERIES};
    bool m_queriesAllocated{false};
#endif
};

} // namespace Neleo::Graphics
