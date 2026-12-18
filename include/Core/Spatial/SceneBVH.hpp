#pragma once

/**
 * @file SceneBVH.hpp
 * @ingroup engine_core
 * @brief Estructura BVH de escena para frustum culling y raycasting sin heap.
 */

#include "Core/Spatial/Frustum.hpp"
#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Entrada de objeto indexado para SceneBVH dinámico sin asignaciones dinámicas.
 */
struct alignas(32) SceneBVHObject {
    SpatialAABB bounds{};  ///< Caja envolvente AABB del objeto (24 bytes).
    uint32_t objectId{0u}; ///< Identificador único del objeto en la escena.
    uint32_t flags{0u};    ///< Banderas de filtrado o categoría del objeto.
};
static_assert(sizeof(SceneBVHObject) == 32u, "SceneBVHObject debe alinearse a 32B (L1D Espresso)");

/**
 * @brief Nodo plano de SceneBVH alineado a línea de caché L1D (32 B).
 */
struct alignas(32) SceneBVHNode {
    SpatialAABB bounds{};   ///< Caja envolvente AABB del nodo (24 bytes).
    uint32_t leftFirst{0u}; ///< Índice inicial en m_indices si count > 0, o hijo izquierdo si count == 0.
    uint32_t count{0u};     ///< Número de objetos en hoja (> 0) o 0 si es nodo interno.
};
static_assert(sizeof(SceneBVHNode) == 32u, "SceneBVHNode debe medir exactamente 32B (L1D Espresso)");

/**
 * @brief BVH de escena dinámico sin asignaciones dinámicas con construcción iterativa in-place.
 *
 * Soporta hasta 256 objetos (511 nodos), QueryFrustum y QueryRay sin heap ni recursión.
 */
class SceneBVH {
public:
    static constexpr uint32_t MAX_OBJECTS = 256u;   ///< Número máximo de objetos soportados.
    static constexpr uint32_t MAX_NODES = 511u;     ///< Número máximo de nodos del árbol.
    static constexpr uint32_t LEAF_THRESHOLD = 2u;  ///< Umbral máximo de objetos por nodo hoja.

    /// @brief Construye un SceneBVH vacío.
    SceneBVH() noexcept = default;

    /// @brief Elimina todos los objetos y nodos del BVH.
    void Clear() noexcept;

    /**
     * @brief Añade un objeto indexado al BVH antes de construirlo.
     * @param objectId Identificador único del objeto.
     * @param bounds Caja envolvente AABB en espacio mundo.
     * @param flags Banderas opcionales del objeto.
     * @return true si se añadió; false si se alcanzó MAX_OBJECTS.
     */
    bool AddObject(uint32_t objectId, const SpatialAABB& bounds, uint32_t flags = 0u) noexcept;

    /// @brief Construye iterativamente la jerarquía BVH sobre los objetos añadidos.
    void Build() noexcept;

    /**
     * @brief Consulta los objetos visibles dentro de un frustum de visión.
     * @param frustum Volumen de visión a evaluar.
     * @param outIds Arreglo de salida donde se escriben los objectId visibles.
     * @param maxOut Capacidad máxima de outIds.
     * @return Número de objetos escritos en outIds.
     */
    [[nodiscard]] uint32_t QueryFrustum(const ViewFrustum& frustum,
                                          uint32_t* outIds,
                                          uint32_t maxOut) const noexcept;

    /**
     * @brief Lanza un rayo contra el BVH y devuelve el impacto más cercano.
     * @param origin Origen del rayo en espacio mundo.
     * @param dir Dirección normalizada del rayo.
     * @param maxDist Distancia máxima de intersección.
     * @param outObjectId Identificador del objeto impactado.
     * @param outHitDist Distancia al impacto más cercano.
     * @return true si se encontró una intersección válida.
     */
    [[nodiscard]] bool QueryRay(const Point3D& origin,
                                const Point3D& dir,
                                float maxDist,
                                uint32_t& outObjectId,
                                float& outHitDist) const noexcept;

    /// @brief Devuelve el número de objetos registrados.
    /// @return Cantidad de objetos en la escena.
    [[nodiscard]] uint32_t GetObjectCount() const noexcept { return m_objectCount; }
    /// @brief Devuelve el número de nodos generados tras Build().
    /// @return Cantidad de nodos del BVH.
    [[nodiscard]] uint32_t GetNodeCount() const noexcept { return m_nodeCount; }
    /// @brief Indica si el árbol BVH está construido y actualizado.
    /// @return true si el BVH está construido.
    [[nodiscard]] bool IsBuilt() const noexcept { return m_built; }

private:
    struct BuildRange {
        uint32_t nodeIdx{0u};
        uint32_t start{0u};
        uint32_t count{0u};
    };

    std::array<SceneBVHObject, MAX_OBJECTS> m_objects{};
    std::array<uint32_t, MAX_OBJECTS> m_indices{};
    std::array<SceneBVHNode, MAX_NODES> m_nodes{};
    uint32_t m_objectCount{0u};
    uint32_t m_nodeCount{0u};
    bool m_built{false};
};

} // namespace Neleo
