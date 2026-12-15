#pragma once

/**
 * @file PortalCuller.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de PortalCuller.
 */

#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

struct alignas(32) PortalCell {
    SpatialAABB bounds{};
    uint32_t cellFlags{0u};
    uint32_t reserved{0u};
};
static_assert(sizeof(PortalCell) == 32u, "PortalCell debe medir 32B (L1D Espresso)");

struct alignas(32) PortalQuad {
    Point3D corners[4]{};
    Point3D normal{0.0f, 0.0f, 1.0f};
    uint32_t fromCell{0u};
    uint32_t toCell{0u};
    bool open{true};
    uint8_t pad[3]{};
};

struct PortalScreenRect {
    float minX{-1.0f};
    float minY{-1.0f};
    float maxX{1.0f};
    float maxY{1.0f};

    [[nodiscard]] bool IsValid() const noexcept {
        return (minX < maxX) && (minY < maxY);
    }
};

/**
 * @brief [RTR4 Ola 5 - Cap. 19.5] Portal Culling iterativo Zero-Alloc entre celdas interiores.
 *        Proyecta portales a rectangulos NDC [-1, 1]^2 y recorta el frustum hijo de forma acotada.
 */
class PortalCuller {
public:
    static constexpr uint32_t MAX_CELLS = 16u;
    static constexpr uint32_t MAX_PORTALS = 32u;
    static constexpr uint32_t MAX_RECURSION_DEPTH = 4u;

    PortalCuller() noexcept = default;

    void Clear() noexcept;
    [[nodiscard]] uint32_t AddCell(const SpatialAABB& bounds) noexcept;
    [[nodiscard]] uint32_t AddPortal(uint32_t fromCell,
                                     uint32_t toCell,
                                     const Point3D corners[4],
                                     bool open = true) noexcept;
    void SetPortalOpen(uint32_t portalIdx, bool open) noexcept;

    [[nodiscard]] int32_t FindCameraCell(const Point3D& camPos) const noexcept;

    [[nodiscard]] uint32_t ComputeVisibleCells(const Point3D& camPos,
                                               const Matrix4x4& viewProj,
                                               uint32_t& outVisibleMask,
                                               uint32_t* outCellList = nullptr,
                                               uint32_t maxCells = 0u) const noexcept;

    [[nodiscard]] uint32_t GetCellCount() const noexcept { return m_cellCount; }
    [[nodiscard]] uint32_t GetPortalCount() const noexcept { return m_portalCount; }
    [[nodiscard]] bool IsPortalOpen(uint32_t portalIdx) const noexcept;

private:
    struct TraversalNode {
        uint32_t cellIdx{0u};
        uint32_t depth{0u};
        PortalScreenRect clipRect{};
    };

    [[nodiscard]] static bool ProjectPortalToRect(const PortalQuad& portal,
                                                  const Matrix4x4& viewProj,
                                                  const PortalScreenRect& parentRect,
                                                  PortalScreenRect& outRect) noexcept;

    std::array<PortalCell, MAX_CELLS> m_cells{};
    std::array<PortalQuad, MAX_PORTALS> m_portals{};
    uint32_t m_cellCount{0u};
    uint32_t m_portalCount{0u};
};

} // namespace Neleo
