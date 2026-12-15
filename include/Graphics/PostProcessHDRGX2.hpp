#pragma once

/**
 * @file PostProcessHDRGX2.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de PostProcessHDRGX2.
 */

#include "Core/Config/PlatformTier.hpp"
#include "Graphics/CinematicPostPassGX2.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/RHI/RenderTargetGX2.hpp"
#include "Graphics/SSAOPassGX2.hpp"
#include <array>
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/surface.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo::Graphics {

enum class ToneMapOperator : uint8_t {
    NoneClamp = 0u,
    Reinhard  = 1u,
    ACES      = 2u
};

struct PostProcessHDRSettings {
    ToneMapOperator toneMap{ToneMapOperator::ACES};
    float exposure{1.05f};
    float bloomThreshold{1.05f};
    float bloomIntensity{0.85f};
    float vignetteStrength{0.35f};
    bool bloomEnabled{true};
    bool gammaEnabled{true};
    bool fxaaEnabled{false};
    bool lutEnabled{false};
    float lutStrength{0.0f};
    ColorLUTPreset lutPreset{ColorLUTPreset::Neutral};
    bool ssaoEnabled{false};
    bool ssaoDebugView{false};
    float ssaoIntensity{1.0f};
    float ssaoRadius{0.55f};
    bool karisBloom{true};
    bool dofEnabled{false};
    float dofFocusDist{8.0f};
    float dofFocusRange{6.0f};
    float dofMaxBlur{1.5f};
    bool motionBlurEnabled{false};
    float motionBlurStrength{0.65f};
    Matrix4x4 invViewProj{};
    Matrix4x4 prevViewProj{};
    bool hasPrevViewProj{false};
    bool godRaysEnabled{false};
    float sunScreenX{0.5f};
    float sunScreenY{0.35f};
    float godRaysDensity{0.85f};
    float godRaysIntensity{0.55f};
    bool sunInFront{true};
    bool sobelOutlineEnabled{false};
    float sobelStrength{0.85f};
    float sobelDepthThreshold{0.18f};
    float cameraNear{0.20f};
    float cameraFar{120.0f};
    float cameraFovYRad{1.04719755f};
};

/**
 * @brief Pipeline reutilizable de Post-Procesado HDR + Bloom Multipase para AMD Latte GX2.
 *
 * Encadena:
 * 1. Escena HDR en RenderTargetGX2 (1280x720 RGBA16_Float + Depth D32F).
 * 2. Bright-Pass HDR (320x180 RGBA16_Float).
 * 3. Blur Gaussiano separable 9-tap H -> V (320x180 RGBA16_Float).
 * 4. Composite final en framebuffer TV (Tone Mapping ACES/Reinhard/OFF + Exposición + Vignette + sRGB Gamma).
 */
class PostProcessHDRGX2 {
public:
    PostProcessHDRGX2() noexcept = default;
    ~PostProcessHDRGX2() { Shutdown(); }

    PostProcessHDRGX2(const PostProcessHDRGX2&) = delete;
    PostProcessHDRGX2& operator=(const PostProcessHDRGX2&) = delete;
    PostProcessHDRGX2(PostProcessHDRGX2&&) = delete;
    PostProcessHDRGX2& operator=(PostProcessHDRGX2&&) = delete;

    [[nodiscard]] bool Initialize(uint32_t width = 1280u, uint32_t height = 720u);
    [[nodiscard]] bool InitializeForActiveTier();
    [[nodiscard]] bool ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded = false);
    void Shutdown();

    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }
    [[nodiscard]] bool HasAllSamplerSlots() const noexcept { return m_initialized && m_hasReflectedSamplers; }
    [[nodiscard]] bool IsFXAAReady() const noexcept { return m_initialized && m_ldrRT.IsReady() && m_fxaaReady; }
    [[nodiscard]] bool IsSSAOReady() const noexcept { return m_initialized && m_ssaoPass.IsReady() && m_hdrRT.HasSampleableDepth(); }
    [[nodiscard]] bool IsCinematicPassReady() const noexcept { return m_initialized && m_cinematicPass.IsReady() && m_hdrRT.HasSampleableDepth(); }
    [[nodiscard]] bool HasColorLUTs() const noexcept { return m_initialized && m_lutReady; }
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_width; }
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }
    [[nodiscard]] RenderTargetGX2& GetHDRRenderTarget() noexcept { return m_hdrRT; }
    [[nodiscard]] const RenderTargetGX2& GetHDRRenderTarget() const noexcept { return m_hdrRT; }
    [[nodiscard]] const RenderTargetGX2& GetBloomPingRenderTarget() const noexcept { return m_bloomPingRT; }
    [[nodiscard]] const RenderTargetGX2& GetBloomPongRenderTarget() const noexcept { return m_bloomPongRT; }
    [[nodiscard]] const RenderTargetGX2& GetLDRRenderTarget() const noexcept { return m_ldrRT; }
    [[nodiscard]] const SSAOPassGX2& GetSSAOPass() const noexcept { return m_ssaoPass; }
    [[nodiscard]] const CinematicPostPassGX2& GetCinematicPostPass() const noexcept { return m_cinematicPass; }

#if defined(__WIIU__) || defined(__wiiu__)
    [[nodiscard]] bool BeginHDRScenePass(float clearR = 0.02f,
                                         float clearG = 0.03f,
                                         float clearB = 0.05f,
                                         float clearA = 1.0f);

    void EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                   GX2ContextState* restoreContext,
                                   GX2ColorBuffer* restoreColor,
                                   GX2DepthBuffer* restoreDepth,
                                   uint32_t restoreWidth = 1280u,
                                   uint32_t restoreHeight = 720u);
#else
    [[nodiscard]] bool BeginHDRScenePass(float clearR = 0.02f,
                                         float clearG = 0.03f,
                                         float clearB = 0.05f,
                                         float clearA = 1.0f);

    void EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                   void* restoreContext,
                                   void* restoreColor,
                                   void* restoreDepth,
                                   uint32_t restoreWidth = 1280u,
                                   uint32_t restoreHeight = 720u);
#endif

private:
    bool InitShaderAndQuad();
    bool InitColorLUTs();
#if defined(__WIIU__) || defined(__wiiu__)
    void DrawFullscreenPass(const float postData[16],
                            GX2Texture* sceneTex,
                            GX2Texture* bloomTex,
                            GX2Texture* ssaoTex = nullptr,
                            GX2Texture* godRaysTex = nullptr);
    void DrawFXAAPass(const float fxaaData[8],
                      GX2Texture* ldrTex,
                      GX2Texture* lutTex);
#endif

    bool m_initialized{false};
    bool m_hasReflectedSamplers{false};
    bool m_fxaaReady{false};
    bool m_lutReady{false};
    uint32_t m_width{1280u};
    uint32_t m_height{720u};
    int32_t m_sceneTexSlot{-1};
    int32_t m_bloomTexSlot{-1};
    int32_t m_ssaoTexSlot{-1};
    int32_t m_godRaysTexSlot{-1};
    int32_t m_fxaaSceneSlot{-1};
    int32_t m_fxaaLutSlot{-1};

    RenderTargetGX2 m_hdrRT;
    RenderTargetGX2 m_bloomPingRT;
    RenderTargetGX2 m_bloomPongRT;
    RenderTargetGX2 m_ldrRT;
    SSAOPassGX2 m_ssaoPass;
    CinematicPostPassGX2 m_cinematicPass;
    std::array<GX2Texture, 4> m_lutTextures{};

#if defined(__WIIU__) || defined(__wiiu__)
    GX2VertexShader* m_vs{nullptr};
    void* m_vsProgram{nullptr};
    GX2PixelShader* m_ps{nullptr};
    void* m_psProgram{nullptr};
    GX2PixelShader* m_fxaaPs{nullptr};
    void* m_fxaaPsProgram{nullptr};
    GX2FetchShader m_fs{};
    void* m_fsProgram{nullptr};
    GX2Sampler m_linearClampSampler{};
    GX2RBuffer m_quadVBO{};
    bool m_quadCreated{false};
#else
    uint32_t m_postProgram{0u};
    uint32_t m_fxaaProgram{0u};
    uint32_t m_fullscreenVao{0u};
    int32_t m_sceneTexLoc{-1};
    int32_t m_bloomTexLoc{-1};
    int32_t m_ssaoTexLoc{-1};
    int32_t m_godRaysTexLoc{-1};
    int32_t m_postDataLoc{-1};
    int32_t m_fxaaSceneLoc{-1};
    int32_t m_fxaaLutLoc{-1};
    int32_t m_fxaaDataLoc{-1};
#endif
};

} // namespace Neleo::Graphics
