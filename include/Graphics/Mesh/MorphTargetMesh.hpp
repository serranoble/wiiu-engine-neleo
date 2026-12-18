#pragma once

/**
 * @file MorphTargetMesh.hpp
 * @ingroup engine_graphics
 * @brief Malla con soporte de hasta cuatro morph targets evaluados en GPU.
 */

#include "Graphics/Mesh/StaticMesh.hpp"
#include <cstdint>
#include <vector>

namespace Neleo {

/// Número máximo de morph targets simultáneos evaluados en GPU.
constexpr uint32_t MAX_MORPH_TARGETS = 4u;

/**
 * @brief Stream secundario de deltas para Morph Targets GPU (0..3).
 * 96 bytes exactos (múltiplo de línea de caché L1D 32B):
 *   - offset  0..47: aMorphPos0..3   (vec3 x 4, atributos 4..7)
 *   - offset 48..95: aMorphNorm0..3  (vec3 x 4, atributos 8..11)
 */
#pragma pack(push, 4)
struct MorphDeltaVertex {
    float deltaPos[MAX_MORPH_TARGETS][3];    ///< Deltas de posición por morph target (vec3).
    float deltaNormal[MAX_MORPH_TARGETS][3]; ///< Deltas de normal por morph target (vec3).
};
#pragma pack(pop)

static_assert(sizeof(MorphDeltaVertex) == 96u, "MorphDeltaVertex debe tener exactamente 96 bytes");

/**
 * @brief Malla con Blend Shapes / Morph Targets evaluados en Vertex Shader.
 *
 * Combina una StaticMesh base (stream 0, MeshVertex 48B) con un GX2RBuffer/VBO secundario
 * de deltas de posición y normal por vértice (stream 1, MorphDeltaVertex 96B), Zero-Alloc en frame.
 */
class MorphTargetMesh {
public:
    /// Constructor por defecto.
    MorphTargetMesh() noexcept = default;
    /// Destructor que libera los recursos GPU de la malla base y los deltas.
    ~MorphTargetMesh() { Destroy(); }

    MorphTargetMesh(const MorphTargetMesh&) = delete;
    MorphTargetMesh& operator=(const MorphTargetMesh&) = delete;

    /**
     * @brief Constructor por movimiento.
     * @param other Malla origen cuyos recursos se transfieren.
     */
    MorphTargetMesh(MorphTargetMesh&& other) noexcept;

    /**
     * @brief Operador de asignación por movimiento.
     * @param other Malla origen cuyos recursos se transfieren.
     * @return Referencia a esta instancia.
     */
    MorphTargetMesh& operator=(MorphTargetMesh&& other) noexcept;

    /**
     * @brief Crea la malla base y sube el búfer de deltas de morph targets a GPU.
     * @param baseVertices Vértices de la malla base.
     * @param indices Índices de la malla base.
     * @param deltas Arreglo de deltas por vértice.
     * @param activeTargetCount Cantidad de morph targets activos (1..MAX_MORPH_TARGETS).
     * @return true si la creación y subida a GPU tuvieron éxito.
     */
    bool CreateFromMeshAndDeltas(const std::vector<MeshVertex>& baseVertices,
                                 const std::vector<uint32_t>& indices,
                                 const std::vector<MorphDeltaVertex>& deltas,
                                 uint32_t activeTargetCount);

    /**
     * @brief Calcula los deltas de posición y normal a partir de poses objetivo.
     * @param baseVertices Vértices de la pose base.
     * @param targetPoses Arreglo de punteros a vectores de vértices de cada pose objetivo.
     * @param targetCount Número de poses objetivo.
     * @param outDeltas Vector de salida con los deltas calculados.
     * @return true si el cálculo fue válido.
     */
    static bool BuildMorphDeltasFromPoses(const std::vector<MeshVertex>& baseVertices,
                                          const std::vector<MeshVertex>* const* targetPoses,
                                          uint32_t targetCount,
                                          std::vector<MorphDeltaVertex>& outDeltas);

    /// Libera los recursos GPU de la malla base y del búfer de deltas.
    void Destroy() noexcept;

    /**
     * @brief Establece el peso de mezcla de un morph target individual.
     * @param targetIndex Índice del target (0..MAX_MORPH_TARGETS-1).
     * @param weight Peso de mezcla.
     */
    void SetWeight(uint32_t targetIndex, float weight) noexcept;

    /**
     * @brief Establece los pesos de mezcla de los 4 morph targets simultáneamente.
     * @param w0 Peso del target 0.
     * @param w1 Peso del target 1.
     * @param w2 Peso del target 2.
     * @param w3 Peso del target 3.
     */
    void SetWeights(float w0, float w1, float w2, float w3) noexcept;

    /** @brief Devuelve el arreglo de pesos actuales. @return Puntero constante a los 4 pesos. */
    [[nodiscard]] const float* GetWeights() const noexcept { return m_weights; }
    /** @brief Devuelve la cantidad de morph targets activos. @return Número de targets. */
    [[nodiscard]] uint32_t GetTargetCount() const noexcept { return m_targetCount; }

    /** @brief Indica si tanto la malla base como el búfer de deltas están cargados. @return true si está lista. */
    [[nodiscard]] bool IsLoaded() const noexcept { return m_baseMesh.IsLoaded() && m_hasDeltas; }
    /** @brief Devuelve la malla base de solo lectura. @return Referencia constante a StaticMesh. */
    [[nodiscard]] const StaticMesh& GetBaseMesh() const noexcept { return m_baseMesh; }
    /** @brief Devuelve la malla base mutable. @return Referencia a StaticMesh. */
    [[nodiscard]] StaticMesh& GetBaseMesh() noexcept { return m_baseMesh; }

    /** @brief Devuelve el VBO de deltas de morph targets. @return Puntero a GX2RBuffer o nullptr. */
    [[nodiscard]] GX2RBuffer* GetDeltaVBO() noexcept { return m_hasDeltas ? &m_deltaVbo : nullptr; }
    /** @brief Devuelve el VBO de deltas de solo lectura. @return Puntero constante a GX2RBuffer o nullptr. */
    [[nodiscard]] const GX2RBuffer* GetDeltaVBO() const noexcept { return m_hasDeltas ? &m_deltaVbo : nullptr; }

private:
    bool UploadDeltaBuffer(const MorphDeltaVertex* deltas, uint32_t vertexCount);

    StaticMesh m_baseMesh{};
    GX2RBuffer m_deltaVbo{};
    float m_weights[MAX_MORPH_TARGETS]{0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t m_targetCount{0u};
    bool m_hasDeltas{false};
};

} // namespace Neleo
