#pragma once

/**
 * @file ShaderVariantKey.hpp
 * @ingroup engine_graphics
 * @brief Claves bitmask e índices discretos para selección de variantes de shaders PBR.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Clave bitmask de permutaciones PBR compiladas.
 *
 * Permite seleccionar en O(1) la variante mínima de shader GX2 necesaria para cada malla,
 * evitando código muerto (TBN, bucles de luces o PCF) y maximizando la ocupación
 * de wavefronts en AMD Latte R700.
 */
enum ShaderVariantFlags : uint8_t {
    SHADER_VARIANT_NONE       = 0u,       ///< Sin características adicionales habilitadas.
    SHADER_VARIANT_MULTILIGHT = 1u << 0u, ///< Habilita evaluación de múltiples luces puntuales.
    SHADER_VARIANT_NORMAL_MAP = 1u << 1u, ///< Habilita mapeo de normales mediante espacio tangente.
    SHADER_VARIANT_SHADOWS    = 1u << 2u  ///< Habilita muestreo de mapas de sombras con PCF.
};

/**
 * @brief Índice discreto de variante PBR compilada.
 */
enum class PBRVariantIndex : uint8_t {
    DirOnly       = 0u, ///< Solo luz direccional, sin normal map ni sombras (24 floats).
    DirBump       = 1u, ///< Luz direccional con normal map, sin sombras (24 floats).
    MultiLight    = 2u, ///< Múltiples luces puntuales, sin normal map ni sombras (68 floats).
    MultiBump     = 3u, ///< Múltiples luces puntuales con normal map, sin sombras (68 floats).
    ShadowDir     = 4u, ///< Luz direccional con normal map y sombras (28 floats).
    Shadow        = 5u, ///< Múltiples luces puntuales con normal map y sombras (72 floats).
    Count         = 6u  ///< Número total de variantes PBR disponibles.
};

/**
 * @brief Construye una clave bitmask de variante de shader a partir de banderas booleanas.
 * @param hasMultiLight Indica si la malla requiere múltiples luces puntuales.
 * @param hasNormalMap Indica si la malla utiliza mapa de normales.
 * @param hasShadows Indica si la malla recibe sombras proyectadas.
 * @return Clave de bits combinada de tipo ShaderVariantFlags.
 */
[[nodiscard]] constexpr uint8_t MakeShaderVariantKey(bool hasMultiLight,
                                                     bool hasNormalMap,
                                                     bool hasShadows) noexcept {
    uint8_t key = SHADER_VARIANT_NONE;
    if (hasMultiLight) key |= SHADER_VARIANT_MULTILIGHT;
    if (hasNormalMap)  key |= SHADER_VARIANT_NORMAL_MAP;
    if (hasShadows)    key |= SHADER_VARIANT_SHADOWS;
    return key;
}

/**
 * @brief Selecciona el índice de variante PBR correspondiente a una clave de bits.
 * @param variantKey Clave bitmask generada con MakeShaderVariantKey.
 * @return Índice de variante PBRVertex/Pixel Shader a utilizar.
 */
[[nodiscard]] constexpr PBRVariantIndex SelectPBRVariant(uint8_t variantKey) noexcept {
    const bool multi = (variantKey & SHADER_VARIANT_MULTILIGHT) != 0u;
    const bool bump  = (variantKey & SHADER_VARIANT_NORMAL_MAP) != 0u;
    if ((variantKey & SHADER_VARIANT_SHADOWS) != 0u) {
        return multi ? PBRVariantIndex::Shadow : PBRVariantIndex::ShadowDir;
    }
    if (multi) {
        return bump ? PBRVariantIndex::MultiBump : PBRVariantIndex::MultiLight;
    }
    return bump ? PBRVariantIndex::DirBump : PBRVariantIndex::DirOnly;
}

/**
 * @brief Selecciona el dominio de material especializado según el modo de sombreado.
 * @param domain Dominio de material original.
 * @param shadingMode Modo de sombreado solicitado (0 para estándar especializado).
 * @return Dominio de material efectivo a emplear en el pase de renderizado.
 */
[[nodiscard]] constexpr MaterialDomain SelectSpecializedPBRDomain(MaterialDomain domain,
                                                                  uint32_t shadingMode) noexcept {
    if (shadingMode == 0u && domain != MaterialDomain::StandardPBR) {
        return domain;
    }
    return MaterialDomain::StandardPBR;
}

/**
 * @brief Light-Culling por Bounding Sphere en CPU (Zero-Alloc, O(N)).
 *
 * Transforma la esfera envolvente precalculada de StaticMesh al espacio mundo
 * usando la escala máxima de las 3 columnas de modelMatrix, y filtra únicamente
 * las luces puntuales cuyo radio intersecta la esfera del objeto.
 *
 * Reutilizable tanto en Wii U (ForwardRendererGX2) como en PC/ROG Ally (ForwardRendererGL).
 * @param mesh Malla estática con esfera envolvente precalculada.
 * @param modelMatrix Matriz de transformación de modelo a mundo.
 * @param lights Bloque UBO con las luces puntuales activas.
 * @param outLightIndices Arreglo de salida donde se escriben los índices de luces visibles.
 * @param maxOut Capacidad máxima del arreglo de salida.
 * @return Número de luces puntuales que intersectan la esfera envolvente.
 */
[[nodiscard]] inline uint32_t CullPointLightsForMesh(const StaticMesh& mesh,
                                                     const Matrix4x4& modelMatrix,
                                                     const LightBlockUBO& lights,
                                                     uint32_t* outLightIndices,
                                                     uint32_t maxOut) noexcept {
    if (!outLightIndices || maxOut == 0u || lights.activePointLights == 0u) {
        return 0u;
    }

    const uint32_t totalLights = std::min<uint32_t>(lights.activePointLights, LightBlockUBO::MAX_POINT_LIGHTS);
    const float localRad = mesh.GetBoundingRadius();
    if (localRad <= 0.0001f || !std::isfinite(localRad)) {
        // Sin bounding sphere valida: conservador, incluir hasta maxOut luces activas
        const uint32_t outCount = std::min(totalLights, maxOut);
        for (uint32_t i = 0u; i < outCount; ++i) {
            outLightIndices[i] = i;
        }
        return outCount;
    }

    const Point3D localCenter = mesh.GetBoundingCenter();
    const float wx = modelMatrix.m[0] * localCenter.x + modelMatrix.m[4] * localCenter.y +
                     modelMatrix.m[8] * localCenter.z + modelMatrix.m[12];
    const float wy = modelMatrix.m[1] * localCenter.x + modelMatrix.m[5] * localCenter.y +
                     modelMatrix.m[9] * localCenter.z + modelMatrix.m[13];
    const float wz = modelMatrix.m[2] * localCenter.x + modelMatrix.m[6] * localCenter.y +
                     modelMatrix.m[10] * localCenter.z + modelMatrix.m[14];

    const float sxSq = modelMatrix.m[0] * modelMatrix.m[0] + modelMatrix.m[1] * modelMatrix.m[1] + modelMatrix.m[2] * modelMatrix.m[2];
    const float sySq = modelMatrix.m[4] * modelMatrix.m[4] + modelMatrix.m[5] * modelMatrix.m[5] + modelMatrix.m[6] * modelMatrix.m[6];
    const float szSq = modelMatrix.m[8] * modelMatrix.m[8] + modelMatrix.m[9] * modelMatrix.m[9] + modelMatrix.m[10] * modelMatrix.m[10];
    const float maxScale = std::sqrt(std::max({sxSq, sySq, szSq, 0.0001f}));
    const float worldRad = localRad * maxScale;

    uint32_t count = 0u;
    for (uint32_t i = 0u; i < totalLights; ++i) {
        const float lx = lights.pointLightPosRadius[i][0];
        const float ly = lights.pointLightPosRadius[i][1];
        const float lz = lights.pointLightPosRadius[i][2];
        const float lRad = lights.pointLightPosRadius[i][3];
        if (lRad <= 0.0f) continue;

        const float dx = wx - lx;
        const float dy = wy - ly;
        const float dz = wz - lz;
        const float sumRad = worldRad + lRad;
        if ((dx * dx + dy * dy + dz * dz) <= (sumRad * sumRad)) {
            outLightIndices[count++] = i;
            if (count >= maxOut) {
                break;
            }
        }
    }
    return count;
}

} // namespace Neleo
