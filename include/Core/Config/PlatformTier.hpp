#pragma once

/**
 * @file PlatformTier.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de PlatformTier.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 1.5 / 5.3] Nivel de capacidades multiplataforma del motor.
 *
 * Permite ajustar presupuestos de renderizado, SMP y cachés según el hardware
 * o emular el presupuesto de consola desde PC para validar paridad visual y de fill-rate.
 */
enum class QualityTier : uint8_t {
    Tier0_ConsoleWiiU = 0, // IBM Espresso PPC750CL 3-Core, AMD Latte R700 GX2, 32 MB eDRAM MEM1
    Tier1_PCStandard  = 1  // PC Windows x64 / ROG Ally: OpenGL 3.3 Core, Multi-Core x64 SSE2+, VRAM dedicada
};

/**
 * @brief [Jason Gregory Cap. 4.7] Backend vectorial compilado para la arquitectura destino.
 */
enum class SimdBackend : uint8_t {
    ScalarOrPairedSinglePPC = 0,
    X64_SSE2                = 1
};

/**
 * @brief Descriptor inmutable de presupuestos y límites por Tier de hardware.
 */
struct TierBudgetProfile {
    QualityTier tier{QualityTier::Tier0_ConsoleWiiU};
    const char* tierName{"Tier0_WiiU_Latte"};
    uint32_t shadowMapResolution{1024u};
    uint32_t csmCascadeCount{1u};
    uint32_t hdrRenderWidth{960u};
    uint32_t hdrRenderHeight{540u};
    uint32_t maxAnisotropy{4u};
    uint32_t maxInstancedBatch{1000u};
    uint32_t maxActivePointLights{4u};
    uint32_t raymarchMaxSteps{32u};
    uint32_t maxSmpWorkers{2u};
    uint32_t l1CacheLineBytes{32u};
    float lodDistanceBias{0.25f};
    bool allowFullResHDR{false};
    bool supportsComputeShaders{false};
    bool supportsFatGBufferDeferred{false};
};

/**
 * @brief Consulta estática en tiempo de compilación de capacidades y perfiles por Tier.
 */
struct PlatformCapabilities {
    [[nodiscard]] static constexpr QualityTier GetNativeDefaultTier() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return QualityTier::Tier0_ConsoleWiiU;
#else
        return QualityTier::Tier1_PCStandard;
#endif
    }

    [[nodiscard]] static constexpr SimdBackend GetCompiledSimdBackend() noexcept {
#if (defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__)) && !defined(__WIIU__) && !defined(__wiiu__)
        return SimdBackend::X64_SSE2;
#else
        return SimdBackend::ScalarOrPairedSinglePPC;
#endif
    }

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
