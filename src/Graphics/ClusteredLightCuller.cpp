#include "Graphics/ClusteredLightCuller.hpp"
#include "Core/JobSystem.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Neleo {

ClusteredLightCuller::ClusteredLightCuller() noexcept {
    Clear();
}

void ClusteredLightCuller::Clear() noexcept {
    m_lightCount = 0u;
    m_occupiedClusters = 0u;
    m_maxLightsInCluster = 0u;
    m_totalAssignments = 0u;
    m_clusterGridTexels.fill(EMPTY_LIGHT_INDEX);
    m_lightDataTexels.fill(0.0f);
    m_packedLightTexels.fill(0u);
    m_lightBoundsMin[0] = m_lightBoundsMin[1] = m_lightBoundsMin[2] = 0.0f;
    m_lightBoundsExtent[0] = m_lightBoundsExtent[1] = m_lightBoundsExtent[2] = 1.0f;
    m_maxLightRadius = 1.0f;
    m_maxLightIntensity = 1.0f;
}

bool ClusteredLightCuller::AddLight(const Point3D& pos,
                                    float radius,
                                    const Point3D& color,
                                    float intensity) noexcept {
    if (m_lightCount >= MAX_LIGHTS) {
        return false;
    }
    ClusteredPointLight& l = m_lights[m_lightCount++];
    l.posRadius[0] = pos.x;
    l.posRadius[1] = pos.y;
    l.posRadius[2] = pos.z;
    l.posRadius[3] = (radius > 0.05f) ? radius : 0.05f;
    l.colorIntensity[0] = color.x;
    l.colorIntensity[1] = color.y;
    l.colorIntensity[2] = color.z;
    l.colorIntensity[3] = (intensity > 0.0f) ? intensity : 0.0f;
    return true;
}

uint8_t ClusteredLightCuller::GetClusterLightIndex(uint32_t clusterIdx, uint32_t slot) const noexcept {
    if (clusterIdx >= TOTAL_CLUSTERS || slot >= MAX_LIGHTS_PER_CLUSTER) {
        return EMPTY_LIGHT_INDEX;
    }
    const uint32_t baseTexel = clusterIdx * 2u + (slot >> 2u);
    const uint32_t comp = slot & 3u;
    return m_clusterGridTexels[baseTexel * 4u + comp];
}

void ClusteredLightCuller::ClusterWorkerJob(uint32_t startCluster, uint32_t endCluster, void* userData) {
    auto* ctx = static_cast<ClusterBuildContext*>(userData);
    if (!ctx || !ctx->clusterGridTexels) {
        return;
    }

    constexpr float invClusterX = 1.0f / static_cast<float>(CLUSTER_X);
    constexpr float invClusterY = 1.0f / static_cast<float>(CLUSTER_Y);

    for (uint32_t c = startCluster; c < endCluster; ++c) {
        const uint32_t iz = c / (CLUSTER_X * CLUSTER_Y);
        const uint32_t rem = c - iz * (CLUSTER_X * CLUSTER_Y);
        const uint32_t iy = rem / CLUSTER_X;
        const uint32_t ix = rem - iy * CLUSTER_X;

        const float ndcMinX = -1.0f + 2.0f * (static_cast<float>(ix) * invClusterX);
        const float ndcMaxX = -1.0f + 2.0f * (static_cast<float>(ix + 1u) * invClusterX);
        const float ndcMinY = -1.0f + 2.0f * (static_cast<float>(iy) * invClusterY);
        const float ndcMaxY = -1.0f + 2.0f * (static_cast<float>(iy + 1u) * invClusterY);

        const float z0 = ctx->zSlices[iz];
        const float z1 = ctx->zSlices[iz + 1u];

        const float x00 = ndcMinX * z0 * ctx->invProjX;
        const float x10 = ndcMaxX * z0 * ctx->invProjX;
        const float x01 = ndcMinX * z1 * ctx->invProjX;
        const float x11 = ndcMaxX * z1 * ctx->invProjX;

        const float y00 = ndcMinY * z0 * ctx->invProjY;
        const float y10 = ndcMaxY * z0 * ctx->invProjY;
        const float y01 = ndcMinY * z1 * ctx->invProjY;
        const float y11 = ndcMaxY * z1 * ctx->invProjY;

        const float minX = std::min(std::min(x00, x10), std::min(x01, x11));
        const float maxX = std::max(std::max(x00, x10), std::max(x01, x11));
        const float minY = std::min(std::min(y00, y10), std::min(y01, y11));
        const float maxY = std::max(std::max(y00, y10), std::max(y01, y11));
        // En view space mirando a -Z, z1 (mas lejano) es mas negativo que z0
        const float minZ = -z1;
        const float maxZ = -z0;
        const float centerX = (minX + maxX) * 0.5f;
        const float centerY = (minY + maxY) * 0.5f;
        const float centerZ = (minZ + maxZ) * 0.5f;

        uint8_t localList[MAX_LIGHTS_PER_CLUSTER]{
            EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX,
            EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX, EMPTY_LIGHT_INDEX
        };
        float localDistSq[MAX_LIGHTS_PER_CLUSTER]{
            1e30f, 1e30f, 1e30f, 1e30f, 1e30f, 1e30f, 1e30f, 1e30f
        };
        uint8_t count = 0u;

        for (uint32_t li = 0u; li < ctx->lightCount; ++li) {
            const ClusteredPointLight& vl = ctx->viewLights[li];
            const float lx = vl.posRadius[0];
            const float ly = vl.posRadius[1];
            const float lz = vl.posRadius[2];
            const float r = vl.posRadius[3];

            const float cx = std::clamp(lx, minX, maxX);
            const float cy = std::clamp(ly, minY, maxY);
            const float cz = std::clamp(lz, minZ, maxZ);

            const float dx = lx - cx;
            const float dy = ly - cy;
            const float dz = lz - cz;
            const float rPad = r + 0.15f;
            const float aabbDistSq = dx * dx + dy * dy + dz * dz;
            if (aabbDistSq <= (rPad * rPad)) {
                const float invR2 = 1.0f / std::max(r * r, 0.0025f);
                const float cdx = lx - centerX;
                const float cdy = ly - centerY;
                const float cdz = lz - centerZ;
                const float centerDistSq = cdx * cdx + cdy * cdy + cdz * cdz;
                const float score = aabbDistSq * invR2 + centerDistSq * invR2 * 0.05f;
                if (count < MAX_LIGHTS_PER_CLUSTER) {
                    localList[count] = static_cast<uint8_t>(li);
                    localDistSq[count] = score;
                    ++count;
                } else {
                    uint32_t worstSlot = 0u;
                    for (uint32_t s = 1u; s < MAX_LIGHTS_PER_CLUSTER; ++s) {
                        if (localDistSq[s] > localDistSq[worstSlot]) {
                            worstSlot = s;
                        }
                    }
                    if (score < localDistSq[worstSlot]) {
                        localList[worstSlot] = static_cast<uint8_t>(li);
                        localDistSq[worstSlot] = score;
                    }
                }
            }
        }

        ctx->clusterCounts[c] = count;
        const uint32_t texel0Offset = (c * 2u) * 4u;
        ctx->clusterGridTexels[texel0Offset + 0u] = localList[0];
        ctx->clusterGridTexels[texel0Offset + 1u] = localList[1];
        ctx->clusterGridTexels[texel0Offset + 2u] = localList[2];
        ctx->clusterGridTexels[texel0Offset + 3u] = localList[3];
        ctx->clusterGridTexels[texel0Offset + 4u] = localList[4];
        ctx->clusterGridTexels[texel0Offset + 5u] = localList[5];
        ctx->clusterGridTexels[texel0Offset + 6u] = localList[6];
        ctx->clusterGridTexels[texel0Offset + 7u] = localList[7];
    }
}

void ClusteredLightCuller::BuildClusters(const Matrix4x4& viewMatrix,
                                         const Matrix4x4& projMatrix,
                                         float nearPlane,
                                         float farPlane) noexcept {
    m_nearPlane = (nearPlane > 0.05f) ? nearPlane : 0.05f;
    m_farPlane = (farPlane > m_nearPlane + 0.5f) ? farPlane : (m_nearPlane + 0.5f);

    m_buildCtx.worldLights = m_lights.data();
    m_buildCtx.lightCount = m_lightCount;
    m_buildCtx.nearPlane = m_nearPlane;
    m_buildCtx.farPlane = m_farPlane;
    m_buildCtx.invProjX = (std::abs(projMatrix.m[0]) > 1e-5f) ? (1.0f / projMatrix.m[0]) : 1.0f;
    m_buildCtx.invProjY = (std::abs(projMatrix.m[5]) > 1e-5f) ? (1.0f / projMatrix.m[5]) : 1.0f;
    const float depthRatio = m_farPlane / m_nearPlane;
    for (uint32_t z = 0u; z <= CLUSTER_Z; ++z) {
        m_buildCtx.zSlices[z] = m_nearPlane * std::pow(depthRatio, static_cast<float>(z) / static_cast<float>(CLUSTER_Z));
    }
    m_buildCtx.clusterGridTexels = m_clusterGridTexels.data();

    // Empaqueta tabla de luces (64x2 RGBA32F + 64x2 UNORM_R8_G8_B8_A8) y transforma posiciones a view-space
    m_lightDataTexels.fill(0.0f);
    m_packedLightTexels.fill(0u);
    if (m_lightCount == 0u) {
        m_lightBoundsMin[0] = m_lightBoundsMin[1] = m_lightBoundsMin[2] = 0.0f;
        m_lightBoundsExtent[0] = m_lightBoundsExtent[1] = m_lightBoundsExtent[2] = 1.0f;
        m_maxLightRadius = 1.0f;
        m_maxLightIntensity = 1.0f;
        m_clusterGridTexels.fill(EMPTY_LIGHT_INDEX);
        m_occupiedClusters = 0u;
        m_maxLightsInCluster = 0u;
        m_totalAssignments = 0u;
        ++m_generation;
        return;
    }

    float minB[3]{m_lights[0].posRadius[0], m_lights[0].posRadius[1], m_lights[0].posRadius[2]};
    float maxB[3]{minB[0], minB[1], minB[2]};
    float maxRad = 0.1f;
    float maxInt = 0.1f;
    for (uint32_t i = 0u; i < m_lightCount; ++i) {
        const ClusteredPointLight& wl = m_lights[i];
        for (uint32_t k = 0u; k < 3u; ++k) {
            minB[k] = std::min(minB[k], wl.posRadius[k]);
            maxB[k] = std::max(maxB[k], wl.posRadius[k]);
        }
        maxRad = std::max(maxRad, wl.posRadius[3]);
        maxInt = std::max(maxInt, wl.colorIntensity[3]);
    }
    for (uint32_t k = 0u; k < 3u; ++k) {
        m_lightBoundsMin[k] = minB[k];
        m_lightBoundsExtent[k] = std::max(maxB[k] - minB[k], 0.01f);
    }
    m_maxLightRadius = maxRad;
    m_maxLightIntensity = maxInt;
    const float invExt[3]{1.0f / m_lightBoundsExtent[0], 1.0f / m_lightBoundsExtent[1], 1.0f / m_lightBoundsExtent[2]};
    const float invMaxRad = 1.0f / maxRad;
    const float invMaxInt = 1.0f / maxInt;
    auto toU8 = [](float v) noexcept -> uint8_t {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };

    for (uint32_t i = 0u; i < m_lightCount; ++i) {
        const ClusteredPointLight& wl = m_lights[i];
        const uint32_t row0 = i * 4u;
        const uint32_t row1 = (LIGHT_TEX_WIDTH + i) * 4u;
        m_lightDataTexels[row0 + 0u] = wl.posRadius[0];
        m_lightDataTexels[row0 + 1u] = wl.posRadius[1];
        m_lightDataTexels[row0 + 2u] = wl.posRadius[2];
        m_lightDataTexels[row0 + 3u] = wl.posRadius[3];
        m_lightDataTexels[row1 + 0u] = wl.colorIntensity[0];
        m_lightDataTexels[row1 + 1u] = wl.colorIntensity[1];
        m_lightDataTexels[row1 + 2u] = wl.colorIntensity[2];
        m_lightDataTexels[row1 + 3u] = wl.colorIntensity[3];

        m_packedLightTexels[row0 + 0u] = toU8((wl.posRadius[0] - minB[0]) * invExt[0]);
        m_packedLightTexels[row0 + 1u] = toU8((wl.posRadius[1] - minB[1]) * invExt[1]);
        m_packedLightTexels[row0 + 2u] = toU8((wl.posRadius[2] - minB[2]) * invExt[2]);
        m_packedLightTexels[row0 + 3u] = toU8(wl.posRadius[3] * invMaxRad);
        m_packedLightTexels[row1 + 0u] = toU8(wl.colorIntensity[0]);
        m_packedLightTexels[row1 + 1u] = toU8(wl.colorIntensity[1]);
        m_packedLightTexels[row1 + 2u] = toU8(wl.colorIntensity[2]);
        m_packedLightTexels[row1 + 3u] = toU8(wl.colorIntensity[3] * invMaxInt);

        ClusteredPointLight& vl = m_buildCtx.viewLights[i];
        const float wx = wl.posRadius[0];
        const float wy = wl.posRadius[1];
        const float wz = wl.posRadius[2];
        vl.posRadius[0] = viewMatrix.m[0] * wx + viewMatrix.m[4] * wy + viewMatrix.m[8]  * wz + viewMatrix.m[12];
        vl.posRadius[1] = viewMatrix.m[1] * wx + viewMatrix.m[5] * wy + viewMatrix.m[9]  * wz + viewMatrix.m[13];
        vl.posRadius[2] = viewMatrix.m[2] * wx + viewMatrix.m[6] * wy + viewMatrix.m[10] * wz + viewMatrix.m[14];
        vl.posRadius[3] = wl.posRadius[3];
        vl.colorIntensity[0] = wl.colorIntensity[0];
        vl.colorIntensity[1] = wl.colorIntensity[1];
        vl.colorIntensity[2] = wl.colorIntensity[2];
        vl.colorIntensity[3] = wl.colorIntensity[3];
    }

    auto& jobSys = JobSystem::Instance();
    if (jobSys.IsInitialized()) {
        // grainSize=32 alinea cada worker a 1 linea de cache L1D de 32B en clusterCounts
        jobSys.ParallelFor(TOTAL_CLUSTERS, 32u, &ClusteredLightCuller::ClusterWorkerJob, &m_buildCtx);
    } else {
        ClusterWorkerJob(0u, TOTAL_CLUSTERS, &m_buildCtx);
    }

    uint32_t occupied = 0u;
    uint32_t maxCount = 0u;
    uint32_t total = 0u;
    for (uint32_t c = 0u; c < TOTAL_CLUSTERS; ++c) {
        const uint32_t cnt = m_buildCtx.clusterCounts[c];
        if (cnt > 0u) {
            ++occupied;
            total += cnt;
            if (cnt > maxCount) {
                maxCount = cnt;
            }
        }
    }

    m_occupiedClusters = occupied;
    m_maxLightsInCluster = maxCount;
    m_totalAssignments = total;
    ++m_generation;
}

} // namespace Neleo
