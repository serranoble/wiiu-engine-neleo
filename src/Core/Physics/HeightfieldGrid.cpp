#include "Core/Physics/HeightfieldGrid.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo::Physics {

bool HeightfieldGrid::Initialize(uint32_t cols, uint32_t rows, float cellSize, float originX, float originZ) {
    if (cols < 2u || rows < 2u || cellSize <= 1e-5f) {
        return false;
    }
    const size_t total = static_cast<size_t>(cols) * static_cast<size_t>(rows);
    m_cols = cols;
    m_rows = rows;
    m_cellSize = cellSize;
    m_invCellSize = 1.0f / cellSize;
    m_originX = originX;
    m_originZ = originZ;
    m_heights.assign(total, 0.0f);
    m_surfaceIds.assign(total, 0u);
    return true;
}

void HeightfieldGrid::Reset() noexcept {
    m_cols = 0u;
    m_rows = 0u;
    m_cellSize = 1.0f;
    m_invCellSize = 1.0f;
    m_originX = 0.0f;
    m_originZ = 0.0f;
    m_heights.clear();
    m_surfaceIds.clear();
}

void HeightfieldGrid::SetSample(uint32_t col, uint32_t row, float height, uint8_t surfaceId) noexcept {
    if (col >= m_cols || row >= m_rows) {
        return;
    }
    const size_t idx = static_cast<size_t>(row) * static_cast<size_t>(m_cols) + static_cast<size_t>(col);
    m_heights[idx] = height;
    m_surfaceIds[idx] = surfaceId;
}

float HeightfieldGrid::GetVertexHeight(uint32_t col, uint32_t row) const noexcept {
    if (!IsReady()) {
        return 0.0f;
    }
    const uint32_t c = std::min(col, m_cols - 1u);
    const uint32_t r = std::min(row, m_rows - 1u);
    return m_heights[static_cast<size_t>(r) * static_cast<size_t>(m_cols) + static_cast<size_t>(c)];
}

float HeightfieldGrid::SampleHeight(float worldX, float worldZ) const noexcept {
    if (!IsReady()) {
        return 0.0f;
    }
    const float gx = std::clamp((worldX - m_originX) * m_invCellSize, 0.0f, static_cast<float>(m_cols - 1u));
    const float gz = std::clamp((worldZ - m_originZ) * m_invCellSize, 0.0f, static_cast<float>(m_rows - 1u));

    uint32_t c0 = static_cast<uint32_t>(std::floor(gx));
    uint32_t r0 = static_cast<uint32_t>(std::floor(gz));
    if (c0 >= m_cols - 1u) c0 = m_cols - 2u;
    if (r0 >= m_rows - 1u) r0 = m_rows - 2u;

    const float u = std::clamp(gx - static_cast<float>(c0), 0.0f, 1.0f);
    const float v = std::clamp(gz - static_cast<float>(r0), 0.0f, 1.0f);

    const float h00 = GetVertexHeight(c0, r0);
    const float h10 = GetVertexHeight(c0 + 1u, r0);
    const float h01 = GetVertexHeight(c0, r0 + 1u);
    const float h11 = GetVertexHeight(c0 + 1u, r0 + 1u);

    // Interpolación baricéntrica exacta sobre la diagonal u + v = 1
    if (u + v <= 1.0f) {
        return h00 + u * (h10 - h00) + v * (h01 - h00);
    }
    return h11 + (1.0f - u) * (h01 - h11) + (1.0f - v) * (h10 - h11);
}

Point3D HeightfieldGrid::SampleNormal(float worldX, float worldZ) const noexcept {
    if (!IsReady()) {
        return Point3D{0.0f, 1.0f, 0.0f};
    }
    const float gx = std::clamp((worldX - m_originX) * m_invCellSize, 0.0f, static_cast<float>(m_cols - 1u));
    const float gz = std::clamp((worldZ - m_originZ) * m_invCellSize, 0.0f, static_cast<float>(m_rows - 1u));

    uint32_t c0 = static_cast<uint32_t>(std::floor(gx));
    uint32_t r0 = static_cast<uint32_t>(std::floor(gz));
    if (c0 >= m_cols - 1u) c0 = m_cols - 2u;
    if (r0 >= m_rows - 1u) r0 = m_rows - 2u;

    const float u = std::clamp(gx - static_cast<float>(c0), 0.0f, 1.0f);
    const float v = std::clamp(gz - static_cast<float>(r0), 0.0f, 1.0f);

    const float h00 = GetVertexHeight(c0, r0);
    const float h10 = GetVertexHeight(c0 + 1u, r0);
    const float h01 = GetVertexHeight(c0, r0 + 1u);
    const float h11 = GetVertexHeight(c0 + 1u, r0 + 1u);

    float dhdx = 0.0f;
    float dhdz = 0.0f;
    if (u + v <= 1.0f) {
        dhdx = (h10 - h00) * m_invCellSize;
        dhdz = (h01 - h00) * m_invCellSize;
    } else {
        dhdx = (h11 - h01) * m_invCellSize;
        dhdz = (h11 - h10) * m_invCellSize;
    }
    return Point3D{-dhdx, 1.0f, -dhdz}.Normalized();
}

uint8_t HeightfieldGrid::SampleSurfaceId(float worldX, float worldZ) const noexcept {
    if (!IsReady()) {
        return 0u;
    }
    const float gx = std::clamp((worldX - m_originX) * m_invCellSize, 0.0f, static_cast<float>(m_cols - 1u));
    const float gz = std::clamp((worldZ - m_originZ) * m_invCellSize, 0.0f, static_cast<float>(m_rows - 1u));
    const uint32_t c = std::min(static_cast<uint32_t>(std::lround(gx)), m_cols - 1u);
    const uint32_t r = std::min(static_cast<uint32_t>(std::lround(gz)), m_rows - 1u);
    return m_surfaceIds[static_cast<size_t>(r) * static_cast<size_t>(m_cols) + static_cast<size_t>(c)];
}

} // namespace Neleo::Physics
