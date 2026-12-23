#pragma once

/**
 * @file RenderQueuePBR.hpp
 * @ingroup engine_graphics
 * @brief Cola de renderizado PBR con culling por frustum, ordenamiento y auto-batching.
 */

#include "Core/Spatial/Frustum.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Neleo {

/**
 * @brief Cubetas de ordenamiento de la Render Queue PBR del motor.
 *
 * - `0 = Opaque`: Front-to-Back (maximiza rechazo Early-Z / HiZ en AMD Latte y OpenGL 3.3).
 * - `1 = AlphaCutout`: Front-to-Back tras los opacos (Early-Z descarta píxeles ocultos antes del discard).
 * - `2 = Transparent`: Back-to-Front (blending correcto automático sin ordenamiento manual en escenas).
 */
enum class RenderBucket : uint8_t {
    Opaque      = 0u, ///< Geometría opaca ordenada Front-to-Back.
    AlphaCutout = 1u, ///< Geometría con recorte alfa ordenada Front-to-Back.
    Transparent = 2u  ///< Geometría translúcida ordenada Back-to-Front.
};

/**
 * @brief Payload compacto de material sin `alignas(256)` ni relleno excesivo (~88 B vs 512 B).
 * Evita inflación de memoria y mantiene la `RenderQueuePBR` amigable con caché L1D/L2.
 */
struct CompactMaterialPBR {
    float albedoTint[4]{1.0f, 1.0f, 1.0f, 1.0f};      ///< Tinte RGBA del albedo base.
    float materialParams[4]{0.0f, 1.0f, 2.0f, 0.38f}; ///< Parámetros de textura, normal map y luz ambiental.
    float pbrParams[4]{0.5f, 0.0f, 1.0f, 0.0f};       ///< Rugosidad, metalicidad, oclusión y reflexión.
    float emissive[4]{0.0f, 0.0f, 0.0f, 0.0f};        ///< Color e intensidad emisiva RGB.
    float advancedPbrParams[4]{0.0f, 0.12f, 0.0f, 0.0f}; ///< Parámetros PBR avanzados (clearcoat, etc.).
    float pomSssParams[4]{0.04f, 6.0f, 0.95f, 0.28f}; ///< Parámetros de Parallax Occlusion Mapping y Subsurface Scattering.
    RHITexturePtr diffuseTexture{nullptr};            ///< Textura difusa principal.
    RHITexturePtr envCubeMap{nullptr};                ///< Cubemap de entorno para reflexiones.
    RHITexturePtr lightmapTexture{nullptr};           ///< Textura de lightmap horneado.
    uint16_t shaderId{0u};                            ///< Identificador del shader asignado.
    MaterialDomain domain{MaterialDomain::StandardPBR}; ///< Dominio de sombreado del material.
    BlendMode blendMode{BlendMode::Opaque};           ///< Modo de mezcla alfa.
    bool depthTest{true};                             ///< Habilita prueba de profundidad.
    bool depthWrite{true};                            ///< Habilita escritura de profundidad.
    bool backfaceCull{true};                          ///< Habilita descarte de caras traseras.

    /**
     * @brief Copia los datos desde un `MaterialPropertyBlock` completo al formato compacto.
     * @param src Bloque de propiedades de origen.
     */
    void FromBlock(const MaterialPropertyBlock& src) noexcept {
        std::memcpy(albedoTint, src.ubo.albedoTint, sizeof(albedoTint));
        std::memcpy(materialParams, src.ubo.materialParams, sizeof(materialParams));
        std::memcpy(pbrParams, src.ubo.pbrParams, sizeof(pbrParams));
        std::memcpy(emissive, src.ubo.emissive, sizeof(emissive));
        std::memcpy(advancedPbrParams, src.ubo.advancedPbrParams, sizeof(advancedPbrParams));
        std::memcpy(pomSssParams, src.ubo.pomSssParams, sizeof(pomSssParams));
        diffuseTexture = src.diffuseTexture;
        envCubeMap = src.envCubeMap;
        lightmapTexture = src.lightmapTexture;
        shaderId = src.shaderId;
        domain = src.domain;
        blendMode = src.blendMode;
        depthTest = src.depthTest;
        depthWrite = src.depthWrite;
        backfaceCull = src.backfaceCull;
    }

    /**
     * @brief Vuelca los datos compactos hacia un `MaterialPropertyBlock` completo.
     * @param dst Bloque de propiedades de destino.
     */
    void ToBlock(MaterialPropertyBlock& dst) const noexcept {
        std::memcpy(dst.ubo.albedoTint, albedoTint, sizeof(albedoTint));
        std::memcpy(dst.ubo.materialParams, materialParams, sizeof(materialParams));
        std::memcpy(dst.ubo.pbrParams, pbrParams, sizeof(pbrParams));
        std::memcpy(dst.ubo.emissive, emissive, sizeof(emissive));
        std::memcpy(dst.ubo.advancedPbrParams, advancedPbrParams, sizeof(advancedPbrParams));
        std::memcpy(dst.ubo.pomSssParams, pomSssParams, sizeof(pomSssParams));
        dst.diffuseTexture = diffuseTexture;
        dst.envCubeMap = envCubeMap;
        dst.lightmapTexture = lightmapTexture;
        dst.shaderId = shaderId;
        dst.domain = domain;
        dst.blendMode = blendMode;
        dst.depthTest = depthTest;
        dst.depthWrite = depthWrite;
        dst.backfaceCull = backfaceCull;
    }
};

/**
 * @brief Comando de renderizado PBR compacto listo para encolar y ordenar.
 */
struct RenderCommandPBR {
    const StaticMesh* mesh{nullptr}; ///< Malla estática a renderizar.
    Matrix4x4 modelMatrix{};         ///< Matriz de transformación de modelo a mundo.
    CompactMaterialPBR material{};   ///< Material compacto asociado.
    uint32_t shadingMode{0u};        ///< Modo de sombreado activo.
};
static_assert(sizeof(RenderCommandPBR) <= 208u, "RenderCommandPBR debe permanecer compacto (<= 208 B, sin alignas(256))");

/**
 * @brief Entrada ligera de 16 bytes para ordenamiento amigable con caché L1D (256 x 16 B = 4 KB).
 */
struct SortEntryPBR {
    uint64_t sortKey{0u};  ///< Clave de ordenamiento de 64 bits.
    uint32_t cmdIndex{0u}; ///< Índice del comando en el arreglo de comandos.
};
static_assert(sizeof(SortEntryPBR) == 16u, "SortEntryPBR debe medir 16 bytes");

/**
 * @brief Clasifica un material en su cubeta de renderizado correspondiente.
 * @param material Bloque de propiedades del material.
 * @param shadingMode Modo de sombreado activo.
 * @return Cubeta `RenderBucket` asignada.
 */
[[nodiscard]] inline RenderBucket ClassifyRenderBucket(const MaterialPropertyBlock& material,
                                                       uint32_t shadingMode) noexcept {
    if (material.blendMode == BlendMode::AlphaBlend || material.blendMode == BlendMode::Additive) {
        return RenderBucket::Transparent;
    }
    const bool isMode7Cutout = (shadingMode == 7u) && (material.ubo.materialParams[0] > 0.5f);
    if (material.blendMode == BlendMode::AlphaCutout || isMode7Cutout) {
        return RenderBucket::AlphaCutout;
    }
    return RenderBucket::Opaque;
}

/**
 * @brief Cuantiza una distancia de profundidad positiva a un entero de 16 bits.
 * @param dist Distancia en metros.
 * @param maxDist Distancia máxima de normalización en metros.
 * @return Valor cuantizado en el rango [0, 65535].
 */
[[nodiscard]] inline uint16_t QuantizeDepth16(float dist, float maxDist = 256.0f) noexcept {
    if (!std::isfinite(dist) || dist <= 0.0f) {
        return 0u;
    }
    const float norm = std::clamp(dist / maxDist, 0.0f, 1.0f);
    return static_cast<uint16_t>(norm * 65535.0f + 0.5f);
}

/**
 * @brief Test analitico de visibilidad de StaticMesh contra ViewFrustum (Zero-Alloc).
 * Transforma la Bounding Sphere local al espacio mundo con la escala maxima de las 3 columnas.
 * Es conservador (retorna true) si la malla carece de bounding radius valido.
 * @param mesh Malla estatica cuya esfera delimitadora se evalua.
 * @param modelMatrix Matriz de transformacion de modelo a espacio mundo.
 * @param frustum Frustum de vista contra el cual se realiza la prueba.
 * @return `true` si la malla es potencialmente visible dentro del frustum.
 */
[[nodiscard]] inline bool IsMeshVisibleInFrustum(const StaticMesh& mesh,
                                                 const Matrix4x4& modelMatrix,
                                                 const ViewFrustum& frustum) noexcept {
    const float localRad = mesh.GetBoundingRadius();
    if (localRad <= 0.0001f || !std::isfinite(localRad)) {
        return true;
    }

    const Point3D localCenter = mesh.GetBoundingCenter();
    const Point3D worldCenter{
        modelMatrix.m[0] * localCenter.x + modelMatrix.m[4] * localCenter.y +
            modelMatrix.m[8] * localCenter.z + modelMatrix.m[12],
        modelMatrix.m[1] * localCenter.x + modelMatrix.m[5] * localCenter.y +
            modelMatrix.m[9] * localCenter.z + modelMatrix.m[13],
        modelMatrix.m[2] * localCenter.x + modelMatrix.m[6] * localCenter.y +
            modelMatrix.m[10] * localCenter.z + modelMatrix.m[14]
    };

    const float sxSq = modelMatrix.m[0] * modelMatrix.m[0] + modelMatrix.m[1] * modelMatrix.m[1] + modelMatrix.m[2] * modelMatrix.m[2];
    const float sySq = modelMatrix.m[4] * modelMatrix.m[4] + modelMatrix.m[5] * modelMatrix.m[5] + modelMatrix.m[6] * modelMatrix.m[6];
    const float szSq = modelMatrix.m[8] * modelMatrix.m[8] + modelMatrix.m[9] * modelMatrix.m[9] + modelMatrix.m[10] * modelMatrix.m[10];
    const float maxScale = std::sqrt(std::max({sxSq, sySq, szSq, 0.0001f}));
    const float worldRad = localRad * maxScale;

    return frustum.TestSphere(worldCenter, worldRad);
}

/**
 * @brief Construye una SortKey determinista de 64 bits (Christer Ericson / GEA Cap. 11).
 *
 * Layout:
 *   [63..62] : RenderBucket (0=Opaque, 1=AlphaCutout, 2=Transparent)
 *   [61..46] : Profundidad cuantizada 16-bit (ascendente Front-to-Back en 0/1; descendente Back-to-Front en 2)
 *   [45..40] : shadingMode (6 bits)
 *   [39..0]  : Tag de estado (puntero de textura/malla truncado para agrupar state changes a igual profundidad)
 * @param mesh Malla estatica a ordenar.
 * @param modelMatrix Matriz de transformacion de modelo a espacio mundo.
 * @param material Bloque de propiedades de material asociado al comando.
 * @param shadingMode Identificador del modo de sombreado (6 bits).
 * @param camPos Posicion de la camara en espacio mundo para calcular profundidad.
 * @return Clave de ordenamiento empaquetada de 64 bits.
 */
[[nodiscard]] inline uint64_t BuildRenderSortKey(const StaticMesh& mesh,
                                                 const Matrix4x4& modelMatrix,
                                                 const MaterialPropertyBlock& material,
                                                 uint32_t shadingMode,
                                                 const Point3D& camPos) noexcept {
    const RenderBucket bucket = ClassifyRenderBucket(material, shadingMode);

    const Point3D localCenter = mesh.GetBoundingCenter();
    const float wx = modelMatrix.m[0] * localCenter.x + modelMatrix.m[4] * localCenter.y +
                     modelMatrix.m[8] * localCenter.z + modelMatrix.m[12];
    const float wy = modelMatrix.m[1] * localCenter.x + modelMatrix.m[5] * localCenter.y +
                     modelMatrix.m[9] * localCenter.z + modelMatrix.m[13];
    const float wz = modelMatrix.m[2] * localCenter.x + modelMatrix.m[6] * localCenter.y +
                     modelMatrix.m[10] * localCenter.z + modelMatrix.m[14];

    const float dx = wx - camPos.x;
    const float dy = wy - camPos.y;
    const float dz = wz - camPos.z;
    const float centerDist = std::sqrt(dx * dx + dy * dy + dz * dz);

    float sortDist = centerDist;
    if (bucket != RenderBucket::Transparent) {
        // Sesgo por radio envolvente en opacos/cutout: evita que planos extensos (suelos)
        // se dibujen antes que mallas compactas apoyadas sobre ellos.
        const float sxSq = modelMatrix.m[0] * modelMatrix.m[0] + modelMatrix.m[1] * modelMatrix.m[1] + modelMatrix.m[2] * modelMatrix.m[2];
        const float sySq = modelMatrix.m[4] * modelMatrix.m[4] + modelMatrix.m[5] * modelMatrix.m[5] + modelMatrix.m[6] * modelMatrix.m[6];
        const float szSq = modelMatrix.m[8] * modelMatrix.m[8] + modelMatrix.m[9] * modelMatrix.m[9] + modelMatrix.m[10] * modelMatrix.m[10];
        const float maxScale = std::sqrt(std::max({sxSq, sySq, szSq, 0.0001f}));
        const float worldRad = std::max(mesh.GetBoundingRadius(), 0.0f) * maxScale;
        sortDist = centerDist + worldRad * 0.25f;
    }

    const uint16_t depth16 = QuantizeDepth16(sortDist);
    const uint16_t orderedDepth = (bucket == RenderBucket::Transparent)
        ? static_cast<uint16_t>(0xFFFFu - depth16)
        : depth16;

    const uint64_t bucketBits = (static_cast<uint64_t>(bucket) & 0x3ull) << 62u;
    const uint64_t depthBits  = static_cast<uint64_t>(orderedDepth) << 46u;
    const uint64_t modeBits   = (static_cast<uint64_t>(shadingMode) & 0x3Full) << 40u;
    const uint64_t domainBits = (static_cast<uint64_t>(material.domain) & 0x7ull) << 37u;
    const uint64_t ptrTag     = (reinterpret_cast<uintptr_t>(material.diffuseTexture) ^
                                 (reinterpret_cast<uintptr_t>(&mesh) >> 4u)) & 0x1FFFFFFFFFull;
    const uint64_t stateTag   = domainBits | ptrTag;

    return bucketBits | depthBits | modeBits | stateTag;
}

/**
 * @brief Cola de renderizado PBR sin asignaciones dinámicas (capacidad fija en memoria plana + `SortEntryPBR` 16 B).
 * Compartida por `ForwardRendererGX2` (Wii U) y `ForwardRendererGL` (Windows / ROG Ally).
 * @tparam Capacity Capacidad máxima de comandos en la cola.
 */
template <uint32_t Capacity = 256u>
class BasicRenderQueuePBR {
public:
    static constexpr uint32_t MAX_COMMANDS = Capacity; ///< Capacidad máxima de comandos soportada.

    /** @brief Reinicia la cola descartando todos los comandos encolados. */
    void Clear() noexcept { m_count = 0u; }

    /**
     * @brief Encola una malla con su material y calcula su clave de ordenamiento.
     * @param mesh Malla estática a renderizar.
     * @param modelMatrix Matriz de modelo a mundo.
     * @param material Bloque de propiedades del material.
     * @param shadingMode Modo de sombreado activo.
     * @param camPos Posición de la cámara para cálculo de profundidad.
     * @return true si el comando se encoló; false si la cola está llena.
     */
    [[nodiscard]] bool Submit(const StaticMesh& mesh,
                              const Matrix4x4& modelMatrix,
                              const MaterialPropertyBlock& material,
                              uint32_t shadingMode,
                              const Point3D& camPos) noexcept {
        if (m_count >= MAX_COMMANDS) {
            return false;
        }
        const uint32_t idx = m_count++;
        RenderCommandPBR& cmd = m_commands[idx];
        cmd.mesh = &mesh;
        cmd.modelMatrix = modelMatrix;
        cmd.material.FromBlock(material);
        cmd.shadingMode = shadingMode;

        m_sortEntries[idx].sortKey = BuildRenderSortKey(mesh, modelMatrix, material, shadingMode, camPos);
        m_sortEntries[idx].cmdIndex = idx;
        return true;
    }

    /** @brief Ordena los comandos encolados según su clave de 64 bits. */
    void Sort() noexcept {
        if (m_count <= 1u) {
            return;
        }
        std::sort(m_sortEntries, m_sortEntries + m_count,
                  [](const SortEntryPBR& a, const SortEntryPBR& b) noexcept {
                      return a.sortKey < b.sortKey;
                  });
    }

    /** @brief Obtiene el número de comandos encolados. @return Cantidad de comandos. */
    [[nodiscard]] uint32_t GetCount() const noexcept { return m_count; }

    /**
     * @brief Obtiene el comando ordenado en la posición indicada.
     * @param sortedIdx Índice dentro de la lista ya ordenada.
     * @return Referencia constante a RenderCommandPBR.
     */
    [[nodiscard]] const RenderCommandPBR& GetSortedCommand(uint32_t sortedIdx) const noexcept {
        return m_commands[m_sortEntries[sortedIdx].cmdIndex];
    }

    /**
     * @brief Evalua si dos comandos PBR ordenados son 100% compatibles para Auto-Batching.
     * Exige paridad exacta de malla, shaderId, shadingMode==0 (PBR direccional), Opaque,
     * sin normalMap ni emissive, y mismos parametros/texturas/estado depth/cull.
     * @param a Primer comando de render PBR a comparar.
     * @param b Segundo comando de render PBR a comparar.
     * @return `true` si ambos comandos pueden agruparse en una sola llamada instanciada.
     */
    [[nodiscard]] static bool CanAutoBatchPair(const RenderCommandPBR& a,
                                               const RenderCommandPBR& b) noexcept {
        if (!a.mesh || a.mesh != b.mesh) return false;
        if (a.shadingMode != 0u || b.shadingMode != 0u) return false;
        if (a.material.domain != MaterialDomain::StandardPBR ||
            b.material.domain != MaterialDomain::StandardPBR) {
            return false;
        }
        if (a.material.shaderId != b.material.shaderId) return false;
        if (a.material.blendMode != BlendMode::Opaque || b.material.blendMode != BlendMode::Opaque) return false;
        if (a.material.diffuseTexture != b.material.diffuseTexture ||
            a.material.envCubeMap != b.material.envCubeMap) {
            return false;
        }
        if (a.material.depthTest != b.material.depthTest ||
            a.material.depthWrite != b.material.depthWrite ||
            a.material.backfaceCull != b.material.backfaceCull) {
            return false;
        }
        // Excluir normalMap activo (pbr_inst_dir_gx2 no incluye TBN) y emissive no nulo
        const bool hasNormalA = (a.material.diffuseTexture != nullptr) &&
                                (a.material.materialParams[1] > 0.5f) &&
                                (a.material.materialParams[2] > 0.01f);
        const bool hasEmissiveA = (std::fabs(a.material.emissive[0]) +
                                   std::fabs(a.material.emissive[1]) +
                                   std::fabs(a.material.emissive[2])) > 0.001f;
        if (hasNormalA || hasEmissiveA) {
            return false;
        }
        return (std::memcmp(a.material.albedoTint, b.material.albedoTint, sizeof(a.material.albedoTint)) == 0) &&
               (std::memcmp(a.material.materialParams, b.material.materialParams, sizeof(a.material.materialParams)) == 0) &&
               (std::memcmp(a.material.pbrParams, b.material.pbrParams, sizeof(a.material.pbrParams)) == 0) &&
               (std::memcmp(a.material.emissive, b.material.emissive, sizeof(a.material.emissive)) == 0);
    }

    /**
     * @brief Detecta una corrida contigua de comandos identicos para instancing automatico.
     * @param startSortedIdx Indice inicial dentro del arreglo de comandos ordenados.
     * @param outMatrices Buffer de salida donde se copian las matrices de modelo del lote.
     * @param maxOut Capacidad maxima de matrices en `outMatrices`.
     * @return Cantidad de comandos contiguos compatibles copiados en `outMatrices`.
     */
    [[nodiscard]] uint32_t FindAutoBatchRun(uint32_t startSortedIdx,
                                            Matrix4x4* outMatrices,
                                            uint32_t maxOut) const noexcept {
        if (!outMatrices || maxOut == 0u || startSortedIdx >= m_count) {
            return 0u;
        }
        const RenderCommandPBR& first = GetSortedCommand(startSortedIdx);
        outMatrices[0] = first.modelMatrix;
        uint32_t run = 1u;
        while ((startSortedIdx + run) < m_count && run < maxOut) {
            const RenderCommandPBR& next = GetSortedCommand(startSortedIdx + run);
            if (!CanAutoBatchPair(first, next)) {
                break;
            }
            outMatrices[run] = next.modelMatrix;
            ++run;
        }
        return run;
    }

private:
    SortEntryPBR m_sortEntries[MAX_COMMANDS]{};
    RenderCommandPBR m_commands[MAX_COMMANDS]{};
    uint32_t m_count{0u};
};

/// Alias de cola de render PBR estándar con capacidad para hasta 2048 comandos por frame.
using RenderQueuePBR = BasicRenderQueuePBR<2048u>;
static_assert(sizeof(RenderQueuePBR) <= 524288u, "RenderQueuePBR debe mantenerse <= 512 KB");

} // namespace Neleo
