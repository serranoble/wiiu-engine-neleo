#pragma once

/**
 * @file ClusteredLightCuller.hpp
 * @ingroup engine_graphics
 * @brief Culler de luces puntuales en clusters de frustum sobre CPU para Clustered Forward.
 */

#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Luz puntual dinámica alineada a 32 bytes para Clustered Forward en CPU Core 2.
 */
struct alignas(32) ClusteredPointLight {
    float posRadius[4]{0.0f, 0.0f, 0.0f, 1.0f};      ///< Posición en mundo (xyz) y radio de atenuación (w).
    float colorIntensity[4]{1.0f, 1.0f, 1.0f, 1.0f}; ///< Color RGB lineal (rgb) e intensidad (w).
};
static_assert(sizeof(ClusteredPointLight) == 32u, "ClusteredPointLight debe medir 32B (L1D Espresso)");

/**
 * @brief Clustered Forward Light Culler en CPU (Core 2 SMP vía JobSystem).
 *
 * Divide el frustum en 16x8x16 = 2048 clusters en espacio de vista con partición exponencial en Z,
 * evalúa hasta 64 luces puntuales dinámicas en paralelo sin asignaciones dinámicas y empaqueta
 * dos texturas compactas para GPU:
 * - Cluster Grid: 128x32 RGBA8 (2 texels/cluster = hasta 8 índices de luz por cluster, centinela 255).
 * - Light Data:   64x2  RGBA32F (fila 0: `worldPos.xyz + radius`, fila 1: `color.rgb + intensity`).
 */
class ClusteredLightCuller {
public:
    static constexpr uint32_t CLUSTER_X = 16u;  ///< Divisiones del frustum en el eje X.
    static constexpr uint32_t CLUSTER_Y = 8u;   ///< Divisiones del frustum en el eje Y.
    static constexpr uint32_t CLUSTER_Z = 16u;  ///< Divisiones exponenciales del frustum en el eje Z.
    static constexpr uint32_t TOTAL_CLUSTERS = CLUSTER_X * CLUSTER_Y * CLUSTER_Z; ///< Número total de clusters (2048).
    static constexpr uint32_t MAX_LIGHTS = 64u; ///< Máximo de luces puntuales dinámicas soportadas.
    static constexpr uint32_t MAX_LIGHTS_PER_CLUSTER = 8u; ///< Máximo de índices de luz por cluster.
    static constexpr uint8_t  EMPTY_LIGHT_INDEX = 255u;    ///< Valor centinela para slot de luz vacío.

    static constexpr uint32_t GRID_TEX_WIDTH  = 128u; ///< Ancho de la textura de grilla de clusters.
    static constexpr uint32_t GRID_TEX_HEIGHT = 32u;  ///< Alto de la textura de grilla de clusters (128*32 = 4096 = 2048*2 texels).
    static constexpr uint32_t LIGHT_TEX_WIDTH = 64u;  ///< Ancho de la textura de datos de luces.
    static constexpr uint32_t LIGHT_TEX_HEIGHT = 2u;  ///< Alto de la textura de datos de luces.

    /** @brief Constructor por defecto que inicializa los buffers de clusters y luces. */
    ClusteredLightCuller() noexcept;

    /** @brief Elimina todas las luces puntuales registradas para el cuadro actual. */
    void Clear() noexcept;

    /**
     * @brief Registra una luz puntual dinámica para el cálculo de clusters.
     * @param pos Posición de la luz en espacio mundo.
     * @param radius Radio máximo de influencia en metros.
     * @param color Color RGB lineal de la luz.
     * @param intensity Multiplicador de intensidad.
     * @return true si la luz se agregó; false si se alcanzó `MAX_LIGHTS` o el radio es inválido.
     */
    bool AddLight(const Point3D& pos, float radius, const Point3D& color, float intensity) noexcept;

    /** @brief Habilita o deshabilita el modo de visualización heatmap de densidad de luces. @param enabled Estado del modo heatmap. */
    void SetHeatmapMode(bool enabled) noexcept { m_heatmapMode = enabled; }
    /** @brief Indica si el modo heatmap está activo. @return true si está habilitado. */
    [[nodiscard]] bool IsHeatmapMode() const noexcept { return m_heatmapMode; }

    /**
     * @brief Construye la asignación de luces a los 2048 clusters del frustum y empaqueta las texturas GPU.
     * @param viewMatrix Matriz de vista de la cámara.
     * @param projMatrix Matriz de proyección de la cámara.
     * @param nearPlane Distancia del plano cercano en metros.
     * @param farPlane Distancia del plano lejano en metros.
     */
    void BuildClusters(const Matrix4x4& viewMatrix,
                       const Matrix4x4& projMatrix,
                       float nearPlane,
                       float farPlane) noexcept;

    /** @brief Obtiene el número de luces activas en el cuadro actual. @return Cantidad de luces. */
    [[nodiscard]] uint32_t GetActiveLightCount() const noexcept { return m_lightCount; }
    /** @brief Obtiene el número de clusters que contienen al menos una luz. @return Clusters ocupados. */
    [[nodiscard]] uint32_t GetOccupiedClusterCount() const noexcept { return m_occupiedClusters; }
    /** @brief Obtiene el máximo de luces asignadas a un solo cluster. @return Máximo de luces por cluster. */
    [[nodiscard]] uint32_t GetMaxLightsInAnyCluster() const noexcept { return m_maxLightsInCluster; }
    /** @brief Obtiene el total acumulado de asignaciones luz-cluster. @return Total de asignaciones. */
    [[nodiscard]] uint32_t GetTotalLightAssignments() const noexcept { return m_totalAssignments; }
    /** @brief Obtiene el contador de generación de frames del culler. @return Número de generación. */
    [[nodiscard]] uint32_t GetFrameGeneration() const noexcept { return m_generation; }
    /** @brief Obtiene el plano cercano usado en la última construcción. @return Plano cercano en metros. */
    [[nodiscard]] float GetNearPlane() const noexcept { return m_nearPlane; }
    /** @brief Obtiene el plano lejano usado en la última construcción. @return Plano lejano en metros. */
    [[nodiscard]] float GetFarPlane() const noexcept { return m_farPlane; }

    /** @brief Obtiene el puntero al arreglo de luces puntuales registradas. @return Puntero constante a ClusteredPointLight. */
    [[nodiscard]] const ClusteredPointLight* GetLights() const noexcept { return m_lights.data(); }
    /** @brief Obtiene los texels RGBA8 de la grilla de clusters (128x32). @return Puntero a bytes RGBA8. */
    [[nodiscard]] const uint8_t* GetClusterGridTexels() const noexcept { return m_clusterGridTexels.data(); }
    /** @brief Obtiene los texels RGBA32F de datos de luces (64x2). @return Puntero a floats RGBA32F. */
    [[nodiscard]] const float* GetLightDataTexels() const noexcept { return m_lightDataTexels.data(); }
    /** @brief Obtiene los texels RGBA8 empaquetados de datos de luces (64x2). @return Puntero a bytes RGBA8. */
    [[nodiscard]] const uint8_t* GetPackedLightDataTexels() const noexcept { return m_packedLightTexels.data(); }
    /** @brief Obtiene las coordenadas mínimas del volumen envolvente de luces. @return Puntero a arreglo de 3 floats. */
    [[nodiscard]] const float* GetLightBoundsMin() const noexcept { return m_lightBoundsMin; }
    /** @brief Obtiene la extensión del volumen envolvente de luces. @return Puntero a arreglo de 3 floats. */
    [[nodiscard]] const float* GetLightBoundsExtent() const noexcept { return m_lightBoundsExtent; }
    /** @brief Obtiene el radio máximo entre las luces activas. @return Radio máximo en metros. */
    [[nodiscard]] float GetMaxLightRadius() const noexcept { return m_maxLightRadius; }
    /** @brief Obtiene la intensidad máxima entre las luces activas. @return Intensidad máxima. */
    [[nodiscard]] float GetMaxLightIntensity() const noexcept { return m_maxLightIntensity; }

    /**
     * @brief Obtiene el índice de luz almacenado en un slot específico de un cluster.
     * @param clusterIdx Índice del cluster en [0, TOTAL_CLUSTERS).
     * @param slot Índice del slot en [0, MAX_LIGHTS_PER_CLUSTER).
     * @return Índice de luz o `EMPTY_LIGHT_INDEX` (255) si está vacío.
     */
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
