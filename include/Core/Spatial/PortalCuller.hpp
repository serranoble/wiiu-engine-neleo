#pragma once

/**
 * @file PortalCuller.hpp
 * @ingroup engine_core
 * @brief Sistema de portal culling iterativo sin asignaciones dinámicas entre celdas.
 */

#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/// @brief Celda espacial interior para Portal Culling alineada a 32 bytes.
struct alignas(32) PortalCell {
    SpatialAABB bounds{};   ///< Caja envolvente AABB de la celda.
    uint32_t cellFlags{0u}; ///< Banderas de configuración de la celda.
    uint32_t reserved{0u};  ///< Relleno reservado para alinear a 32 bytes.
};
static_assert(sizeof(PortalCell) == 32u, "PortalCell debe medir 32B (L1D Espresso)");

/// @brief Portal cuadrilátero que conecta dos celdas interiores.
struct alignas(32) PortalQuad {
    Point3D corners[4]{};              ///< Cuatro vértices del portal en espacio mundo.
    Point3D normal{0.0f, 0.0f, 1.0f};  ///< Vector normal del plano del portal.
    uint32_t fromCell{0u};             ///< Índice de la celda origen.
    uint32_t toCell{0u};               ///< Índice de la celda destino.
    bool open{true};                   ///< Indica si el portal está abierto para visibilidad.
    uint8_t pad[3]{};                  ///< Relleno de alineación.
};

/// @brief Rectángulo de recorte en coordenadas NDC [-1, 1]^2.
struct PortalScreenRect {
    float minX{-1.0f}; ///< Límite izquierdo en NDC.
    float minY{-1.0f}; ///< Límite inferior en NDC.
    float maxX{1.0f};  ///< Límite derecho en NDC.
    float maxY{1.0f};  ///< Límite superior en NDC.

    /// @brief Indica si el rectángulo tiene área positiva.
    /// @return true si minX < maxX y minY < maxY.
    [[nodiscard]] bool IsValid() const noexcept {
        return (minX < maxX) && (minY < maxY);
    }
};

/**
 * @brief Portal Culling iterativo sin asignaciones dinámicas entre celdas interiores.
 *
 * Proyecta portales a rectángulos NDC [-1, 1]^2 y recorta el frustum hijo de forma acotada.
 */
class PortalCuller {
public:
    static constexpr uint32_t MAX_CELLS = 16u;          ///< Número máximo de celdas soportadas.
    static constexpr uint32_t MAX_PORTALS = 32u;        ///< Número máximo de portales soportados.
    static constexpr uint32_t MAX_RECURSION_DEPTH = 4u; ///< Profundidad máxima de recorrido de portales.

    /// @brief Construye un PortalCuller vacío.
    PortalCuller() noexcept = default;

    /// @brief Elimina todas las celdas y portales registrados.
    void Clear() noexcept;

    /**
     * @brief Añade una celda espacial al grafo de visibilidad.
     * @param bounds Caja envolvente AABB de la celda.
     * @return Índice de la celda añadida, o UINT32_MAX si está lleno.
     */
    [[nodiscard]] uint32_t AddCell(const SpatialAABB& bounds) noexcept;

    /**
     * @brief Añade un portal cuadrilátero entre dos celdas.
     * @param fromCell Índice de la celda origen.
     * @param toCell Índice de la celda destino.
     * @param corners Arreglo de 4 vértices en espacio mundo.
     * @param open Estado inicial del portal (abierto o cerrado).
     * @return Índice del portal añadido, o UINT32_MAX si está lleno.
     */
    [[nodiscard]] uint32_t AddPortal(uint32_t fromCell,
                                     uint32_t toCell,
                                     const Point3D corners[4],
                                     bool open = true) noexcept;

    /**
     * @brief Abre o cierra un portal existente.
     * @param portalIdx Índice del portal.
     * @param open true para abrir, false para cerrar.
     */
    void SetPortalOpen(uint32_t portalIdx, bool open) noexcept;

    /**
     * @brief Encuentra la celda que contiene la posición de cámara.
     * @param camPos Posición 3D de la cámara en espacio mundo.
     * @return Índice de la celda encontrada, o -1 si no está dentro de ninguna.
     */
    [[nodiscard]] int32_t FindCameraCell(const Point3D& camPos) const noexcept;

    /**
     * @brief Calcula el conjunto de celdas visibles desde la cámara a través de portales abiertos.
     * @param camPos Posición 3D de la cámara.
     * @param viewProj Matriz View-Projection combinada.
     * @param outVisibleMask Máscara de bits con las celdas visibles.
     * @param outCellList Arreglo opcional para recibir los índices de celdas visibles.
     * @param maxCells Capacidad máxima de outCellList.
     * @return Número total de celdas visibles encontradas.
     */
    [[nodiscard]] uint32_t ComputeVisibleCells(const Point3D& camPos,
                                               const Matrix4x4& viewProj,
                                               uint32_t& outVisibleMask,
                                               uint32_t* outCellList = nullptr,
                                               uint32_t maxCells = 0u) const noexcept;

    /// @brief Devuelve el número de celdas registradas.
    /// @return Cantidad de celdas activas.
    [[nodiscard]] uint32_t GetCellCount() const noexcept { return m_cellCount; }
    /// @brief Devuelve el número de portales registrados.
    /// @return Cantidad de portales activos.
    [[nodiscard]] uint32_t GetPortalCount() const noexcept { return m_portalCount; }
    /**
     * @brief Indica si un portal específico está abierto.
     * @param portalIdx Índice del portal.
     * @return true si el portal es válido y está abierto.
     */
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
