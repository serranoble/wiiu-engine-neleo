#pragma once

/**
 * @file HeightfieldGrid.hpp
 * @ingroup engine_physics
 * @brief Primitiva compartida de terreno (Render + Física) con consultas baricéntricas O(1).
 */

#include "Graphics/Math3D.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Neleo::Physics {

/**
 * @brief Contenedor de mapa de alturas regular con muestreo baricéntrico O(1) sin asignaciones en caliente.
 *
 * Permite compartir una única fuente de verdad entre la malla renderizada y las consultas físicas
 * (ruedas de vehículos, apoyo de props, anti-clipping de cámara y personajes).
 */
class HeightfieldGrid {
public:
    /** @brief Constructor por defecto (grilla vacía). */
    HeightfieldGrid() noexcept = default;

    /**
     * @brief Inicializa las dimensiones y escala espacial de la grilla.
     * @param cols Número de vértices en el eje X (mínimo 2).
     * @param rows Número de vértices en el eje Z (mínimo 2).
     * @param cellSize Tamaño de cada celda en metros (> 0).
     * @param originX Coordenada mundial X del vértice (0, 0).
     * @param originZ Coordenada mundial Z del vértice (0, 0).
     * @return true si la grilla fue creada correctamente.
     */
    bool Initialize(uint32_t cols, uint32_t rows, float cellSize, float originX = 0.0f, float originZ = 0.0f);

    /** @brief Libera el almacenamiento interno y reinicia dimensiones. */
    void Reset() noexcept;

    /** @brief Indica si la grilla está inicializada. @return true si tiene dimensiones válidas. */
    [[nodiscard]] bool IsReady() const noexcept { return m_cols >= 2u && m_rows >= 2u && !m_heights.empty(); }

    /** @brief Obtiene el número de columnas (eje X). @return Cantidad de vértices en X. */
    [[nodiscard]] uint32_t GetCols() const noexcept { return m_cols; }

    /** @brief Obtiene el número de filas (eje Z). @return Cantidad de vértices en Z. */
    [[nodiscard]] uint32_t GetRows() const noexcept { return m_rows; }

    /** @brief Obtiene el tamaño de celda en metros. @return Tamaño de celda. */
    [[nodiscard]] float GetCellSize() const noexcept { return m_cellSize; }

    /** @brief Obtiene la coordenada mundial X de origen. @return Origen X. */
    [[nodiscard]] float GetOriginX() const noexcept { return m_originX; }

    /** @brief Obtiene la coordenada mundial Z de origen. @return Origen Z. */
    [[nodiscard]] float GetOriginZ() const noexcept { return m_originZ; }

    /**
     * @brief Establece la altura y el identificador de superficie de un vértice.
     * @param col Índice de columna [0, cols - 1].
     * @param row Índice de fila [0, rows - 1].
     * @param height Altura Y en metros.
     * @param surfaceId ID de material/superficie (0=asfalto, 1=tierra, 2=nieve, etc.).
     */
    void SetSample(uint32_t col, uint32_t row, float height, uint8_t surfaceId = 0u) noexcept;

    /**
     * @brief Obtiene la altura almacenada en un vértice discreto.
     * @param col Índice de columna (acotado automáticamente).
     * @param row Índice de fila (acotado automáticamente).
     * @return Altura Y en metros.
     */
    [[nodiscard]] float GetVertexHeight(uint32_t col, uint32_t row) const noexcept;

    /**
     * @brief Consulta baricéntrica O(1) de la altura Y exacta del triángulo en (worldX, worldZ).
     * @param worldX Coordenada mundial X.
     * @param worldZ Coordenada mundial Z.
     * @return Altura Y interpolada baricéntricamente.
     */
    [[nodiscard]] float SampleHeight(float worldX, float worldZ) const noexcept;

    /**
     * @brief Consulta baricéntrica O(1) de la normal unitaria del triángulo en (worldX, worldZ).
     * @param worldX Coordenada mundial X.
     * @param worldZ Coordenada mundial Z.
     * @return Normal unitaria apuntando hacia +Y.
     */
    [[nodiscard]] Point3D SampleNormal(float worldX, float worldZ) const noexcept;

    /**
     * @brief Consulta O(1) del identificador de superficie en (worldX, worldZ).
     * @param worldX Coordenada mundial X.
     * @param worldZ Coordenada mundial Z.
     * @return ID de superficie del vértice más cercano.
     */
    [[nodiscard]] uint8_t SampleSurfaceId(float worldX, float worldZ) const noexcept;

    /** @brief Obtiene el arreglo contiguo de alturas (solo lectura). @return Puntero al buffer de alturas. */
    [[nodiscard]] const float* GetHeightData() const noexcept { return m_heights.data(); }

    /** @brief Obtiene el número total de vértices. @return Cantidad de elementos. */
    [[nodiscard]] size_t GetSampleCount() const noexcept { return m_heights.size(); }

private:
    uint32_t m_cols{0u};
    uint32_t m_rows{0u};
    float m_cellSize{1.0f};
    float m_invCellSize{1.0f};
    float m_originX{0.0f};
    float m_originZ{0.0f};
    std::vector<float> m_heights{};
    std::vector<uint8_t> m_surfaceIds{};
};

} // namespace Neleo::Physics
