#include "Graphics/Mesh/MorphTargetMesh.hpp"
#include <algorithm>
#include <cstring>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/mem.h>
#include <gx2r/buffer.h>
#else
#include "Graphics/GL/GLFunctions.hpp"
#endif

namespace Neleo {

MorphTargetMesh::MorphTargetMesh(MorphTargetMesh&& other) noexcept
    : m_baseMesh(std::move(other.m_baseMesh)),
      m_deltaVbo(other.m_deltaVbo),
      m_targetCount(other.m_targetCount),
      m_hasDeltas(other.m_hasDeltas) {
    for (uint32_t i = 0u; i < MAX_MORPH_TARGETS; ++i) {
        m_weights[i] = other.m_weights[i];
        other.m_weights[i] = 0.0f;
    }
    std::memset(&other.m_deltaVbo, 0, sizeof(other.m_deltaVbo));
    other.m_targetCount = 0u;
    other.m_hasDeltas = false;
}

MorphTargetMesh& MorphTargetMesh::operator=(MorphTargetMesh&& other) noexcept {
    if (this != &other) {
        Destroy();
        m_baseMesh = std::move(other.m_baseMesh);
        m_deltaVbo = other.m_deltaVbo;
        m_targetCount = other.m_targetCount;
        m_hasDeltas = other.m_hasDeltas;
        for (uint32_t i = 0u; i < MAX_MORPH_TARGETS; ++i) {
            m_weights[i] = other.m_weights[i];
            other.m_weights[i] = 0.0f;
        }
        std::memset(&other.m_deltaVbo, 0, sizeof(other.m_deltaVbo));
        other.m_targetCount = 0u;
        other.m_hasDeltas = false;
    }
    return *this;
}

bool MorphTargetMesh::BuildMorphDeltasFromPoses(const std::vector<MeshVertex>& baseVertices,
                                                const std::vector<MeshVertex>* const* targetPoses,
                                                uint32_t targetCount,
                                                std::vector<MorphDeltaVertex>& outDeltas) {
    if (baseVertices.empty()) {
        outDeltas.clear();
        return false;
    }
    const uint32_t vCount = static_cast<uint32_t>(baseVertices.size());
    const uint32_t active = std::min<uint32_t>(targetCount, MAX_MORPH_TARGETS);
    outDeltas.assign(vCount, MorphDeltaVertex{});

    for (uint32_t t = 0u; t < active; ++t) {
        const auto* pose = (targetPoses != nullptr) ? targetPoses[t] : nullptr;
        if (pose == nullptr || pose->size() != vCount) {
            outDeltas.clear();
            return false;
        }
        for (uint32_t v = 0u; v < vCount; ++v) {
            const MeshVertex& baseV = baseVertices[v];
            const MeshVertex& poseV = (*pose)[v];
            for (uint32_t c = 0u; c < 3u; ++c) {
                outDeltas[v].deltaPos[t][c]    = poseV.pos[c] - baseV.pos[c];
                outDeltas[v].deltaNormal[t][c] = poseV.normal[c] - baseV.normal[c];
            }
        }
    }
    return true;
}

bool MorphTargetMesh::CreateFromMeshAndDeltas(const std::vector<MeshVertex>& baseVertices,
                                              const std::vector<uint32_t>& indices,
                                              const std::vector<MorphDeltaVertex>& deltas,
                                              uint32_t activeTargetCount) {
    Destroy();
    if (baseVertices.empty() || indices.empty() || deltas.size() != baseVertices.size()) {
        return false;
    }
    if (!m_baseMesh.CreateFromVertices(baseVertices, indices)) {
        return false;
    }
    if (!UploadDeltaBuffer(deltas.data(), static_cast<uint32_t>(deltas.size()))) {
        Destroy();
        return false;
    }
    m_targetCount = std::min<uint32_t>(activeTargetCount, MAX_MORPH_TARGETS);
    for (float& w : m_weights) {
        w = 0.0f;
    }
    m_hasDeltas = true;
    return true;
}

bool MorphTargetMesh::UploadDeltaBuffer(const MorphDeltaVertex* deltas, uint32_t vertexCount) {
    if (!deltas || vertexCount == 0u) {
        return false;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    std::memset(&m_deltaVbo, 0, sizeof(m_deltaVbo));
    m_deltaVbo.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER |
        GX2R_RESOURCE_USAGE_CPU_WRITE |
        GX2R_RESOURCE_USAGE_GPU_READ
    );
    m_deltaVbo.elemSize  = sizeof(MorphDeltaVertex);
    m_deltaVbo.elemCount = vertexCount;
    if (!GX2RCreateBuffer(&m_deltaVbo)) {
        std::memset(&m_deltaVbo, 0, sizeof(m_deltaVbo));
        return false;
    }
    void* dst = GX2RLockBufferEx(&m_deltaVbo, GX2R_RESOURCE_BIND_NONE);
    if (!dst) {
        GX2RDestroyBufferEx(&m_deltaVbo, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_deltaVbo, 0, sizeof(m_deltaVbo));
        return false;
    }
    const uint32_t totalBytes = vertexCount * static_cast<uint32_t>(sizeof(MorphDeltaVertex));
    std::memcpy(dst, deltas, totalBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, dst, totalBytes);
    GX2RUnlockBufferEx(&m_deltaVbo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);
    return true;
#else
    std::memset(&m_deltaVbo, 0, sizeof(m_deltaVbo));
    m_deltaVbo.elemSize  = sizeof(MorphDeltaVertex);
    m_deltaVbo.elemCount = vertexCount;
    if (Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        if (!gl.GenBuffers || !gl.BindBuffer || !gl.BufferData) {
            return false;
        }
        Graphics::GL::GLuint bufId = 0u;
        gl.GenBuffers(1, &bufId);
        if (bufId == 0u) {
            return false;
        }
        const Graphics::GL::GLsizeiptr totalBytes =
            static_cast<Graphics::GL::GLsizeiptr>(static_cast<size_t>(vertexCount) * sizeof(MorphDeltaVertex));
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, bufId);
        gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL, totalBytes, deltas, Graphics::GL::GL_STATIC_DRAW_VAL);
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
        m_deltaVbo.glBufferId = bufId;
    }
    return true;
#endif
}

void MorphTargetMesh::Destroy() noexcept {
    if (m_hasDeltas) {
#if defined(__WIIU__) || defined(__wiiu__)
        GX2RDestroyBufferEx(&m_deltaVbo, GX2R_RESOURCE_BIND_NONE);
#else
        if (Graphics::GL::IsLoaded()) {
            const auto& gl = Graphics::GL::GetFunctions();
            if (gl.DeleteBuffers && m_deltaVbo.glBufferId != 0u) {
                const Graphics::GL::GLuint id = m_deltaVbo.glBufferId;
                gl.DeleteBuffers(1, &id);
            }
        }
#endif
        std::memset(&m_deltaVbo, 0, sizeof(m_deltaVbo));
        m_hasDeltas = false;
    }
    m_baseMesh.Destroy();
    m_targetCount = 0u;
    for (float& w : m_weights) {
        w = 0.0f;
    }
}

void MorphTargetMesh::SetWeight(uint32_t targetIndex, float weight) noexcept {
    if (targetIndex < MAX_MORPH_TARGETS) {
        m_weights[targetIndex] = std::clamp(weight, 0.0f, 1.0f);
    }
}

void MorphTargetMesh::SetWeights(float w0, float w1, float w2, float w3) noexcept {
    m_weights[0] = std::clamp(w0, 0.0f, 1.0f);
    m_weights[1] = std::clamp(w1, 0.0f, 1.0f);
    m_weights[2] = std::clamp(w2, 0.0f, 1.0f);
    m_weights[3] = std::clamp(w3, 0.0f, 1.0f);
}

} // namespace Neleo
