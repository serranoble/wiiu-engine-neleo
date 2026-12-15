#pragma once

/**
 * @file SceneBVH.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de SceneBVH.
 */

#include "Core/Spatial/Frustum.hpp"
#include "Core/Spatial/SpatialBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief [RTR4 Ola 5 - Cap. 19.1] Entrada de objeto indexado para SceneBVH dinamico Zero-Alloc.
 */
struct alignas(32) SceneBVHObject {
    SpatialAABB bounds{}; // 24 bytes
    uint32_t objectId{0u};
    uint32_t flags{0u};
};
static_assert(sizeof(SceneBVHObject) == 32u, "SceneBVHObject debe alinearse a 32B (L1D Espresso)");

/**
 * @brief [RTR4 Ola 5 - Cap. 19.1] Nodo plano de SceneBVH alineado a linea de cache L1D (32 B).
 */
struct alignas(32) SceneBVHNode {
    SpatialAABB bounds{};   // 24 bytes
    uint32_t leftFirst{0u}; // Si count > 0: indice inicial en m_indices; si count == 0: hijo izquierdo
    uint32_t count{0u};     // > 0: hoja, 0: nodo interno
};
static_assert(sizeof(SceneBVHNode) == 32u, "SceneBVHNode debe medir exactamente 32B (L1D Espresso)");

/**
 * @brief [RTR4 Ola 5 - Cap. 19.1] BVH de escena dinamico Zero-Alloc con construccion iterativa in-place.
 *        Soporta hasta 256 objetos (511 nodos), QueryFrustum y QueryRay sin heap ni recursion.
 */
class SceneBVH {
public:
    static constexpr uint32_t MAX_OBJECTS = 256u;
    static constexpr uint32_t MAX_NODES = 511u;
    static constexpr uint32_t LEAF_THRESHOLD = 2u;

    SceneBVH() noexcept = default;

    void Clear() noexcept;
    bool AddObject(uint32_t objectId, const SpatialAABB& bounds, uint32_t flags = 0u) noexcept;
    void Build() noexcept;

    [[nodiscard]] uint32_t QueryFrustum(const ViewFrustum& frustum,
                                          uint32_t* outIds,
                                          uint32_t maxOut) const noexcept;

    [[nodiscard]] bool QueryRay(const Point3D& origin,
                                const Point3D& dir,
                                float maxDist,
                                uint32_t& outObjectId,
                                float& outHitDist) const noexcept;

    [[nodiscard]] uint32_t GetObjectCount() const noexcept { return m_objectCount; }
    [[nodiscard]] uint32_t GetNodeCount() const noexcept { return m_nodeCount; }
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
