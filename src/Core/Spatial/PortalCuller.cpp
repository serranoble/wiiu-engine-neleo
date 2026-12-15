#include "Core/Spatial/PortalCuller.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

void PortalCuller::Clear() noexcept {
    m_cellCount = 0u;
    m_portalCount = 0u;
}

uint32_t PortalCuller::AddCell(const SpatialAABB& bounds) noexcept {
    if (m_cellCount >= MAX_CELLS) {
        return UINT32_MAX;
    }
    const uint32_t idx = m_cellCount++;
    m_cells[idx].bounds = bounds;
    m_cells[idx].cellFlags = 0u;
    m_cells[idx].reserved = 0u;
    return idx;
}

uint32_t PortalCuller::AddPortal(uint32_t fromCell,
                                 uint32_t toCell,
                                 const Point3D corners[4],
                                 bool open) noexcept {
    if (m_portalCount >= MAX_PORTALS || fromCell >= m_cellCount || toCell >= m_cellCount || !corners) {
        return UINT32_MAX;
    }
    const uint32_t idx = m_portalCount++;
    PortalQuad& p = m_portals[idx];
    for (uint32_t i = 0u; i < 4u; ++i) {
        p.corners[i] = corners[i];
    }
    const Point3D e1 = corners[1] - corners[0];
    const Point3D e2 = corners[2] - corners[0];
    p.normal = Point3D::Cross(e1, e2).Normalized();
    p.fromCell = fromCell;
    p.toCell = toCell;
    p.open = open;
    return idx;
}

void PortalCuller::SetPortalOpen(uint32_t portalIdx, bool open) noexcept {
    if (portalIdx < m_portalCount) {
        m_portals[portalIdx].open = open;
    }
}

bool PortalCuller::IsPortalOpen(uint32_t portalIdx) const noexcept {
    return (portalIdx < m_portalCount) ? m_portals[portalIdx].open : false;
}

int32_t PortalCuller::FindCameraCell(const Point3D& camPos) const noexcept {
    for (uint32_t i = 0u; i < m_cellCount; ++i) {
        const SpatialAABB& b = m_cells[i].bounds;
        if (camPos.x >= b.min.x && camPos.x <= b.max.x &&
            camPos.y >= b.min.y && camPos.y <= b.max.y &&
            camPos.z >= b.min.z && camPos.z <= b.max.z) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool PortalCuller::ProjectPortalToRect(const PortalQuad& portal,
                                       const Matrix4x4& viewProj,
                                       const PortalScreenRect& parentRect,
                                       PortalScreenRect& outRect) noexcept {
    float minX = 1e30f;
    float minY = 1e30f;
    float maxX = -1e30f;
    float maxY = -1e30f;
    uint32_t behindCount = 0u;

    for (uint32_t i = 0u; i < 4u; ++i) {
        const Point3D& c = portal.corners[i];
        const float cx = viewProj.m[0] * c.x + viewProj.m[4] * c.y + viewProj.m[8] * c.z + viewProj.m[12];
        const float cy = viewProj.m[1] * c.x + viewProj.m[5] * c.y + viewProj.m[9] * c.z + viewProj.m[13];
        const float cw = viewProj.m[3] * c.x + viewProj.m[7] * c.y + viewProj.m[11] * c.z + viewProj.m[15];

        if (cw <= 0.05f) {
            ++behindCount;
            // Proyeccion conservadora cuando parte del portal cruza el near plane
            const float invW = 1.0f / 0.05f;
            const float ndcX = std::clamp(cx * invW, -1.0f, 1.0f);
            const float ndcY = std::clamp(cy * invW, -1.0f, 1.0f);
            minX = std::min(minX, ndcX);
            minY = std::min(minY, ndcY);
            maxX = std::max(maxX, ndcX);
            maxY = std::max(maxY, ndcY);
        } else {
            const float invW = 1.0f / cw;
            const float ndcX = cx * invW;
            const float ndcY = cy * invW;
            minX = std::min(minX, ndcX);
            minY = std::min(minY, ndcY);
            maxX = std::max(maxX, ndcX);
            maxY = std::max(maxY, ndcY);
        }
    }

    if (behindCount == 4u) {
        return false;
    }

    outRect.minX = std::max(parentRect.minX, minX);
    outRect.minY = std::max(parentRect.minY, minY);
    outRect.maxX = std::min(parentRect.maxX, maxX);
    outRect.maxY = std::min(parentRect.maxY, maxY);
    return outRect.IsValid();
}

uint32_t PortalCuller::ComputeVisibleCells(const Point3D& camPos,
                                           const Matrix4x4& viewProj,
                                           uint32_t& outVisibleMask,
                                           uint32_t* outCellList,
                                           uint32_t maxCells) const noexcept {
    outVisibleMask = 0u;
    if (m_cellCount == 0u) {
        return 0u;
    }

    const int32_t startCell = FindCameraCell(camPos);
    if (startCell < 0) {
        // Camara fuera de celdas interiores: visibilidad conservadora de todas las celdas
        uint32_t count = 0u;
        for (uint32_t i = 0u; i < m_cellCount; ++i) {
            outVisibleMask |= (1u << i);
            if (outCellList && count < maxCells) {
                outCellList[count] = i;
            }
            ++count;
        }
        return count;
    }

    std::array<TraversalNode, 32u> stack{};
    uint32_t sp = 0u;
    stack[sp++] = TraversalNode{static_cast<uint32_t>(startCell), 0u, PortalScreenRect{-1.0f, -1.0f, 1.0f, 1.0f}};

    uint32_t visibleCount = 0u;
    auto markVisible = [&](uint32_t cellIdx) noexcept {
        const uint32_t bit = (1u << cellIdx);
        if ((outVisibleMask & bit) == 0u) {
            outVisibleMask |= bit;
            if (outCellList && visibleCount < maxCells) {
                outCellList[visibleCount] = cellIdx;
            }
            ++visibleCount;
        }
    };

    markVisible(static_cast<uint32_t>(startCell));

    while (sp > 0u) {
        const TraversalNode node = stack[--sp];
        if (node.depth >= MAX_RECURSION_DEPTH) {
            continue;
        }

        for (uint32_t i = 0u; i < m_portalCount; ++i) {
            const PortalQuad& p = m_portals[i];
            if (!p.open) {
                continue;
            }
            uint32_t nextCell = UINT32_MAX;
            if (p.fromCell == node.cellIdx) {
                nextCell = p.toCell;
            } else if (p.toCell == node.cellIdx) {
                nextCell = p.fromCell;
            } else {
                continue;
            }

            if ((outVisibleMask & (1u << nextCell)) != 0u) {
                continue;
            }

            PortalScreenRect childRect{};
            if (ProjectPortalToRect(p, viewProj, node.clipRect, childRect)) {
                markVisible(nextCell);
                if (sp < stack.size()) {
                    stack[sp++] = TraversalNode{nextCell, node.depth + 1u, childRect};
                }
            }
        }
    }

    return visibleCount;
}

} // namespace Neleo
