#pragma once

/**
 * @file MeshBinaryFormat.hpp
 * @ingroup engine_graphics
 * @brief Formato binario universal de mallas 3D (.wmesh) alineado a hardware.
 */

#include <cstdint>
#include <cstddef>
#include <cmath>
#include <cstring>

namespace Neleo {

/**
 * @brief Formato binario universal de mallas 3D para Nintendo Wii U (.wmesh).
 * 
 * Diseñado bajo las directrices de Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 12 & 13)
 * para carga instantánea con CERO alocaciones dinámicas en caliente y CERO coste de byte-swapping:
 * 
 * 1. Big-Endian Nativo: Los números enteros y de punto flotante se empaquetan en orden Big-Endian
 *    coincidente con la CPU IBM PowerPC 750CL (Espresso) y la GPU AMD Latte (R700).
 * 2. Alineación de Hardware: Los datos del VBO están alineados a 256 bytes (requisito de DMA de GX2)
 *    y los del IBO a 32 bytes (coincidente con la línea de caché L1D del procesador Espresso).
 * 3. Volúmenes Envolventes Precalculados: Esfera delimitadora y AABB calculados offline en el cooker,
 *    permitiendo poblar BoundingVolumeComponent en O(1) sin recorrer vértices en la consola.
 * 4. Optimización de Caché de Vértices PTVC: Triángulos reordenados offline mediante Tipsify/Forsyth
 *    para maximizar el reuso de la caché de vértices posterior a la transformación de AMD Latte.
 */

constexpr uint32_t WMESH_MAGIC = 0x574D5348; ///< Firma mágica 'WMSH' en ASCII (0x57, 0x4D, 0x53, 0x48).
constexpr uint16_t WMESH_VERSION_CURRENT = 1;    ///< Versión 1 del formato binario .wmesh.
constexpr uint16_t WMESH_VERSION_V2      = 2;    ///< Versión 2 con vértices compactos de 24 bytes.

/**
 * @brief Banderas de características de una malla binaria .wmesh.
 */
enum MeshHeaderFlags : uint16_t {
    MESH_FLAG_STATIC       = 1 << 0, ///< Malla estática rígida (sin skinning esquelético).
    MESH_FLAG_SKINNED      = 1 << 1, ///< Malla con animación esquelética (pesos y huesos).
    MESH_FLAG_HAS_COLOR    = 1 << 2, ///< Vértices contienen aColor (vec4 float).
    MESH_FLAG_HAS_TEXCOORD = 1 << 3, ///< Vértices contienen aTexCoord (vec2 float).
    MESH_FLAG_HAS_NORMAL   = 1 << 4, ///< Vértices contienen aNormal (vec3 float).
    MESH_FLAG_BIG_ENDIAN   = 1 << 5, ///< Datos serializados en formato PowerPC Big-Endian.
    MESH_FLAG_TANGENTS     = 1 << 6, ///< Vértices contienen tangentes para normal mapping.
    MESH_FLAG_COMPACT_V2   = 1 << 7  ///< Vértice compacto (24 B: oct int16x2 + float16x2 + RGBA8).
};

/**
 * @brief Cabecera de archivo binario .wmesh (96 bytes exactos, múltiplo de línea de caché L1D de 32B).
 */
#pragma pack(push, 4)
struct MeshHeader {
    uint32_t magic;           ///< 0x00: Firma mágica 'WMSH' (0x574D5348).
    uint16_t version;         ///< 0x04: Versión del formato (1 o 2).
    uint16_t flags;           ///< 0x06: Máscara de bits MeshHeaderFlags.
    uint32_t vertexCount;     ///< 0x08: Número total de vértices.
    uint32_t indexCount;      ///< 0x0C: Número total de índices de primitiva.
    uint32_t vertexStride;    ///< 0x10: Tamaño en bytes de cada vértice (48 o 24 bytes).
    uint32_t indexFormat;     ///< 0x14: 0 = U16 (GX2_INDEX_TYPE_U16), 1 = U32.
    uint32_t vboOffset;       ///< 0x18: Desplazamiento en bytes al VBO (alineado a 256 bytes).
    uint32_t vboSize;         ///< 0x1C: Tamaño en bytes de los datos de vértices.
    uint32_t iboOffset;       ///< 0x20: Desplazamiento en bytes al IBO (alineado a 32 bytes).
    uint32_t iboSize;         ///< 0x24: Tamaño en bytes de los datos de índices.
    float boundingSphere[4];  ///< 0x28: Centro X, Y, Z y Radio de la esfera envolvente local.
    float aabbMin[3];         ///< 0x38: Caja envolvente mínima (X, Y, Z).
    float aabbMax[3];         ///< 0x44: Caja envolvente máxima (X, Y, Z).
    uint32_t submeshCount;    ///< 0x50: Cantidad de submallas (por defecto 1).
    uint32_t reserved[3];     ///< 0x54: Relleno a 96 bytes (3 líneas de caché de 32 bytes).
};
#pragma pack(pop)

static_assert(sizeof(MeshHeader) == 96, "MeshHeader debe tener exactamente 96 bytes para alineacion L1D");

/**
 * @brief Vértice de Malla Estática para Silicio GX2 (48 bytes, alineado a 16 bytes).
 * Coincide 1:1 con `EnvironmentVertex` y los shaders CafeGLSL del motor.
 */
#pragma pack(push, 4)
struct MeshVertex {
    float pos[3];      ///< 0x00: Posición vec3 (X, Y, Z).
    float normal[3];   ///< 0x0C: Normal unitaria vec3 (NX, NY, NZ).
    float texCoord[2]; ///< 0x18: Coordenadas UV vec2 (U, V).
    float color[4];    ///< 0x20: Color RGBA vec4 (R, G, B, A en [0.0, 1.0]).
};
#pragma pack(pop)

static_assert(sizeof(MeshVertex) == 48, "MeshVertex debe tener exactamente 48 bytes");

/**
 * @brief Vértice compacto (.wmesh v2) de 24 bytes (-50% huella en disco/VFS I/O):
 *        pos float32x3 + normal octaédrica int16x2 + UV float16x2 + color RGBA8.
 *        Al cargarse en StaticMesh::LoadFromMemory se decodifica al stream GPU MeshVertex (48 B).
 */
#pragma pack(push, 2)
struct CompactMeshVertex {
    float pos[3];          ///< 0x00: Posición vec3 (12 B).
    int16_t octNormal[2];  ///< 0x0C: Normal octaédrica snorm16 (4 B).
    uint16_t uvHalf[2];    ///< 0x10: Coordenadas UV binary16 IEEE-754 (4 B).
    uint8_t colorRGBA8[4]; ///< 0x14: Color lineal/sRGB RGBA8 (4 B).
};
#pragma pack(pop)

static_assert(sizeof(CompactMeshVertex) == 24, "CompactMeshVertex debe tener exactamente 24 bytes");

/**
 * @brief Codifica una normal 3D unitaria en representación octaédrica de 2 enteros snorm16.
 * @param nx Componente X de la normal.
 * @param ny Componente Y de la normal.
 * @param nz Componente Z de la normal.
 * @param outX Coordenada X octaédrica cuantizada de salida.
 * @param outY Coordenada Y octaédrica cuantizada de salida.
 */
inline void EncodeOctahedralNormal(float nx,
                                   float ny,
                                   float nz,
                                   int16_t& outX,
                                   int16_t& outY) noexcept {
    const float sumAbs = std::fabs(nx) + std::fabs(ny) + std::fabs(nz);
    if (sumAbs < 1e-6f) {
        outX = 0;
        outY = 0;
        return;
    }
    const float invSum = 1.0f / sumAbs;
    float ox = nx * invSum;
    float oy = ny * invSum;
    if ((nz * invSum) < 0.0f) {
        const float fx = (1.0f - std::fabs(oy)) * ((ox >= 0.0f) ? 1.0f : -1.0f);
        const float fy = (1.0f - std::fabs(ox)) * ((oy >= 0.0f) ? 1.0f : -1.0f);
        ox = fx;
        oy = fy;
    }
    if (ox < -1.0f) ox = -1.0f;
    if (ox >  1.0f) ox =  1.0f;
    if (oy < -1.0f) oy = -1.0f;
    if (oy >  1.0f) oy =  1.0f;
    outX = static_cast<int16_t>(std::lround(ox * 32767.0f));
    outY = static_cast<int16_t>(std::lround(oy * 32767.0f));
}

/**
 * @brief Decodifica una normal octaédrica snorm16 a un vector 3D unitario.
 * @param octX Coordenada X octaédrica cuantizada.
 * @param octY Coordenada Y octaédrica cuantizada.
 * @param outX Componente X resultante de la normal.
 * @param outY Componente Y resultante de la normal.
 * @param outZ Componente Z resultante de la normal.
 */
inline void DecodeOctahedralNormal(int16_t octX,
                                   int16_t octY,
                                   float& outX,
                                   float& outY,
                                   float& outZ) noexcept {
    constexpr float kInv = 1.0f / 32767.0f;
    float fx = static_cast<float>(octX) * kInv;
    float fy = static_cast<float>(octY) * kInv;
    if (fx < -1.0f) fx = -1.0f;
    if (fx >  1.0f) fx =  1.0f;
    if (fy < -1.0f) fy = -1.0f;
    if (fy >  1.0f) fy =  1.0f;
    const float fz = 1.0f - std::fabs(fx) - std::fabs(fy);
    if (fz < 0.0f) {
        const float tx = (1.0f - std::fabs(fy)) * ((fx >= 0.0f) ? 1.0f : -1.0f);
        const float ty = (1.0f - std::fabs(fx)) * ((fy >= 0.0f) ? 1.0f : -1.0f);
        fx = tx;
        fy = ty;
    }
    const float lenSq = fx * fx + fy * fy + fz * fz;
    const float invLen = (lenSq > 1e-12f) ? (1.0f / std::sqrt(lenSq)) : 1.0f;
    outX = fx * invLen;
    outY = fy * invLen;
    outZ = fz * invLen;
}

/**
 * @brief Convierte un flotante IEEE-754 de 32 bits a binary16 (half-float) de 16 bits.
 * @param value Valor flotante de 32 bits.
 * @return Representación empaquetada en uint16_t.
 */
[[nodiscard]] inline uint16_t FloatToHalf(float value) noexcept {
    uint32_t f = 0u;
    std::memcpy(&f, &value, sizeof(f));
    const uint32_t sign = (f >> 16u) & 0x8000u;
    const int32_t exp   = static_cast<int32_t>((f >> 23u) & 0xFFu) - 127 + 15;
    uint32_t mant       = f & 0x007FFFFFu;

    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant |= 0x00800000u;
        const uint32_t shift = static_cast<uint32_t>(14 - exp);
        uint32_t res = mant >> shift;
        if ((mant >> (shift - 1u)) & 1u) res += 1u;
        return static_cast<uint16_t>(sign | res);
    }
    if (exp >= 31) {
        return static_cast<uint16_t>(sign | 0x7C00u);
    }
    const uint32_t rounded = (static_cast<uint32_t>(exp) << 10u) + ((mant + 0x00001000u) >> 13u);
    return static_cast<uint16_t>(sign | ((rounded > 0x7C00u) ? 0x7C00u : rounded));
}

/**
 * @brief Convierte un binary16 (half-float) de 16 bits a flotante IEEE-754 de 32 bits.
 * @param h Valor empaquetado de 16 bits.
 * @return Valor flotante de 32 bits.
 */
[[nodiscard]] inline float HalfToFloat(uint16_t h) noexcept {
    const uint32_t sign = static_cast<uint32_t>(h & 0x8000u) << 16u;
    uint32_t exp        = static_cast<uint32_t>((h >> 10u) & 0x1Fu);
    uint32_t mant       = static_cast<uint32_t>(h & 0x03FFu);
    uint32_t f          = 0u;

    if (exp == 0u) {
        if (mant == 0u) {
            f = sign;
        } else {
            exp = 127u - 14u;
            while ((mant & 0x0400u) == 0u) {
                mant <<= 1u;
                --exp;
            }
            mant &= 0x03FFu;
            f = sign | (exp << 23u) | (mant << 13u);
        }
    } else if (exp == 31u) {
        f = sign | 0x7F800000u | (mant << 13u);
    } else {
        f = sign | ((exp + 112u) << 23u) | (mant << 13u);
    }
    float out = 0.0f;
    std::memcpy(&out, &f, sizeof(out));
    return out;
}

/**
 * @brief Vértice de malla esquelética articulada para silicio Latte GX2 (80 bytes, alineado a 16 bytes).
 * Compatible 1:1 con hardware fetching de GX2:
 * - aPos: offset 0 (FLOAT 32_32_32)
 * - aNormal: offset 12 (FLOAT 32_32_32)
 * - aTexCoord: offset 24 (FLOAT 32_32)
 * - aColor: offset 32 (FLOAT 32_32_32_32)
 * - aBoneIndices: offset 48 (UINT 8_8_8_8)
 * - aBoneWeights: offset 52 (FLOAT 32_32_32_32)
 * - padding: offset 68 (12 bytes relleno a 80 bytes)
 */
#pragma pack(push, 4)
struct SkinnedMeshVertex {
    float pos[3];           ///< 0x00: Posición vec3 (X, Y, Z).
    float normal[3];        ///< 0x0C: Normal unitaria vec3 (NX, NY, NZ).
    float texCoord[2];      ///< 0x18: Coordenadas UV vec2 (U, V).
    float color[4];         ///< 0x20: Color RGBA vec4 (R, G, B, A).
    uint8_t boneIndices[4]; ///< 0x30: Índices uvec4 de huesos [0..63].
    float boneWeights[4];   ///< 0x34: Pesos normalizados vec4 (suman 1.0f).
    float padding[3];       ///< 0x44: Relleno a 80 bytes (múltiplo de 16B).
};
#pragma pack(pop)

static_assert(sizeof(SkinnedMeshVertex) == 80, "SkinnedMeshVertex debe tener exactamente 80 bytes");
inline constexpr uint32_t SKINNED_VERTEX_STRIDE = static_cast<uint32_t>(sizeof(SkinnedMeshVertex)); ///< Stride en bytes de SkinnedMeshVertex.

/**
 * @brief Descriptor de submalla para materiales múltiples en un solo modelo.
 */
#pragma pack(push, 4)
struct MeshSubmesh {
    uint32_t indexStart;     ///< Índice inicial en el IBO.
    uint32_t indexCount;     ///< Cantidad de índices de la submalla.
    uint32_t materialId;     ///< Identificador del material asociado.
    float boundingSphere[4]; ///< Centro local y radio de la submalla (16 bytes).
    uint32_t reserved;       ///< Relleno a 32 bytes (línea de caché L1D).
};
#pragma pack(pop)

static_assert(sizeof(MeshSubmesh) == 32, "MeshSubmesh debe tener exactamente 32 bytes");

} // namespace Neleo
