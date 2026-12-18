#pragma once

/**
 * @file OcclusionQueryPool.hpp
 * @ingroup engine_graphics
 * @brief Pool de consultas de oclusión con doble buffer (GL_ANY_SAMPLES_PASSED y SW Z-Buffer).
 */

#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief Pool de Occlusion Culling con doble buffer (1 frame de latencia, sin asignaciones dinámicas).
 *
 * - Windows OpenGL 3.3 Core: consultas de oclusión por hardware (`GL_ANY_SAMPLES_PASSED`).
 * - Wii U GX2: Conservative Software Z-Buffer Occlusion (64x36) con 1 frame de latencia
 *   y guarda ProcUI/Foreground.
 */
class OcclusionQueryPool {
public:
    static constexpr uint32_t MAX_QUERIES = 64u; ///< Número máximo de consultas de oclusión simultáneas.
    static constexpr uint32_t RING_FRAMES = 2u;  ///< Cantidad de frames en el doble buffer.
    static constexpr uint32_t SW_ZBUF_W = 64u;   ///< Ancho del Z-buffer por software en Wii U.
    static constexpr uint32_t SW_ZBUF_H = 36u;   ///< Alto del Z-buffer por software en Wii U.

    /** @brief Constructor por defecto. */
    OcclusionQueryPool() noexcept = default;
    /** @brief Destructor que libera las consultas de oclusión. */
    ~OcclusionQueryPool() { Shutdown(); }

    OcclusionQueryPool(const OcclusionQueryPool&) = delete;
    OcclusionQueryPool& operator=(const OcclusionQueryPool&) = delete;
    OcclusionQueryPool(OcclusionQueryPool&&) = delete;
    OcclusionQueryPool& operator=(OcclusionQueryPool&&) = delete;

    /**
     * @brief Inicializa el pool de consultas de oclusión en GPU o software.
     * @return true si la inicialización tuvo éxito; false en caso contrario.
     */
    bool Initialize() noexcept;

    /**
     * @brief Libera las consultas de hardware y restablece el estado interno.
     */
    void Shutdown() noexcept;

    /**
     * @brief Inicia un nuevo frame de oclusión y recopila resultados del frame anterior.
     */
    void BeginFrame() noexcept;

    /**
     * @brief Inicia una consulta de oclusión en el slot indicado.
     * @param slot Índice del slot en el rango [0, MAX_QUERIES).
     */
    void BeginQuery(uint32_t slot) noexcept;

    /**
     * @brief Finaliza la consulta de oclusión activa en el slot indicado.
     * @param slot Índice del slot en el rango [0, MAX_QUERIES).
     */
    void EndQuery(uint32_t slot) noexcept;

    /**
     * @brief Envía una caja oclusora al Z-buffer conservador por software.
     * @param worldBounds Caja envolvente AABB en espacio mundo.
     * @param viewProj Matriz combinada View-Projection.
     */
    void SubmitOccluderBox(const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept;

    /**
     * @brief Evalúa si una caja AABB es potencialmente visible contra el Z-buffer por software.
     * @param slot Índice del slot de consulta.
     * @param worldBounds Caja envolvente AABB en espacio mundo.
     * @param viewProj Matriz combinada View-Projection.
     */
    void TestQueryBox(uint32_t slot, const SpatialAABB& worldBounds, const Matrix4x4& viewProj) noexcept;

    /**
     * @brief Marca un slot como visible de forma conservadora para el frame actual.
     * @param slot Índice del slot de consulta.
     */
    void MarkConservativeVisible(uint32_t slot) noexcept;

    /**
     * @brief Consulta si el slot resultó visible en el último frame completado.
     * @param slot Índice del slot de consulta.
     * @return true si fue visible o no hay resultado previo; false si quedó ocluido.
     */
    [[nodiscard]] bool IsVisibleLastFrame(uint32_t slot) const noexcept;

    /**
     * @brief Obtiene el número de consultas descartadas por oclusión en el último frame.
     * @return Cantidad de objetos ocluidos.
     */
    [[nodiscard]] uint32_t GetCulledCount() const noexcept;

    /**
     * @brief Obtiene el número de consultas activas evaluadas en el último frame.
     * @return Cantidad de consultas activas.
     */
    [[nodiscard]] uint32_t GetActiveQueryCount() const noexcept { return m_activeQueriesLastFrame; }

    /**
     * @brief Indica si el pool de oclusión está inicializado.
     * @return true si está inicializado; false en caso contrario.
     */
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
