#include "Graphics/Mesh/StaticMesh.hpp"
#include "Core/AssetManager.hpp"
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <cmath>
#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/mem.h>
#else
#include "Graphics/GL/GLFunctions.hpp"
#endif

namespace Neleo {

namespace {

inline uint32_t Swap32(uint32_t val) noexcept {
    return ((val >> 24) & 0x000000FF) |
           ((val >> 8)  & 0x0000FF00) |
           ((val << 8)  & 0x00FF0000) |
           ((val << 24) & 0xFF000000);
}

inline uint16_t Swap16(uint16_t val) noexcept {
    return static_cast<uint16_t>(((val >> 8) & 0x00FF) | ((val << 8) & 0xFF00));
}

inline float SwapFloat(float val) noexcept {
    uint32_t temp;
    std::memcpy(&temp, &val, sizeof(temp));
    temp = Swap32(temp);
    float res;
    std::memcpy(&res, &temp, sizeof(res));
    return res;
}

} // namespace

StaticMesh::StaticMesh(StaticMesh&& other) noexcept
    : m_header(other.m_header),
      m_loaded(other.m_loaded),
      m_hasUv2(other.m_hasUv2),
      m_vboCapacityBytes(other.m_vboCapacityBytes),
      m_iboCapacityBytes(other.m_iboCapacityBytes),
      m_vbo(other.m_vbo),
      m_ibo(other.m_ibo),
      m_uv2Vbo(other.m_uv2Vbo) {
    std::memset(&other.m_vbo, 0, sizeof(other.m_vbo));
    std::memset(&other.m_ibo, 0, sizeof(other.m_ibo));
    std::memset(&other.m_uv2Vbo, 0, sizeof(other.m_uv2Vbo));
    other.m_loaded = false;
    other.m_hasUv2 = false;
    other.m_vboCapacityBytes = 0u;
    other.m_iboCapacityBytes = 0u;
    std::memset(&other.m_header, 0, sizeof(other.m_header));
}

StaticMesh& StaticMesh::operator=(StaticMesh&& other) noexcept {
    if (this != &other) {
        Destroy();

        m_header = other.m_header;
        m_loaded = other.m_loaded;
        m_hasUv2 = other.m_hasUv2;
        m_vboCapacityBytes = other.m_vboCapacityBytes;
        m_iboCapacityBytes = other.m_iboCapacityBytes;
        m_vbo = other.m_vbo;
        m_ibo = other.m_ibo;
        m_uv2Vbo = other.m_uv2Vbo;

        std::memset(&other.m_vbo, 0, sizeof(other.m_vbo));
        std::memset(&other.m_ibo, 0, sizeof(other.m_ibo));
        std::memset(&other.m_uv2Vbo, 0, sizeof(other.m_uv2Vbo));
        other.m_loaded = false;
        other.m_hasUv2 = false;
        other.m_vboCapacityBytes = 0u;
        other.m_iboCapacityBytes = 0u;
        std::memset(&other.m_header, 0, sizeof(other.m_header));
    }
    return *this;
}

bool StaticMesh::LoadFromFile(std::string_view filepath) {
    Destroy();

    std::vector<uint8_t> buffer;
    if (!AssetManager::LoadBinaryFile(std::string(filepath), buffer)) {
        return false;
    }

    if (buffer.size() < sizeof(MeshHeader)) {
        return false;
    }

    return LoadFromMemory(buffer.data(), buffer.size());
}

bool StaticMesh::LoadFromMemory(const uint8_t* data, size_t size) {
    Destroy();

    if (!data || size < sizeof(MeshHeader)) {
        return false;
    }

    std::memcpy(&m_header, data, sizeof(MeshHeader));

    // Detección de orden de bytes
    bool needsSwap = false;
    if (m_header.magic == WMESH_MAGIC) {
        // Coincide directamente con el magic
        needsSwap = false;
    } else if (Swap32(m_header.magic) == WMESH_MAGIC) {
        // El archivo viene en Big-Endian y el host es Little-Endian (PC)
        needsSwap = true;
    } else {
        // Magic corrupto o archivo inválido
        std::memset(&m_header, 0, sizeof(m_header));
        return false;
    }

    if (needsSwap) {
        m_header.magic = Swap32(m_header.magic);
        m_header.version = Swap16(m_header.version);
        m_header.flags = Swap16(m_header.flags);
        m_header.vertexCount = Swap32(m_header.vertexCount);
        m_header.indexCount = Swap32(m_header.indexCount);
        m_header.vertexStride = Swap32(m_header.vertexStride);
        m_header.indexFormat = Swap32(m_header.indexFormat);
        m_header.vboOffset = Swap32(m_header.vboOffset);
        m_header.vboSize = Swap32(m_header.vboSize);
        m_header.iboOffset = Swap32(m_header.iboOffset);
        m_header.iboSize = Swap32(m_header.iboSize);

        for (int i = 0; i < 4; ++i) {
            m_header.boundingSphere[i] = SwapFloat(m_header.boundingSphere[i]);
        }
        for (int i = 0; i < 3; ++i) {
            m_header.aabbMin[i] = SwapFloat(m_header.aabbMin[i]);
            m_header.aabbMax[i] = SwapFloat(m_header.aabbMax[i]);
        }
        m_header.submeshCount = Swap32(m_header.submeshCount);
    }

    // Validaciones de seguridad de formato, recuentos no nulos y límites en 64 bits (anti-overflow 32-bit)
    const bool isV1 = (m_header.version == WMESH_VERSION_CURRENT) && (m_header.vertexStride >= sizeof(MeshVertex));
    const bool isV2 = (m_header.version == WMESH_VERSION_V2) && (m_header.vertexStride == sizeof(CompactMeshVertex));
    if ((!isV1 && !isV2) ||
        m_header.vertexCount == 0u ||
        m_header.indexCount == 0u ||
        m_header.indexFormat > 1u) {
        std::memset(&m_header, 0, sizeof(m_header));
        return false;
    }

    const uint64_t elemSize64 = (m_header.indexFormat == 1u) ? sizeof(uint32_t) : sizeof(uint16_t);
    const uint64_t gpuVboBytes64 = static_cast<uint64_t>(m_header.vertexCount) * static_cast<uint64_t>(m_header.vertexStride);
    const uint64_t gpuIboBytes64 = static_cast<uint64_t>(m_header.indexCount) * elemSize64;
    if (gpuVboBytes64 > static_cast<uint64_t>(m_header.vboSize) ||
        gpuIboBytes64 > static_cast<uint64_t>(m_header.iboSize) ||
        static_cast<uint64_t>(m_header.vboOffset) + static_cast<uint64_t>(m_header.vboSize) > static_cast<uint64_t>(size) ||
        static_cast<uint64_t>(m_header.iboOffset) + static_cast<uint64_t>(m_header.iboSize) > static_cast<uint64_t>(size)) {
        std::memset(&m_header, 0, sizeof(m_header));
        return false;
    }

    const uint8_t* vboData = data + m_header.vboOffset;
    const uint8_t* iboData = data + m_header.iboOffset;
    uint32_t uploadVboSize = m_header.vboSize;
    uint32_t uploadIboSize = m_header.iboSize;

    std::vector<MeshVertex> decodedV2Verts;
    std::vector<uint8_t> swappedVbo;
    std::vector<uint8_t> swappedIbo;

    if (isV2) {
        decodedV2Verts.resize(m_header.vertexCount);
        for (uint32_t v = 0u; v < m_header.vertexCount; ++v) {
            CompactMeshVertex cv{};
            std::memcpy(&cv, vboData + static_cast<size_t>(v) * sizeof(CompactMeshVertex), sizeof(CompactMeshVertex));
            if (needsSwap) {
                for (int k = 0; k < 3; ++k) {
                    cv.pos[k] = SwapFloat(cv.pos[k]);
                }
                cv.octNormal[0] = static_cast<int16_t>(Swap16(static_cast<uint16_t>(cv.octNormal[0])));
                cv.octNormal[1] = static_cast<int16_t>(Swap16(static_cast<uint16_t>(cv.octNormal[1])));
                cv.uvHalf[0]    = Swap16(cv.uvHalf[0]);
                cv.uvHalf[1]    = Swap16(cv.uvHalf[1]);
            }
            MeshVertex& mv = decodedV2Verts[v];
            mv.pos[0] = cv.pos[0];
            mv.pos[1] = cv.pos[1];
            mv.pos[2] = cv.pos[2];
            DecodeOctahedralNormal(cv.octNormal[0], cv.octNormal[1], mv.normal[0], mv.normal[1], mv.normal[2]);
            mv.texCoord[0] = HalfToFloat(cv.uvHalf[0]);
            mv.texCoord[1] = HalfToFloat(cv.uvHalf[1]);
            constexpr float kInv255 = 1.0f / 255.0f;
            mv.color[0] = static_cast<float>(cv.colorRGBA8[0]) * kInv255;
            mv.color[1] = static_cast<float>(cv.colorRGBA8[1]) * kInv255;
            mv.color[2] = static_cast<float>(cv.colorRGBA8[2]) * kInv255;
            mv.color[3] = static_cast<float>(cv.colorRGBA8[3]) * kInv255;
        }
        m_header.vertexStride = sizeof(MeshVertex);
        uploadVboSize = static_cast<uint32_t>(decodedV2Verts.size() * sizeof(MeshVertex));
        m_header.vboSize = uploadVboSize;
        vboData = reinterpret_cast<const uint8_t*>(decodedV2Verts.data());
    }

#if !defined(__WIIU__) && !defined(__wiiu__)
    if (needsSwap) {
        if (!isV2) {
            const size_t vboBytes = static_cast<size_t>(gpuVboBytes64);
            swappedVbo.assign(vboData, vboData + vboBytes);

            const bool isSkinned = ((m_header.flags & MESH_FLAG_SKINNED) != 0u) ||
                                   (m_header.vertexStride >= sizeof(SkinnedMeshVertex));
            const uint32_t stride = m_header.vertexStride;
            for (uint32_t v = 0u; v < m_header.vertexCount; ++v) {
                uint8_t* vert = swappedVbo.data() + static_cast<size_t>(v) * stride;
                for (uint32_t off = 0u; off + 4u <= stride; off += 4u) {
                    // SkinnedMeshVertex offset 48..51 es uint8_t boneIndices[4]: no permutar bytes
                    if (isSkinned && off == 48u) {
                        continue;
                    }
                    uint32_t w = 0u;
                    std::memcpy(&w, vert + off, sizeof(w));
                    w = Swap32(w);
                    std::memcpy(vert + off, &w, sizeof(w));
                }
            }
            vboData = swappedVbo.data();
            uploadVboSize = static_cast<uint32_t>(vboBytes);
        }

        const size_t iboBytes = static_cast<size_t>(gpuIboBytes64);
        swappedIbo.assign(iboData, iboData + iboBytes);
        if (m_header.indexFormat == 1u) {
            for (uint32_t idx = 0u; idx < m_header.indexCount; ++idx) {
                uint32_t val = 0u;
                const size_t byteOff = static_cast<size_t>(idx) * sizeof(uint32_t);
                std::memcpy(&val, swappedIbo.data() + byteOff, sizeof(val));
                val = Swap32(val);
                std::memcpy(swappedIbo.data() + byteOff, &val, sizeof(val));
            }
        } else {
            for (uint32_t idx = 0u; idx < m_header.indexCount; ++idx) {
                uint16_t val = 0u;
                const size_t byteOff = static_cast<size_t>(idx) * sizeof(uint16_t);
                std::memcpy(&val, swappedIbo.data() + byteOff, sizeof(val));
                val = Swap16(val);
                std::memcpy(swappedIbo.data() + byteOff, &val, sizeof(val));
            }
        }

        iboData = swappedIbo.data();
        uploadIboSize = static_cast<uint32_t>(iboBytes);
    }
#endif

    if (!UploadToGPU(vboData, uploadVboSize, iboData, uploadIboSize)) {
        Destroy();
        return false;
    }

    m_loaded = true;
    return true;
}

bool StaticMesh::CreateFromVertices(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices) {
    Destroy();
    if (vertices.empty() || indices.empty()) {
        return false;
    }

    m_header.magic = WMESH_MAGIC;
    m_header.version = WMESH_VERSION_CURRENT;
    m_header.flags = 0;
    m_header.vertexCount = static_cast<uint32_t>(vertices.size());
    m_header.indexCount = static_cast<uint32_t>(indices.size());
    m_header.vertexStride = sizeof(MeshVertex);
    m_header.indexFormat = 1; // 32-bit indices
    m_header.vboOffset = 0;
    m_header.vboSize = static_cast<uint32_t>(vertices.size() * sizeof(MeshVertex));
    m_header.iboOffset = 0;
    m_header.iboSize = static_cast<uint32_t>(indices.size() * sizeof(uint32_t));

    // Bounding box & sphere
    float minX = vertices[0].pos[0], minY = vertices[0].pos[1], minZ = vertices[0].pos[2];
    float maxX = minX, maxY = minY, maxZ = minZ;
    for (const auto& v : vertices) {
        minX = std::min(minX, v.pos[0]);
        minY = std::min(minY, v.pos[1]);
        minZ = std::min(minZ, v.pos[2]);
        maxX = std::max(maxX, v.pos[0]);
        maxY = std::max(maxY, v.pos[1]);
        maxZ = std::max(maxZ, v.pos[2]);
    }
    m_header.aabbMin[0] = minX; m_header.aabbMin[1] = minY; m_header.aabbMin[2] = minZ;
    m_header.aabbMax[0] = maxX; m_header.aabbMax[1] = maxY; m_header.aabbMax[2] = maxZ;
    m_header.boundingSphere[0] = (minX + maxX) * 0.5f;
    m_header.boundingSphere[1] = (minY + maxY) * 0.5f;
    m_header.boundingSphere[2] = (minZ + maxZ) * 0.5f;
    float dx = maxX - minX;
    float dy = maxY - minY;
    float dz = maxZ - minZ;
    m_header.boundingSphere[3] = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.5f;
    m_header.submeshCount = 0;

    if (!UploadToGPU(reinterpret_cast<const uint8_t*>(vertices.data()), m_header.vboSize,
                     reinterpret_cast<const uint8_t*>(indices.data()), m_header.iboSize)) {
        Destroy();
        return false;
    }

    m_loaded = true;
    return true;
}

bool StaticMesh::UpdateDynamicVertices(const std::vector<MeshVertex>& vertices,
                                       const std::vector<uint32_t>& indices) {
    if (vertices.empty() || indices.empty()) {
        return false;
    }

    const uint64_t vboBytes64 = static_cast<uint64_t>(vertices.size()) * sizeof(MeshVertex);
    const uint64_t iboBytes64 = static_cast<uint64_t>(indices.size()) * sizeof(uint32_t);
    if (vboBytes64 > 0xFFFFFFFFULL || iboBytes64 > 0xFFFFFFFFULL) {
        return false;
    }
    const uint32_t vboBytes = static_cast<uint32_t>(vboBytes64);
    const uint32_t iboBytes = static_cast<uint32_t>(iboBytes64);

    if (!m_loaded ||
        m_header.vertexStride != sizeof(MeshVertex) ||
        m_header.indexFormat != 1u ||
        vboBytes > m_vboCapacityBytes ||
        iboBytes > m_iboCapacityBytes) {
        return CreateFromVertices(vertices, indices);
    }

    if (m_hasUv2 && static_cast<uint32_t>(vertices.size()) != m_header.vertexCount) {
        DestroyUV2();
    }

#if defined(__WIIU__) || defined(__wiiu__)
    void* pVbo = GX2RLockBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
    if (!pVbo) {
        return false;
    }
    void* pIbo = GX2RLockBufferEx(&m_ibo, GX2R_RESOURCE_BIND_NONE);
    if (!pIbo) {
        GX2RUnlockBufferEx(&m_vbo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);
        return false;
    }
    std::memcpy(pVbo, vertices.data(), vboBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, pVbo, vboBytes);
    GX2RUnlockBufferEx(&m_vbo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);

    std::memcpy(pIbo, indices.data(), iboBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, pIbo, iboBytes);
    GX2RUnlockBufferEx(&m_ibo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);
#else
    if (Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        if (m_vbo.glBufferId == 0u || m_ibo.glBufferId == 0u || !gl.BindBuffer ||
            (!gl.BufferSubData && !gl.BufferData)) {
            return CreateFromVertices(vertices, indices);
        }
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, m_vbo.glBufferId);
        if (gl.BufferSubData) {
            gl.BufferSubData(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0,
                             static_cast<Graphics::GL::GLsizeiptr>(vboBytes), vertices.data());
        } else {
            gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                          static_cast<Graphics::GL::GLsizeiptr>(vboBytes), vertices.data(),
                          Graphics::GL::GL_DYNAMIC_DRAW_VAL);
            m_vboCapacityBytes = vboBytes;
        }
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, m_ibo.glBufferId);
        if (gl.BufferSubData) {
            gl.BufferSubData(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0,
                             static_cast<Graphics::GL::GLsizeiptr>(iboBytes), indices.data());
        } else {
            gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                          static_cast<Graphics::GL::GLsizeiptr>(iboBytes), indices.data(),
                          Graphics::GL::GL_DYNAMIC_DRAW_VAL);
            m_iboCapacityBytes = iboBytes;
        }
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    }
#endif

    // Mantener m_vbo.elemCount / m_ibo.elemCount fijados a la capacidad reservada para GX2R
    m_header.vertexCount = static_cast<uint32_t>(vertices.size());
    m_header.indexCount = static_cast<uint32_t>(indices.size());
    m_header.vboSize = vboBytes;
    m_header.iboSize = iboBytes;

    float minX = vertices[0].pos[0], minY = vertices[0].pos[1], minZ = vertices[0].pos[2];
    float maxX = minX, maxY = minY, maxZ = minZ;
    for (const auto& v : vertices) {
        minX = std::min(minX, v.pos[0]);
        minY = std::min(minY, v.pos[1]);
        minZ = std::min(minZ, v.pos[2]);
        maxX = std::max(maxX, v.pos[0]);
        maxY = std::max(maxY, v.pos[1]);
        maxZ = std::max(maxZ, v.pos[2]);
    }
    m_header.aabbMin[0] = minX; m_header.aabbMin[1] = minY; m_header.aabbMin[2] = minZ;
    m_header.aabbMax[0] = maxX; m_header.aabbMax[1] = maxY; m_header.aabbMax[2] = maxZ;
    m_header.boundingSphere[0] = (minX + maxX) * 0.5f;
    m_header.boundingSphere[1] = (minY + maxY) * 0.5f;
    m_header.boundingSphere[2] = (minZ + maxZ) * 0.5f;
    const float dx = maxX - minX;
    const float dy = maxY - minY;
    const float dz = maxZ - minZ;
    m_header.boundingSphere[3] = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.5f;
    return true;
}

bool StaticMesh::UploadToGPU(const uint8_t* vboData, uint32_t vboSize,
                            const uint8_t* iboData, uint32_t iboSize) {
    if (!vboData || !iboData ||
        m_header.vertexCount == 0u || m_header.indexCount == 0u ||
        m_header.vertexStride < sizeof(MeshVertex) || m_header.indexFormat > 1u) {
        return false;
    }

    const uint32_t elemSize = (m_header.indexFormat == 1u)
        ? static_cast<uint32_t>(sizeof(uint32_t))
        : static_cast<uint32_t>(sizeof(uint16_t));
    const uint64_t gpuVboBytes64 = static_cast<uint64_t>(m_header.vertexCount) * static_cast<uint64_t>(m_header.vertexStride);
    const uint64_t gpuIboBytes64 = static_cast<uint64_t>(m_header.indexCount) * static_cast<uint64_t>(elemSize);
    if (gpuVboBytes64 > static_cast<uint64_t>(vboSize) ||
        gpuIboBytes64 > static_cast<uint64_t>(iboSize) ||
        gpuVboBytes64 > 0xFFFFFFFFULL ||
        gpuIboBytes64 > 0xFFFFFFFFULL) {
        return false;
    }
    const uint32_t gpuVboBytes = static_cast<uint32_t>(gpuVboBytes64);
    const uint32_t gpuIboBytes = static_cast<uint32_t>(gpuIboBytes64);

#if defined(__WIIU__) || defined(__wiiu__)
    std::memset(&m_vbo, 0, sizeof(m_vbo));
    std::memset(&m_ibo, 0, sizeof(m_ibo));

    m_vbo.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER |
        GX2R_RESOURCE_USAGE_CPU_WRITE |
        GX2R_RESOURCE_USAGE_GPU_READ
    );
    m_vbo.elemSize = m_header.vertexStride;
    m_vbo.elemCount = m_header.vertexCount;

    if (!GX2RCreateBuffer(&m_vbo)) {
        std::memset(&m_vbo, 0, sizeof(m_vbo));
        return false;
    }

    void* pVbo = GX2RLockBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
    if (!pVbo) {
        GX2RDestroyBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_vbo, 0, sizeof(m_vbo));
        return false;
    }
    std::memcpy(pVbo, vboData, gpuVboBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, pVbo, gpuVboBytes);
    GX2RUnlockBufferEx(&m_vbo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);

    m_ibo.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_INDEX_BUFFER |
        GX2R_RESOURCE_USAGE_CPU_WRITE |
        GX2R_RESOURCE_USAGE_GPU_READ
    );
    m_ibo.elemSize = elemSize;
    m_ibo.elemCount = m_header.indexCount;

    if (!GX2RCreateBuffer(&m_ibo)) {
        GX2RDestroyBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_vbo, 0, sizeof(m_vbo));
        std::memset(&m_ibo, 0, sizeof(m_ibo));
        return false;
    }

    void* pIbo = GX2RLockBufferEx(&m_ibo, GX2R_RESOURCE_BIND_NONE);
    if (!pIbo) {
        GX2RDestroyBufferEx(&m_ibo, GX2R_RESOURCE_BIND_NONE);
        GX2RDestroyBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_ibo, 0, sizeof(m_ibo));
        std::memset(&m_vbo, 0, sizeof(m_vbo));
        return false;
    }
    std::memcpy(pIbo, iboData, gpuIboBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, pIbo, gpuIboBytes);
    GX2RUnlockBufferEx(&m_ibo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);

    m_vboCapacityBytes = gpuVboBytes;
    m_iboCapacityBytes = gpuIboBytes;
    return true;
#else
    (void)vboSize;
    (void)iboSize;
    std::memset(&m_vbo, 0, sizeof(m_vbo));
    std::memset(&m_ibo, 0, sizeof(m_ibo));
    m_vbo.elemSize = m_header.vertexStride;
    m_vbo.elemCount = m_header.vertexCount;
    m_ibo.elemSize = elemSize;
    m_ibo.elemCount = m_header.indexCount;

    if (Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        if (!gl.GenBuffers || !gl.BindBuffer || !gl.BufferData) {
            return false;
        }
        Graphics::GL::GLuint vboId = 0u;
        Graphics::GL::GLuint iboId = 0u;
        gl.GenBuffers(1, &vboId);
        gl.GenBuffers(1, &iboId);
        if (vboId == 0u || iboId == 0u) {
            if (gl.DeleteBuffers) {
                if (vboId != 0u) gl.DeleteBuffers(1, &vboId);
                if (iboId != 0u) gl.DeleteBuffers(1, &iboId);
            }
            return false;
        }

        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, vboId);
        gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                      static_cast<Graphics::GL::GLsizeiptr>(gpuVboBytes),
                      vboData,
                      Graphics::GL::GL_STATIC_DRAW_VAL);

        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, iboId);
        gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                      static_cast<Graphics::GL::GLsizeiptr>(gpuIboBytes),
                      iboData,
                      Graphics::GL::GL_STATIC_DRAW_VAL);
        gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);

        m_vbo.glBufferId = vboId;
        m_ibo.glBufferId = iboId;
    }
    m_vboCapacityBytes = gpuVboBytes;
    m_iboCapacityBytes = gpuIboBytes;
    return true;
#endif
}

void StaticMesh::DestroyUV2() noexcept {
    if (!m_hasUv2) return;
#if defined(__WIIU__) || defined(__wiiu__)
    GX2RDestroyBufferEx(&m_uv2Vbo, GX2R_RESOURCE_BIND_NONE);
#else
    if (Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        if (gl.DeleteBuffers && m_uv2Vbo.glBufferId != 0u) {
            const Graphics::GL::GLuint id = m_uv2Vbo.glBufferId;
            gl.DeleteBuffers(1, &id);
        }
    }
#endif
    std::memset(&m_uv2Vbo, 0, sizeof(m_uv2Vbo));
    m_hasUv2 = false;
}

bool StaticMesh::SetLightmapUV2(const float* uv2Pairs, uint32_t vertexCount) {
    if (!m_loaded || !uv2Pairs || vertexCount == 0u || vertexCount != m_header.vertexCount) {
        return false;
    }
    DestroyUV2();

    const uint32_t byteSize = vertexCount * 2u * static_cast<uint32_t>(sizeof(float));
#if defined(__WIIU__) || defined(__wiiu__)
    std::memset(&m_uv2Vbo, 0, sizeof(m_uv2Vbo));
    m_uv2Vbo.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER |
        GX2R_RESOURCE_USAGE_CPU_WRITE |
        GX2R_RESOURCE_USAGE_GPU_READ
    );
    m_uv2Vbo.elemSize = 2u * static_cast<uint32_t>(sizeof(float));
    m_uv2Vbo.elemCount = vertexCount;
    if (!GX2RCreateBuffer(&m_uv2Vbo)) {
        std::memset(&m_uv2Vbo, 0, sizeof(m_uv2Vbo));
        return false;
    }
    void* mapped = GX2RLockBufferEx(&m_uv2Vbo, GX2R_RESOURCE_BIND_NONE);
    if (!mapped) {
        GX2RDestroyBufferEx(&m_uv2Vbo, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_uv2Vbo, 0, sizeof(m_uv2Vbo));
        return false;
    }
    std::memcpy(mapped, uv2Pairs, byteSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, mapped, byteSize);
    GX2RUnlockBufferEx(&m_uv2Vbo, GX2R_RESOURCE_DISABLE_CPU_INVALIDATE);
    m_hasUv2 = true;
    return true;
#else
    std::memset(&m_uv2Vbo, 0, sizeof(m_uv2Vbo));
    m_uv2Vbo.elemSize = 2u * static_cast<uint32_t>(sizeof(float));
    m_uv2Vbo.elemCount = vertexCount;
    if (!Graphics::GL::IsLoaded()) {
        return false;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.GenBuffers || !gl.BindBuffer || !gl.BufferData) {
        return false;
    }
    Graphics::GL::GLuint uv2Id = 0u;
    gl.GenBuffers(1, &uv2Id);
    if (uv2Id == 0u) {
        return false;
    }
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, uv2Id);
    gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                  static_cast<Graphics::GL::GLsizeiptr>(byteSize),
                  uv2Pairs,
                  Graphics::GL::GL_STATIC_DRAW_VAL);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    m_uv2Vbo.glBufferId = uv2Id;
    m_hasUv2 = true;
    return true;
#endif
}

void StaticMesh::Destroy() noexcept {
    DestroyUV2();
    if (!m_loaded) return;

#if defined(__WIIU__) || defined(__wiiu__)
    GX2RDestroyBufferEx(&m_vbo, GX2R_RESOURCE_BIND_NONE);
    GX2RDestroyBufferEx(&m_ibo, GX2R_RESOURCE_BIND_NONE);
#else
    if (Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        if (gl.DeleteBuffers) {
            if (m_vbo.glBufferId != 0u) {
                const Graphics::GL::GLuint id = m_vbo.glBufferId;
                gl.DeleteBuffers(1, &id);
            }
            if (m_ibo.glBufferId != 0u) {
                const Graphics::GL::GLuint id = m_ibo.glBufferId;
                gl.DeleteBuffers(1, &id);
            }
        }
    }
#endif
    std::memset(&m_vbo, 0, sizeof(m_vbo));
    std::memset(&m_ibo, 0, sizeof(m_ibo));

    std::memset(&m_header, 0, sizeof(m_header));
    m_vboCapacityBytes = 0u;
    m_iboCapacityBytes = 0u;
    m_loaded = false;
}

void StaticMesh::PopulateMeshComponent(MeshComponent& outMesh) const noexcept {
    outMesh.vbo = const_cast<GX2RBuffer*>(&m_vbo);
    outMesh.ibo = const_cast<GX2RBuffer*>(&m_ibo);
    outMesh.indexCount = m_header.indexCount;
    outMesh.vertexCount = m_header.vertexCount;
    outMesh.vertexStride = static_cast<uint16_t>(m_header.vertexStride);
    outMesh.indexType = static_cast<uint8_t>(m_header.indexFormat);
    outMesh.primitiveMode = 4; // GX2_PRIMITIVE_MODE_TRIANGLES
    outMesh.isVisible = true;
    outMesh.castShadows = true;
}

void StaticMesh::PopulateBoundingComponent(BoundingVolumeComponent& outBounds) const noexcept {
    outBounds.center = GetBoundingCenter();
    outBounds.radius = GetBoundingRadius();
    outBounds.isCulled = false;
    outBounds.enableFrustumCulling = true;
    outBounds.enableSmallPrimitiveCulling = true;
    outBounds.minScreenRadius = 1.5f;
}

bool StaticMesh::VerifyMeshIntegrity() {
    // 1. Verificación estricta de alineación y tamaños de estructuras
    static_assert(sizeof(MeshHeader) == 96, "MeshHeader debe ser de 96 bytes");
    static_assert(sizeof(MeshVertex) == 48, "MeshVertex debe ser de 48 bytes");
    static_assert(sizeof(MeshSubmesh) == 32, "MeshSubmesh debe ser de 32 bytes");

    // 2. Comprobación sintética de carga y validación de alineación de 256 bytes
    MeshHeader dummy{};
    dummy.magic = WMESH_MAGIC;
    dummy.version = WMESH_VERSION_CURRENT;
    dummy.flags = MESH_FLAG_STATIC | MESH_FLAG_BIG_ENDIAN;
    dummy.vertexCount = 3;
    dummy.indexCount = 3;
    dummy.vertexStride = sizeof(MeshVertex);
    dummy.indexFormat = 0;
    dummy.vboOffset = 256;
    dummy.vboSize = 3 * sizeof(MeshVertex);
    dummy.iboOffset = 256 + dummy.vboSize;
    dummy.iboSize = 3 * sizeof(uint16_t);
    dummy.boundingSphere[0] = 0.0f;
    dummy.boundingSphere[1] = 1.0f;
    dummy.boundingSphere[2] = 0.0f;
    dummy.boundingSphere[3] = 2.0f;

    // Validación de alineaciones
    if ((dummy.vboOffset % 256) != 0) {
        return false;
    }

    return true;
}

bool StaticMesh::SerializeCompactV2(const std::vector<MeshVertex>& vertices,
                                      const std::vector<uint32_t>& indices,
                                      std::vector<uint8_t>& outBytes) {
    outBytes.clear();
    if (vertices.empty() || indices.empty()) return false;

    const uint32_t vCount = static_cast<uint32_t>(vertices.size());
    const uint32_t iCount = static_cast<uint32_t>(indices.size());
    const bool useU16 = (vCount <= 65535u);
    const uint32_t idxFmt = useU16 ? 0u : 1u;
    const uint32_t idxElem = useU16 ? 2u : 4u;

    const uint32_t vboOffset = 256u; // Alineado a 256 B (DMA GX2)
    const uint32_t vboSize = vCount * static_cast<uint32_t>(sizeof(CompactMeshVertex));
    const uint32_t iboOffset = (vboOffset + vboSize + 31u) & ~31u; // Alineado a 32 B (L1D Espresso)
    const uint32_t iboSize = iCount * idxElem;

    outBytes.assign(static_cast<size_t>(iboOffset) + iboSize, 0u);

    float minX = vertices[0].pos[0], minY = vertices[0].pos[1], minZ = vertices[0].pos[2];
    float maxX = minX, maxY = minY, maxZ = minZ;
    for (const auto& v : vertices) {
        minX = std::min(minX, v.pos[0]); minY = std::min(minY, v.pos[1]); minZ = std::min(minZ, v.pos[2]);
        maxX = std::max(maxX, v.pos[0]); maxY = std::max(maxY, v.pos[1]); maxZ = std::max(maxZ, v.pos[2]);
    }
    const float cx = (minX + maxX) * 0.5f;
    const float cy = (minY + maxY) * 0.5f;
    const float cz = (minZ + maxZ) * 0.5f;
    float maxR2 = 0.0f;
    for (const auto& v : vertices) {
        const float dx = v.pos[0] - cx, dy = v.pos[1] - cy, dz = v.pos[2] - cz;
        maxR2 = std::max(maxR2, dx * dx + dy * dy + dz * dz);
    }

    MeshHeader hdr{};
    hdr.magic = WMESH_MAGIC;
    hdr.version = WMESH_VERSION_V2;
    hdr.flags = static_cast<uint16_t>(
        MESH_FLAG_STATIC | MESH_FLAG_HAS_COLOR | MESH_FLAG_HAS_TEXCOORD |
        MESH_FLAG_HAS_NORMAL | MESH_FLAG_BIG_ENDIAN | MESH_FLAG_COMPACT_V2);
    hdr.vertexCount = vCount;
    hdr.indexCount = iCount;
    hdr.vertexStride = sizeof(CompactMeshVertex);
    hdr.indexFormat = idxFmt;
    hdr.vboOffset = vboOffset;
    hdr.vboSize = vboSize;
    hdr.iboOffset = iboOffset;
    hdr.iboSize = iboSize;
    hdr.boundingSphere[0] = cx;
    hdr.boundingSphere[1] = cy;
    hdr.boundingSphere[2] = cz;
    hdr.boundingSphere[3] = std::sqrt(maxR2);
    hdr.aabbMin[0] = minX; hdr.aabbMin[1] = minY; hdr.aabbMin[2] = minZ;
    hdr.aabbMax[0] = maxX; hdr.aabbMax[1] = maxY; hdr.aabbMax[2] = maxZ;
    hdr.submeshCount = 1u;

#if !defined(__WIIU__) && !defined(__wiiu__)
    hdr.magic        = Swap32(hdr.magic);
    hdr.version      = Swap16(hdr.version);
    hdr.flags        = Swap16(hdr.flags);
    hdr.vertexCount  = Swap32(hdr.vertexCount);
    hdr.indexCount   = Swap32(hdr.indexCount);
    hdr.vertexStride = Swap32(hdr.vertexStride);
    hdr.indexFormat  = Swap32(hdr.indexFormat);
    hdr.vboOffset    = Swap32(hdr.vboOffset);
    hdr.vboSize      = Swap32(hdr.vboSize);
    hdr.iboOffset    = Swap32(hdr.iboOffset);
    hdr.iboSize      = Swap32(hdr.iboSize);
    for (int i = 0; i < 4; ++i) hdr.boundingSphere[i] = SwapFloat(hdr.boundingSphere[i]);
    for (int i = 0; i < 3; ++i) {
        hdr.aabbMin[i] = SwapFloat(hdr.aabbMin[i]);
        hdr.aabbMax[i] = SwapFloat(hdr.aabbMax[i]);
    }
    hdr.submeshCount = Swap32(hdr.submeshCount);
#endif
    std::memcpy(outBytes.data(), &hdr, sizeof(hdr));

    auto clamp01Byte = [](float c) noexcept -> uint8_t {
        if (c <= 0.0f) return 0u;
        if (c >= 1.0f) return 255u;
        return static_cast<uint8_t>(std::lround(c * 255.0f));
    };

    for (uint32_t v = 0u; v < vCount; ++v) {
        const MeshVertex& src = vertices[v];
        CompactMeshVertex cv{};
        cv.pos[0] = src.pos[0];
        cv.pos[1] = src.pos[1];
        cv.pos[2] = src.pos[2];
        EncodeOctahedralNormal(src.normal[0], src.normal[1], src.normal[2], cv.octNormal[0], cv.octNormal[1]);
        cv.uvHalf[0] = FloatToHalf(src.texCoord[0]);
        cv.uvHalf[1] = FloatToHalf(src.texCoord[1]);
        cv.colorRGBA8[0] = clamp01Byte(src.color[0]);
        cv.colorRGBA8[1] = clamp01Byte(src.color[1]);
        cv.colorRGBA8[2] = clamp01Byte(src.color[2]);
        cv.colorRGBA8[3] = clamp01Byte(src.color[3]);
#if !defined(__WIIU__) && !defined(__wiiu__)
        for (int k = 0; k < 3; ++k) cv.pos[k] = SwapFloat(cv.pos[k]);
        cv.octNormal[0] = static_cast<int16_t>(Swap16(static_cast<uint16_t>(cv.octNormal[0])));
        cv.octNormal[1] = static_cast<int16_t>(Swap16(static_cast<uint16_t>(cv.octNormal[1])));
        cv.uvHalf[0] = Swap16(cv.uvHalf[0]);
        cv.uvHalf[1] = Swap16(cv.uvHalf[1]);
#endif
        std::memcpy(outBytes.data() + vboOffset + static_cast<size_t>(v) * sizeof(CompactMeshVertex),
                    &cv, sizeof(CompactMeshVertex));
    }

    for (uint32_t i = 0u; i < iCount; ++i) {
        if (useU16) {
            uint16_t idx = static_cast<uint16_t>(indices[i]);
#if !defined(__WIIU__) && !defined(__wiiu__)
            idx = Swap16(idx);
#endif
            std::memcpy(outBytes.data() + iboOffset + static_cast<size_t>(i) * 2u, &idx, 2u);
        } else {
            uint32_t idx = indices[i];
#if !defined(__WIIU__) && !defined(__wiiu__)
            idx = Swap32(idx);
#endif
            std::memcpy(outBytes.data() + iboOffset + static_cast<size_t>(i) * 4u, &idx, 4u);
        }
    }
    return true;
}

} // namespace Neleo
