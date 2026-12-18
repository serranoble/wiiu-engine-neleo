#pragma once

/**
 * @file SpatialHashGrid2D.hpp
 * @ingroup engine_physics
 * @brief Grilla espacial 2D de capacidad fija para broadphase Zero-Alloc.
 */

#include "Core/Physics/Physics2DTypes.hpp"
#include <array>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Tabla hash espacial 2D Zero-Alloc para consultas rápidas de vecinos.
 */
class SpatialHashGrid2D {
public:
    static constexpr uint32_t CELL_BUCKETS           = 256u; ///< Número de cubetas de la tabla hash espacial (potencia de dos).
    static constexpr uint32_t MAX_ENTRIES_PER_BUCKET = 16u;  ///< Máximo de identificadores almacenados por cubeta.

    /**
     * @brief Configura el tamaño de celda en unidades de mundo.
     * @param cellSize Tamaño de celda (> 1.0f).
     */
    void SetCellSize(float cellSize) noexcept {
        m_cellSize = (cellSize > 1.0f) ? cellSize : 64.0f;
    }

    /**
     * @brief Limpia todas las celdas de la grilla en O(CELL_BUCKETS).
     */
    void Clear() noexcept {
        m_counts.fill(0u);
    }

    /**
     * @brief Inserta un identificador en todas las celdas cubiertas por su AABB.
     * @param id Identificador único de entidad/collider.
     * @param bounds Caja delimitadora en mundo.
     */
    void Insert(uint32_t id, const AABB2D& bounds) noexcept {
        const int32_t minCx = static_cast<int32_t>(std::floor(bounds.minX / m_cellSize));
        const int32_t minCy = static_cast<int32_t>(std::floor(bounds.minY / m_cellSize));
        const int32_t maxCx = static_cast<int32_t>(std::floor(bounds.maxX / m_cellSize));
        const int32_t maxCy = static_cast<int32_t>(std::floor(bounds.maxY / m_cellSize));

        for (int32_t cy = minCy; cy <= maxCy; ++cy) {
            for (int32_t cx = minCx; cx <= maxCx; ++cx) {
                const uint32_t b = HashCell(cx, cy);
                uint32_t& cnt = m_counts[b];
                if (cnt < MAX_ENTRIES_PER_BUCKET) {
                    m_buckets[b][cnt++] = id;
                }
            }
        }
    }

    /**
     * @brief Consulta los identificadores candidatos que solapan el AABB dado, sin duplicados.
     * @param bounds Caja de consulta.
     * @param outIds Búfer de salida pre-alocado.
     * @param maxOut Capacidad máxima de outIds.
     * @return Cantidad de identificadores únicos escritos en outIds.
     */
    uint32_t Query(const AABB2D& bounds, uint32_t* outIds, uint32_t maxOut) const noexcept {
        if (!outIds || maxOut == 0u) {
            return 0u;
        }
        const int32_t minCx = static_cast<int32_t>(std::floor(bounds.minX / m_cellSize));
        const int32_t minCy = static_cast<int32_t>(std::floor(bounds.minY / m_cellSize));
        const int32_t maxCx = static_cast<int32_t>(std::floor(bounds.maxX / m_cellSize));
        const int32_t maxCy = static_cast<int32_t>(std::floor(bounds.maxY / m_cellSize));

        uint32_t outCount = 0u;
        for (int32_t cy = minCy; cy <= maxCy; ++cy) {
            for (int32_t cx = minCx; cx <= maxCx; ++cx) {
                const uint32_t b = HashCell(cx, cy);
                const uint32_t cnt = m_counts[b];
                for (uint32_t i = 0u; i < cnt; ++i) {
                    const uint32_t id = m_buckets[b][i];
                    bool dup = false;
                    for (uint32_t k = 0u; k < outCount; ++k) {
                        if (outIds[k] == id) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        outIds[outCount++] = id;
                        if (outCount >= maxOut) {
                            return outCount;
                        }
                    }
                }
            }
        }
        return outCount;
    }

private:
    [[nodiscard]] static constexpr uint32_t HashCell(int32_t cx, int32_t cy) noexcept {
        const uint32_t hx = static_cast<uint32_t>(cx) * 73856093u;
        const uint32_t hy = static_cast<uint32_t>(cy) * 19349663u;
        return (hx ^ hy) & (CELL_BUCKETS - 1u);
    }

    float m_cellSize{64.0f};
    std::array<std::array<uint32_t, MAX_ENTRIES_PER_BUCKET>, CELL_BUCKETS> m_buckets{};
    std::array<uint32_t, CELL_BUCKETS> m_counts{};
};

} // namespace Neleo
