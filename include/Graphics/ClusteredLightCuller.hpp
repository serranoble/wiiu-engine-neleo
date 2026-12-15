#pragma once

/**
 * @file ClusteredLightCuller.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de ClusteredLightCuller.
 */

#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief [RTR4 Ola 5 - Cap. 20.4] Luz puntual dinamica alineada a 32B para Clustered Forward en CPU Core 2.
 */
struct alignas(32) ClusteredPointLight {
    float posRadius[4]{0.0f, 0.0f, 0.0f, 1.0f};      // xyz = world pos, w = radius
    float colorIntensity[4]{1.0f, 1.0f, 1.0f, 1.0f}; // rgb = color, w = intensity
};
static_assert(sizeof(ClusteredPointLight) == 32u, "ClusteredPointLight debe medir 32B (L1D Espresso)");

/**
 * @brief [RTR4 Ola 5 - Cap. 20.4] Clustered Forward Light Culler en CPU (Core 2 SMP vía JobSystem).
 *
 * Divide el frustum en 16x8x16 = 2048 clusters view-space con particion exponencial en Z,
 * evalúa hasta 64 luces puntuales dinamicas en paralelo (Zero-Alloc) y empaqueta
 * dos texturas compactas para GPU:
 * - Cluster Grid: 128x32 RGBA8 (2 texels/cluster = hasta 8 indices de luz por cluster, centinela 255).
 * - Light Data:   64x2  RGBA32F (fila 0: worldPos.xyz + radius, fila 1: color.rgb + intensity).
 */
class ClusteredLightCuller {
public:
    static constexpr uint32_t CLUSTER_X = 16u;
    static constexpr uint32_t CLUSTER_Y = 8u;
    static constexpr uint32_t CLUSTER_Z = 16u;
    static constexpr uint32_t TOTAL_CLUSTERS = CLUSTER_X * CLUSTER_Y * CLUSTER_Z; // 2048
    static constexpr uint32_t MAX_LIGHTS = 64u;
    static constexpr uint32_t MAX_LIGHTS_PER_CLUSTER = 8u;
    static constexpr uint8_t  EMPTY_LIGHT_INDEX = 255u;

    static constexpr uint32_t GRID_TEX_WIDTH  = 128u;
    static constexpr uint32_t GRID_TEX_HEIGHT = 32u; // 128*32 = 4096 = 2048 * 2 texels
    static constexpr uint32_t LIGHT_TEX_WIDTH = 64u;
    static constexpr uint32_t LIGHT_TEX_HEIGHT = 2u;

    ClusteredLightCuller() noexcept;

    void Clear() noexcept;
    bool AddLight(const Point3D& pos, float radius, const Point3D& color, float intensity) noexcept;

    void SetHeatmapMode(bool enabled) noexcept { m_heatmapMode = enabled; }
    [[nodiscard]] bool IsHeatmapMode() const noexcept { return m_heatmapMode; }

    void BuildClusters(const Matrix4x4& viewMatrix,
                       const Matrix4x4& projMatrix,
                       float nearPlane,
                       float farPlane) noexcept;

    [[nodiscard]] uint32_t GetActiveLightCount() const noexcept { return m_lightCount; }
    [[nodiscard]] uint32_t GetOccupiedClusterCount() const noexcept { return m_occupiedClusters; }
    [[nodiscard]] uint32_t GetMaxLightsInAnyCluster() const noexcept { return m_maxLightsInCluster; }
    [[nodiscard]] uint32_t GetTotalLightAssignments() const noexcept { return m_totalAssignments; }
    [[nodiscard]] uint32_t GetFrameGeneration() const noexcept { return m_generation; }
    [[nodiscard]] float GetNearPlane() const noexcept { return m_nearPlane; }
    [[nodiscard]] float GetFarPlane() const noexcept { return m_farPlane; }

    [[nodiscard]] const ClusteredPointLight* GetLights() const noexcept { return m_lights.data(); }
    [[nodiscard]] const uint8_t* GetClusterGridTexels() const noexcept { return m_clusterGridTexels.data(); }
    [[nodiscard]] const float* GetLightDataTexels() const noexcept { return m_lightDataTexels.data(); }
    [[nodiscard]] const uint8_t* GetPackedLightDataTexels() const noexcept { return m_packedLightTexels.data(); }
    [[nodiscard]] const float* GetLightBoundsMin() const noexcept { return m_lightBoundsMin; }
    [[nodiscard]] const float* GetLightBoundsExtent() const noexcept { return m_lightBoundsExtent; }
    [[nodiscard]] float GetMaxLightRadius() const noexcept { return m_maxLightRadius; }
    [[nodiscard]] float GetMaxLightIntensity() const noexcept { return m_maxLightIntensity; }

    [[nodiscard]] uint8_t GetClusterLightIndex(uint32_t clusterIdx, uint32_t slot) const noexcept;

private:
    struct alignas(32) ClusterBuildContext {
        const ClusteredPointLight* worldLights{nullptr};
        std::array<ClusteredPointLight, MAX_LIGHTS> viewLights{};
        uint32_t lightCount{0u};
        float nearPlane{0.2f};
        float farPlane{120.0f};
        float invProjX{1.0f};
        float invProjY{1.0f};
        std::array<float, CLUSTER_Z + 1u> zSlices{};
        uint8_t* clusterGridTexels{nullptr};
        alignas(32) std::array<uint8_t, TOTAL_CLUSTERS> clusterCounts{};
    };

    static void ClusterWorkerJob(uint32_t startCluster, uint32_t endCluster, void* userData);

    alignas(32) std::array<ClusteredPointLight, MAX_LIGHTS> m_lights{};
    alignas(256) std::array<uint8_t, GRID_TEX_WIDTH * GRID_TEX_HEIGHT * 4u> m_clusterGridTexels{};
    alignas(256) std::array<float, LIGHT_TEX_WIDTH * LIGHT_TEX_HEIGHT * 4u> m_lightDataTexels{};
    alignas(256) std::array<uint8_t, LIGHT_TEX_WIDTH * LIGHT_TEX_HEIGHT * 4u> m_packedLightTexels{};
    alignas(32) ClusterBuildContext m_buildCtx{};

    float m_lightBoundsMin[3]{0.0f, 0.0f, 0.0f};
    float m_lightBoundsExtent[3]{1.0f, 1.0f, 1.0f};
    float m_maxLightRadius{1.0f};
    float m_maxLightIntensity{1.0f};

    uint32_t m_lightCount{0u};
    uint32_t m_occupiedClusters{0u};
    uint32_t m_maxLightsInCluster{0u};
    uint32_t m_totalAssignments{0u};
    uint32_t m_generation{0u};
    float m_nearPlane{0.2f};
    float m_farPlane{120.0f};
    bool m_heatmapMode{false};
};

} // namespace Neleo
