#pragma once

/**
 * @file PlatformTier.hpp
 * @ingroup engine_core
 * @brief Perfiles de capacidad multiplataforma y backends vectoriales del motor.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Nivel de capacidades multiplataforma del motor.
 *
 * Permite ajustar presupuestos de renderizado, SMP y cachés según el hardware
 * o emular el presupuesto de consola desde PC para validar paridad visual y de fill-rate.
 */
enum class QualityTier : uint8_t {
    Tier0_ConsoleWiiU = 0, ///< IBM Espresso PPC750CL 3-Core, AMD Latte R700 GX2, 32 MB eDRAM MEM1.
    Tier1_PCStandard  = 1  ///< PC Windows x64: OpenGL 3.3 Core, Multi-Core x64 SSE2+, VRAM dedicada.
};

/**
 * @brief Backend vectorial compilado para la arquitectura destino.
 */
enum class SimdBackend : uint8_t {
    ScalarOrPairedSinglePPC = 0, ///< Ruta escalar o Paired-Single PowerPC.
    X64_SSE2                = 1  ///< Ruta vectorial x64 SSE2.
};

/**
 * @brief Descriptor inmutable de presupuestos y límites por Tier de hardware.
 */
struct TierBudgetProfile {
    QualityTier tier{QualityTier::Tier0_ConsoleWiiU}; ///< Nivel de calidad asociado.
    const char* tierName{"Tier0_WiiU_Latte"};         ///< Nombre legible del perfil.
    uint32_t shadowMapResolution{1024u};              ///< Resolución del mapa de sombras en píxeles.
    uint32_t csmCascadeCount{1u};                     ///< Número de cascadas de sombras (CSM).
    uint32_t hdrRenderWidth{960u};                    ///< Ancho interno del render target HDR.
    uint32_t hdrRenderHeight{540u};                   ///< Alto interno del render target HDR.
    uint32_t maxAnisotropy{4u};                       ///< Factor máximo de filtrado anisotrópico.
    uint32_t maxInstancedBatch{1000u};                ///< Máximo de instancias por lote instanciado.
    uint32_t maxActivePointLights{4u};                ///< Máximo de luces puntuales activas simultáneas.
    uint32_t raymarchMaxSteps{32u};                   ///< Máximo de pasos de raymarching volumétrico.
    uint32_t maxSmpWorkers{2u};                       ///< Número máximo de trabajadores SMP.
    uint32_t l1CacheLineBytes{32u};                   ///< Tamaño de línea de caché L1 en bytes.
    float lodDistanceBias{0.25f};                     ///< Sesgo de distancia para selección de LOD.
    bool allowFullResHDR{false};                      ///< Permite HDR a resolución nativa completa.
    bool supportsComputeShaders{false};               ///< Indica soporte de Compute Shaders.
    bool supportsFatGBufferDeferred{false};           ///< Indica soporte de G-Buffer diferido amplio.
};

/**
 * @brief Consulta estática en tiempo de compilación de capacidades y perfiles por Tier.
 */
struct PlatformCapabilities {
    /// @brief Devuelve el Tier de calidad nativo por defecto para la plataforma compilada.
    /// @return Tier0_ConsoleWiiU en Wii U o Tier1_PCStandard en escritorio.
    [[nodiscard]] static constexpr QualityTier GetNativeDefaultTier() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return QualityTier::Tier0_ConsoleWiiU;
#else
        return QualityTier::Tier1_PCStandard;
#endif
    }

    /// @brief Devuelve el backend SIMD compilado para la arquitectura actual.
    /// @return SimdBackend activo.
    [[nodiscard]] static constexpr SimdBackend GetCompiledSimdBackend() noexcept {
#if (defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__)) && !defined(__WIIU__) && !defined(__wiiu__)
        return SimdBackend::X64_SSE2;
#else
        return SimdBackend::ScalarOrPairedSinglePPC;
#endif
    }

    /**
     * @brief Obtiene el perfil de presupuestos asociado a un Tier de calidad.
     * @param tier Tier de calidad a consultar.
     * @return Estructura TierBudgetProfile con los límites del perfil.
     */
    [[nodiscard]] static constexpr TierBudgetProfile GetProfile(QualityTier tier) noexcept {
        switch (tier) {
            case QualityTier::Tier0_ConsoleWiiU:
                return TierBudgetProfile{
                    QualityTier::Tier0_ConsoleWiiU,
                    "Tier0_WiiU_Latte",
                    1024u,
                    1u,
                    960u,
                    540u,
                    4u,
                    1000u,
                    4u,
                    32u,
                    2u,
                    32u,
                    0.25f,
                    false,
                    false, // Latte R700 no expone Compute Shaders SSBO/UAV en GX2
                    false  // 32 MB eDRAM MEM1 impide Fat G-Buffer Deferred
                };
            case QualityTier::Tier1_PCStandard:
                return TierBudgetProfile{
                    QualityTier::Tier1_PCStandard,
                    "Tier1_PC_OpenGL33",
                    2048u,
                    3u,
                    1280u,
                    720u,
                    16u,
                    4096u,
                    8u,
                    64u,
                    4u,
                    64u,
                    0.0f,
                    true,
                    false, // OpenGL 3.3 Core tampoco expone Compute Shaders (GL 4.3)
                    true   // VRAM dedicada permite multiples FBOs fuera de restriccion 32 MB eDRAM
                };
        }
        return TierBudgetProfile{};
    }
};

} // namespace Neleo
