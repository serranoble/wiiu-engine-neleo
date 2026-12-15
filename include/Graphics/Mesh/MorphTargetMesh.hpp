#pragma once

/**
 * @file MorphTargetMesh.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de MorphTargetMesh.
 */

#include "Graphics/Mesh/StaticMesh.hpp"
#include <cstdint>
#include <vector>

namespace Neleo {

constexpr uint32_t MAX_MORPH_TARGETS = 4u;

/**
 * @brief [RTR4 Ola 4 - Cap. 4.5] Stream secundario de deltas para Morph Targets GPU (0..3).
 * 96 bytes exactos (múltiplo de línea de caché L1D 32B):
 *   - offset  0..47: aMorphPos0..3   (vec3 x 4, atributos 4..7)
 *   - offset 48..95: aMorphNorm0..3  (vec3 x 4, atributos 8..11)
 */
#pragma pack(push, 4)
struct MorphDeltaVertex {
    float deltaPos[MAX_MORPH_TARGETS][3];
    float deltaNormal[MAX_MORPH_TARGETS][3];
};
#pragma pack(pop)

static_assert(sizeof(MorphDeltaVertex) == 96u, "MorphDeltaVertex debe tener exactamente 96 bytes");

/**
 * @brief [RTR4 Ola 4 - Cap. 4.5] Malla con Blend Shapes / Morph Targets evaluados en Vertex Shader.
 *        Combina una StaticMesh base (stream 0, MeshVertex 48B) con un GX2RBuffer/VBO secundario
 *        de deltas de posición y normal por vértice (stream 1, MorphDeltaVertex 96B), Zero-Alloc en frame.
 */
class MorphTargetMesh {
public:
    MorphTargetMesh() noexcept = default;
    ~MorphTargetMesh() { Destroy(); }

    MorphTargetMesh(const MorphTargetMesh&) = delete;
    MorphTargetMesh& operator=(const MorphTargetMesh&) = delete;

    MorphTargetMesh(MorphTargetMesh&& other) noexcept;
    MorphTargetMesh& operator=(MorphTargetMesh&& other) noexcept;

    bool CreateFromMeshAndDeltas(const std::vector<MeshVertex>& baseVertices,
                                 const std::vector<uint32_t>& indices,
                                 const std::vector<MorphDeltaVertex>& deltas,
                                 uint32_t activeTargetCount);

    static bool BuildMorphDeltasFromPoses(const std::vector<MeshVertex>& baseVertices,
                                          const std::vector<MeshVertex>* const* targetPoses,
                                          uint32_t targetCount,
                                          std::vector<MorphDeltaVertex>& outDeltas);

    void Destroy() noexcept;

    void SetWeight(uint32_t targetIndex, float weight) noexcept;
    void SetWeights(float w0, float w1, float w2, float w3) noexcept;
    [[nodiscard]] const float* GetWeights() const noexcept { return m_weights; }
    [[nodiscard]] uint32_t GetTargetCount() const noexcept { return m_targetCount; }

    [[nodiscard]] bool IsLoaded() const noexcept { return m_baseMesh.IsLoaded() && m_hasDeltas; }
    [[nodiscard]] const StaticMesh& GetBaseMesh() const noexcept { return m_baseMesh; }
    [[nodiscard]] StaticMesh& GetBaseMesh() noexcept { return m_baseMesh; }

    [[nodiscard]] GX2RBuffer* GetDeltaVBO() noexcept { return m_hasDeltas ? &m_deltaVbo : nullptr; }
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
