#pragma once

/**
 * @file MeshLODGroup.hpp
 * @ingroup engine_graphics
 * @brief Selector O(1) de niveles de detalle (LOD0-LOD2) por distancia al cuadrado.
 */

#include <cstdint>

namespace Neleo {

class StaticMesh;

/**
 * @brief Selector reutilizable de 3 niveles de detalle (LOD0 Alta, LOD1 Media, LOD2 Baja)
 *        por distancia al cuadrado (O(1), Zero-Alloc, RTR4 Cap. 19).
 */
class MeshLODGroup {
public:
    static constexpr uint32_t MAX_LEVELS = 3u; ///< Número máximo de niveles de detalle (LOD0..LOD2).

    /** @brief Constructor por defecto. */
    MeshLODGroup() noexcept = default;

    /**
     * @brief Asigna las mallas correspondientes a cada nivel de detalle.
     * @param lod0High Malla de detalle alto (LOD0).
     * @param lod1Mid Malla de detalle medio (LOD1, usa LOD0 si es nullptr).
     * @param lod2Low Malla de detalle bajo (LOD2, usa LOD1 si es nullptr).
     */
    void SetMeshes(const StaticMesh* lod0High,
                   const StaticMesh* lod1Mid,
                   const StaticMesh* lod2Low) noexcept {
        m_meshes[0] = lod0High;
        m_meshes[1] = lod1Mid ? lod1Mid : lod0High;
        m_meshes[2] = lod2Low ? lod2Low : m_meshes[1];
    }

    /**
     * @brief Configura los umbrales de distancia para cambiar entre LOD0, LOD1 y LOD2.
     * @param lod1Dist Distancia en metros a partir de la cual se usa LOD1.
     * @param lod2Dist Distancia en metros a partir de la cual se usa LOD2.
     */
    void SetDistances(float lod1Dist, float lod2Dist) noexcept {
        const float d1 = (lod1Dist > 0.1f) ? lod1Dist : 10.0f;
        const float d2 = (lod2Dist > d1) ? lod2Dist : (d1 + 10.0f);
        m_lod1DistSq = d1 * d1;
        m_lod2DistSq = d2 * d2;
    }

    /**
     * @brief Selecciona el nivel de detalle adecuado para una distancia al cuadrado.
     * @param distanceSq Distancia al cuadrado desde la cámara al objeto.
     * @return Índice de nivel LOD (0, 1 o 2).
     */
    [[nodiscard]] uint32_t SelectLevel(float distanceSq) const noexcept {
        if (distanceSq < m_lod1DistSq) return 0u;
        if (distanceSq < m_lod2DistSq) return 1u;
        return 2u;
    }

    /**
     * @brief Obtiene el puntero a la malla de un nivel LOD.
     * @param level Índice de nivel (0, 1 o 2).
     * @return Puntero constante a StaticMesh.
     */
    [[nodiscard]] const StaticMesh* GetMesh(uint32_t level) const noexcept {
        return m_meshes[(level < MAX_LEVELS) ? level : 2u];
    }

    /** @brief Devuelve el umbral de distancia al cuadrado para LOD1. @return Distancia² en m². */
    [[nodiscard]] float GetLOD1DistanceSq() const noexcept { return m_lod1DistSq; }
    /** @brief Devuelve el umbral de distancia al cuadrado para LOD2. @return Distancia² en m². */
    [[nodiscard]] float GetLOD2DistanceSq() const noexcept { return m_lod2DistSq; }

private:
    const StaticMesh* m_meshes[MAX_LEVELS]{nullptr, nullptr, nullptr};
    float m_lod1DistSq{324.0f};  // 18m^2
    float m_lod2DistSq{1296.0f}; // 36m^2
};

} // namespace Neleo
