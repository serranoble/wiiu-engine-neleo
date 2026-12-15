#include "Core/Spatial/SceneBVH.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

namespace {

[[nodiscard]] Point3D ComputeObjectCentroid(const SpatialAABB& bounds) noexcept {
    return bounds.Center();
}

} // namespace

void SceneBVH::Clear() noexcept {
    m_objectCount = 0u;
    m_nodeCount = 0u;
    m_built = false;
}

bool SceneBVH::AddObject(uint32_t objectId, const SpatialAABB& bounds, uint32_t flags) noexcept {
    if (m_objectCount >= MAX_OBJECTS) {
        return false;
    }
    m_objects[m_objectCount].bounds = bounds;
    m_objects[m_objectCount].objectId = objectId;
    m_objects[m_objectCount].flags = flags;
    m_indices[m_objectCount] = m_objectCount;
    ++m_objectCount;
    m_built = false;
    return true;
}

void SceneBVH::Build() noexcept {
    m_nodeCount = 0u;
    m_built = false;
    if (m_objectCount == 0u) {
        m_built = true;
        return;
    }

    for (uint32_t i = 0u; i < m_objectCount; ++i) {
        m_indices[i] = i;
    }

    m_nodeCount = 1u;
    std::array<BuildRange, 64u> stack{};
    uint32_t sp = 0u;
    stack[sp++] = BuildRange{0u, 0u, m_objectCount};

    while (sp > 0u) {
        const BuildRange range = stack[--sp];
        SceneBVHNode& node = m_nodes[range.nodeIdx];

        SpatialAABB nodeBounds{};
        SpatialAABB centroidBounds{};
        for (uint32_t i = range.start; i < range.start + range.count; ++i) {
            const SpatialAABB& objBox = m_objects[m_indices[i]].bounds;
            nodeBounds.Expand(objBox);
            centroidBounds.Expand(ComputeObjectCentroid(objBox));
        }
        node.bounds = nodeBounds;

        if (range.count <= LEAF_THRESHOLD || (m_nodeCount + 2u) > MAX_NODES || sp + 2u > stack.size()) {
            node.leftFirst = range.start;
            node.count = range.count;
            continue;
        }

        const Point3D ext = centroidBounds.Extent();
        int axis = 0;
        if (ext.y > ext.x && ext.y >= ext.z) {
            axis = 1;
        } else if (ext.z > ext.x && ext.z > ext.y) {
            axis = 2;
        }

        const float axisSpan = (axis == 0) ? ext.x : ((axis == 1) ? ext.y : ext.z);
        if (axisSpan < 1e-5f) {
            node.leftFirst = range.start;
            node.count = range.count;
            continue;
        }

        const float splitPos = (axis == 0)
            ? (centroidBounds.min.x + centroidBounds.max.x) * 0.5f
            : ((axis == 1) ? (centroidBounds.min.y + centroidBounds.max.y) * 0.5f
                           : (centroidBounds.min.z + centroidBounds.max.z) * 0.5f);

        uint32_t left = range.start;
        uint32_t right = range.start + range.count - 1u;
        while (left <= right) {
            const Point3D c = ComputeObjectCentroid(m_objects[m_indices[left]].bounds);
            const float v = (axis == 0) ? c.x : ((axis == 1) ? c.y : c.z);
            if (v < splitPos) {
                ++left;
            } else {
                std::swap(m_indices[left], m_indices[right]);
                if (right == 0u) {
                    break;
                }
                --right;
            }
        }

        uint32_t leftCount = left - range.start;
        if (leftCount == 0u || leftCount == range.count) {
            leftCount = range.count / 2u;
        }

        const uint32_t leftChildIdx = m_nodeCount++;
        const uint32_t rightChildIdx = m_nodeCount++;
        node.leftFirst = leftChildIdx;
        node.count = 0u;

        stack[sp++] = BuildRange{rightChildIdx, range.start + leftCount, range.count - leftCount};
        stack[sp++] = BuildRange{leftChildIdx, range.start, leftCount};
    }

    m_built = true;
}

uint32_t SceneBVH::QueryFrustum(const ViewFrustum& frustum,
                                uint32_t* outIds,
                                uint32_t maxOut) const noexcept {
    if (!m_built || m_nodeCount == 0u || m_objectCount == 0u) {
        return 0u;
    }

    FrustumPlane planes[6]{};
    for (uint32_t i = 0u; i < 6u; ++i) {
        planes[i] = frustum.GetPlane(i);
    }

    std::array<uint32_t, 64u> stack{};
    uint32_t sp = 0u;
    stack[sp++] = 0u;

    uint32_t found = 0u;
    while (sp > 0u) {
        const uint32_t nodeIdx = stack[--sp];
        const SceneBVHNode& node = m_nodes[nodeIdx];
        if (!node.bounds.IntersectsFrustum(planes)) {
            continue;
        }

        if (node.count > 0u) {
            for (uint32_t i = 0u; i < node.count; ++i) {
                const SceneBVHObject& obj = m_objects[m_indices[node.leftFirst + i]];
                if (obj.bounds.IntersectsFrustum(planes)) {
                    if (outIds && found < maxOut) {
                        outIds[found] = obj.objectId;
                    }
                    ++found;
                }
            }
        } else {
            if (sp + 2u <= stack.size()) {
                stack[sp++] = node.leftFirst + 1u;
                stack[sp++] = node.leftFirst;
            }
        }
    }

    return found;
}

bool SceneBVH::QueryRay(const Point3D& origin,
                        const Point3D& dir,
                        float maxDist,
                        uint32_t& outObjectId,
                        float& outHitDist) const noexcept {
    if (!m_built || m_nodeCount == 0u || m_objectCount == 0u) {
        return false;
    }

    const Point3D invDir{
        (std::abs(dir.x) > 1e-8f) ? (1.0f / dir.x) : 1e8f,
        (std::abs(dir.y) > 1e-8f) ? (1.0f / dir.y) : 1e8f,
        (std::abs(dir.z) > 1e-8f) ? (1.0f / dir.z) : 1e8f
    };

    std::array<uint32_t, 64u> stack{};
    uint32_t sp = 0u;
    stack[sp++] = 0u;

    bool hit = false;
    float bestDist = maxDist;
    uint32_t bestId = 0u;

    while (sp > 0u) {
        const uint32_t nodeIdx = stack[--sp];
        const SceneBVHNode& node = m_nodes[nodeIdx];
        float nodeNear = 0.0f;
        if (!node.bounds.IntersectsRay(origin, invDir, bestDist, nodeNear)) {
            continue;
        }

        if (node.count > 0u) {
            for (uint32_t i = 0u; i < node.count; ++i) {
                const SceneBVHObject& obj = m_objects[m_indices[node.leftFirst + i]];
                float objNear = 0.0f;
                if (obj.bounds.IntersectsRay(origin, invDir, bestDist, objNear)) {
                    bestDist = objNear;
                    bestId = obj.objectId;
                    hit = true;
                }
            }
        } else {
            const uint32_t leftIdx = node.leftFirst;
            const uint32_t rightIdx = node.leftFirst + 1u;
            float leftNear = 1e30f;
            float rightNear = 1e30f;
            const bool hitLeft = m_nodes[leftIdx].bounds.IntersectsRay(origin, invDir, bestDist, leftNear);
            const bool hitRight = m_nodes[rightIdx].bounds.IntersectsRay(origin, invDir, bestDist, rightNear);

            if (hitLeft && hitRight) {
                if (sp + 2u <= stack.size()) {
                    if (leftNear < rightNear) {
                        stack[sp++] = rightIdx;
                        stack[sp++] = leftIdx;
                    } else {
                        stack[sp++] = leftIdx;
                        stack[sp++] = rightIdx;
                    }
                }
            } else if (hitLeft && sp < stack.size()) {
                stack[sp++] = leftIdx;
            } else if (hitRight && sp < stack.size()) {
                stack[sp++] = rightIdx;
            }
        }
    }

    if (hit) {
        outObjectId = bestId;
        outHitDist = bestDist;
    }
    return hit;
}

} // namespace Neleo
