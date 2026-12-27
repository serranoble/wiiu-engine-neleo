#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/PostProcessHDRShaderBinary.hpp"
#include "Graphics/PostProcessFXAAShaderBinary.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Core/AssetManager.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/MemoryManager.hpp"
#include <algorithm>
#include <cstring>
#include <vector>

#if defined(__WIIU__) || defined(__wiiu__)
#include "Core/Window.hpp"
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/state.h>
#include <gx2/utils.h>
#include <gx2r/draw.h>
#include <gfd.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo::Graphics {

bool PostProcessHDRGX2::InitializeForActiveTier() {
    return ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile(), true);
}

bool PostProcessHDRGX2::ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded) {
    const uint32_t targetW = std::clamp(profile.hdrRenderWidth, 64u, 1920u);
    const uint32_t targetH = std::clamp(profile.hdrRenderHeight, 64u, 1080u);
    if (!m_initialized && !initializeIfNeeded) {
        m_width = targetW;
        m_height = targetH;
        return true;
    }
    if (m_initialized && m_width == targetW && m_height == targetH) {
        return true;
    }
    // Shutdown() invocado dentro de Initialize() drena GX2DrawDone() bajo guarda completa ProcUI/Window
    return Initialize(targetW, targetH, m_hdrColorFormat);
}

bool PostProcessHDRGX2::Initialize(uint32_t width, uint32_t height, RenderTargetFormat hdrColorFormat) {
    if (m_initialized && m_width == width && m_height == height && m_hdrColorFormat == hdrColorFormat) {
        return true;
    }
    Shutdown();

    if (width < 64u || height < 64u || width > 1920u || height > 1080u) {
        return false;
    }
    m_width = width;
    m_height = height;
    m_hdrColorFormat = hdrColorFormat;

    // Alinear dimensiones de Bloom a múltiplos de 32 (evita macro-tiles parciales en RGBA16F/R11G11B10F en Latte/Cemu)
    const uint32_t rawBloomW = (width >= 256u) ? (width / 4u) : 64u;
    const uint32_t rawBloomH = (height >= 256u) ? (height / 4u) : 64u;
    const uint32_t bloomW = (rawBloomW + 31u) & ~31u;
    const uint32_t bloomH = (rawBloomH + 31u) & ~31u;

    if (!m_hdrRT.Initialize(m_width, m_height, "PostFX_HDR_RT", m_hdrColorFormat, true, true) ||
        !m_bloomPingRT.Initialize(bloomW, bloomH, "PostFX_BloomPing_RT", m_hdrColorFormat, false) ||
        !m_bloomPongRT.Initialize(bloomW, bloomH, "PostFX_BloomPong_RT", m_hdrColorFormat, false) ||
        !m_ldrRT.Initialize(m_width, m_height, "PostFX_LDR_RT", RenderTargetFormat::RGBA8_UNorm, false) ||
        !m_ssaoPass.Initialize(m_width, m_height) ||
        !m_cinematicPass.Initialize(m_width, m_height) ||
        !InitColorLUTs() ||
        !InitShaderAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool PostProcessHDRGX2::InitColorLUTs() {
    static constexpr ColorLUTPreset kPresets[4] = {
        ColorLUTPreset::Neutral,
        ColorLUTPreset::WarmCinematic,
        ColorLUTPreset::CoolNoir,
        ColorLUTPreset::Vivid
    };
    static constexpr const char* kLabels[4] = {
        "PostFX_LUT_Neutral",
        "PostFX_LUT_Warm",
        "PostFX_LUT_Cool",
        "PostFX_LUT_Vivid"
    };
    for (size_t i = 0u; i < m_lutTextures.size(); ++i) {
        if (!TextureLoaderGX2::CreateProceduralColorLUT(m_lutTextures[i], kPresets[i], kLabels[i])) {
            m_lutReady = false;
            return false;
        }
    }
    m_lutReady = true;
    return true;
}

bool PostProcessHDRGX2::InitShaderAndQuad() {
#if defined(__WIIU__) || defined(__wiiu__)
    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/postprocess_hdr_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(POSTPROCESS_HDR_GX2_GSH_DATA,
                          POSTPROCESS_HDR_GX2_GSH_DATA + POSTPROCESS_HDR_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) {
        return false;
    }

    m_vs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "PostHDR_VS_Hdr"));
    m_vsProgram = MemoryManager::Instance().AllocAligned(256u, vsProgSize, MemoryTag::ShaderProgram, "PostHDR_VS_Prog");
    m_ps        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "PostHDR_PS_Hdr"));
    m_psProgram = MemoryManager::Instance().AllocAligned(256u, psProgSize, MemoryTag::ShaderProgram, "PostHDR_PS_Prog");

    if (!m_vs || !m_vsProgram || !m_ps || !m_psProgram ||
        !GFDGetVertexShader(m_vs, m_vsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_ps, m_psProgram, 0, shaderData.data())) {
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_vsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_psProgram, psProgSize);

    // Reflexión dinámica de slots TMU (uSceneHDR, uBloomTex, uSsaoTex y uGodRaysTex)
    m_sceneTexSlot   = -1;
    m_bloomTexSlot   = -1;
    m_ssaoTexSlot    = -1;
    m_godRaysTexSlot = -1;
    if (m_ps->samplerVarCount > 0u && m_ps->samplerVars != nullptr) {
        for (uint32_t i = 0u; i < m_ps->samplerVarCount; ++i) {
            const auto& sv = m_ps->samplerVars[i];
            if (!sv.name) continue;
            if (std::strcmp(sv.name, "uSceneHDR") == 0) {
                m_sceneTexSlot = static_cast<int32_t>(sv.location);
            } else if (std::strcmp(sv.name, "uBloomTex") == 0) {
                m_bloomTexSlot = static_cast<int32_t>(sv.location);
            } else if (std::strcmp(sv.name, "uSsaoTex") == 0) {
                m_ssaoTexSlot = static_cast<int32_t>(sv.location);
            } else if (std::strcmp(sv.name, "uGodRaysTex") == 0) {
                m_godRaysTexSlot = static_cast<int32_t>(sv.location);
            }
        }
    }
    m_hasReflectedSamplers = (m_sceneTexSlot >= 0 && m_bloomTexSlot >= 0);
    if (m_sceneTexSlot < 0)   m_sceneTexSlot   = 0;
    if (m_bloomTexSlot < 0)   m_bloomTexSlot   = 1;
    if (m_ssaoTexSlot < 0)    m_ssaoTexSlot    = 2;
    if (m_godRaysTexSlot < 0) m_godRaysTexSlot = 3;

    GX2AttribStream attrs[2]{};
    attrs[0].location   = 0u;
    attrs[0].buffer     = 0u;
    attrs[0].offset     = 0u;
    attrs[0].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[0].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[0].aluDivisor = 0u;
    attrs[0].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    attrs[1].location   = 1u;
    attrs[1].buffer     = 0u;
    attrs[1].offset     = 2u * sizeof(float);
    attrs[1].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[1].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[1].aluDivisor = 0u;
    attrs[1].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(2u, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_fsProgram = MemoryManager::Instance().AllocAligned(256u, fsSize, MemoryTag::ShaderProgram, "PostHDR_FS_Prog");
    if (!m_fsProgram) return false;

    GX2InitFetchShaderEx(&m_fs, static_cast<uint8_t*>(m_fsProgram), 2u, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_fsProgram, fsSize);

    GX2InitSampler(&m_linearClampSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerXYFilter(&m_linearClampSampler, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_linearClampSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_linearClampSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_linearClampSampler, 0.0f, 0.0f, 0.0f);

    // Quad fullscreen en TRIANGLE_STRIP (GX2: y=+1 es arriba -> v=0; y=-1 es abajo -> v=1)
    static constexpr float kQuadVerts[16] = {
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f
    };

    std::memset(&m_quadVBO, 0, sizeof(m_quadVBO));
    m_quadVBO.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER | GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ);
    m_quadVBO.elemSize = 4u * sizeof(float);
    m_quadVBO.elemCount = 4u;
    if (!GX2RCreateBuffer(&m_quadVBO)) {
        return false;
    }
    void* mapped = GX2RLockBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
    if (!mapped) {
        GX2RDestroyBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
        return false;
    }
    std::memcpy(mapped, kQuadVerts, sizeof(kQuadVerts));
    GX2RUnlockBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
    m_quadCreated = true;

    // Cargar Pixel Shader especializado FXAA 3.11 Lite + Color LUT (reutiliza m_vs y m_fs)
    std::vector<uint8_t> fxaaShaderData;
    if (!AssetManager::LoadBinaryFile("shaders/postprocess_fxaa_gx2.gsh", fxaaShaderData) || fxaaShaderData.empty()) {
        fxaaShaderData.assign(POSTPROCESS_FXAA_GX2_GSH_DATA,
                              POSTPROCESS_FXAA_GX2_GSH_DATA + POSTPROCESS_FXAA_GX2_GSH_SIZE);
    }
    if (!fxaaShaderData.empty()) {
        const uint32_t fxaaPsHdrSize  = GFDGetPixelShaderHeaderSize(0, fxaaShaderData.data());
        const uint32_t fxaaPsProgSize = GFDGetPixelShaderProgramSize(0, fxaaShaderData.data());
        if (fxaaPsHdrSize > 0u && fxaaPsProgSize > 0u) {
            m_fxaaPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(fxaaPsHdrSize, MemoryTag::ShaderProgram, "PostFXAA_PS_Hdr"));
            m_fxaaPsProgram = MemoryManager::Instance().AllocAligned(256u, fxaaPsProgSize, MemoryTag::ShaderProgram, "PostFXAA_PS_Prog");
            if (m_fxaaPs && m_fxaaPsProgram &&
                GFDGetPixelShader(m_fxaaPs, m_fxaaPsProgram, 0, fxaaShaderData.data())) {
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_fxaaPsProgram, fxaaPsProgSize);
                m_fxaaSceneSlot = -1;
                m_fxaaLutSlot = -1;
                if (m_fxaaPs->samplerVarCount > 0u && m_fxaaPs->samplerVars != nullptr) {
                    for (uint32_t i = 0u; i < m_fxaaPs->samplerVarCount; ++i) {
                        const auto& sv = m_fxaaPs->samplerVars[i];
                        if (!sv.name) continue;
                        if (std::strcmp(sv.name, "uLdrScene") == 0) {
                            m_fxaaSceneSlot = static_cast<int32_t>(sv.location);
                        } else if (std::strcmp(sv.name, "uColorLUT") == 0) {
                            m_fxaaLutSlot = static_cast<int32_t>(sv.location);
                        }
                    }
                }
                if (m_fxaaSceneSlot < 0) m_fxaaSceneSlot = 0;
                if (m_fxaaLutSlot < 0)   m_fxaaLutSlot   = 1;
                m_fxaaReady = true;
            }
        }
    }
#else
    m_sceneTexSlot = 0;
    m_bloomTexSlot = 1;
    m_fxaaSceneSlot = 0;
    m_fxaaLutSlot = 1;
    m_hasReflectedSamplers = true;
    m_fxaaReady = true;
#endif
    return true;
}

void PostProcessHDRGX2::Shutdown() {
#if defined(__WIIU__) || defined(__wiiu__)
    const bool hasGpu = m_quadCreated || m_vs || m_vsProgram || m_ps || m_psProgram ||
                        m_fxaaPs || m_fxaaPsProgram || m_fsProgram ||
                        m_hdrRT.IsReady() || m_bloomPingRT.IsReady() || m_bloomPongRT.IsReady() ||
                        m_ldrRT.IsReady() || m_lutReady;
    if (hasGpu && ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }

    if (m_quadCreated) {
        GX2RDestroyBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_quadVBO, 0, sizeof(m_quadVBO));
        m_quadCreated = false;
    }
    if (m_vs)            { void* raw = m_vs; MemoryManager::Instance().Free(raw); m_vs = nullptr; }
    if (m_vsProgram)     { MemoryManager::Instance().FreeAligned(m_vsProgram); m_vsProgram = nullptr; }
    if (m_ps)            { void* raw = m_ps; MemoryManager::Instance().Free(raw); m_ps = nullptr; }
    if (m_psProgram)     { MemoryManager::Instance().FreeAligned(m_psProgram); m_psProgram = nullptr; }
    if (m_fxaaPs)        { void* raw = m_fxaaPs; MemoryManager::Instance().Free(raw); m_fxaaPs = nullptr; }
    if (m_fxaaPsProgram) { MemoryManager::Instance().FreeAligned(m_fxaaPsProgram); m_fxaaPsProgram = nullptr; }
    if (m_fsProgram)     { MemoryManager::Instance().FreeAligned(m_fsProgram); m_fsProgram = nullptr; }
#endif
    for (auto& lut : m_lutTextures) {
        TextureLoaderGX2::DestroyTexture(lut);
    }
    m_lutReady = false;
    m_fxaaReady = false;
    m_fxaaSceneSlot = -1;
    m_fxaaLutSlot = -1;
    m_cinematicPass.Shutdown();
    m_ssaoPass.Shutdown();
    m_ldrRT.Shutdown();
    m_bloomPongRT.Shutdown();
    m_bloomPingRT.Shutdown();
    m_hdrRT.Shutdown();
    m_hasReflectedSamplers = false;
    m_sceneTexSlot = -1;
    m_bloomTexSlot = -1;
    m_ssaoTexSlot = -1;
    m_godRaysTexSlot = -1;
    m_initialized = false;
}

#if defined(__WIIU__) || defined(__wiiu__)
bool PostProcessHDRGX2::BeginHDRScenePass(float clearR, float clearG, float clearB, float clearA) {
    if (!m_initialized) return false;
    return m_hdrRT.BeginPass(clearR, clearG, clearB, clearA, 1.0f);
}

void PostProcessHDRGX2::DrawFullscreenPass(const float postData[16],
                                           GX2Texture* sceneTex,
                                           GX2Texture* bloomTex,
                                           GX2Texture* ssaoTex,
                                           GX2Texture* godRaysTex) {
    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetFetchShader(&m_fs);
    GX2SetVertexShader(m_vs);
    GX2SetPixelShader(m_ps);

    alignas(256) float alignedData[16];
    std::memcpy(alignedData, postData, sizeof(alignedData));
    GX2SetPixelUniformReg(0u, 16u, alignedData);

    if (sceneTex && m_sceneTexSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_sceneTexSlot);
        GX2SetPixelTexture(sceneTex, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }
    if (bloomTex && m_bloomTexSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_bloomTexSlot);
        GX2SetPixelTexture(bloomTex, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }
    GX2Texture* safeSsao = ssaoTex ? ssaoTex : sceneTex;
    if (safeSsao && m_ssaoTexSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_ssaoTexSlot);
        GX2SetPixelTexture(safeSsao, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }
    GX2Texture* safeRays = godRaysTex ? godRaysTex : sceneTex;
    if (safeRays && m_godRaysTexSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_godRaysTexSlot);
        GX2SetPixelTexture(safeRays, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }

    RHIPipelineCache::Instance().BindState(
        RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));

    GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
    GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
}

void PostProcessHDRGX2::DrawFXAAPass(const float fxaaData[8],
                                     GX2Texture* ldrTex,
                                     GX2Texture* lutTex) {
    if (!m_fxaaPs) return;

    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetFetchShader(&m_fs);
    GX2SetVertexShader(m_vs);
    GX2SetPixelShader(m_fxaaPs);

    alignas(256) float alignedData[8];
    std::memcpy(alignedData, fxaaData, sizeof(alignedData));
    GX2SetPixelUniformReg(0u, 8u, alignedData);

    GX2Texture* safeLdr = ldrTex ? ldrTex : m_hdrRT.GetColorTexture();
    GX2Texture* safeLut = lutTex ? lutTex : safeLdr;

    if (safeLdr && m_fxaaSceneSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_fxaaSceneSlot);
        GX2SetPixelTexture(safeLdr, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }
    if (safeLut && m_fxaaLutSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(m_fxaaLutSlot);
        GX2SetPixelTexture(safeLut, slot);
        GX2SetPixelSampler(&m_linearClampSampler, slot);
    }

    RHIPipelineCache::Instance().BindState(
        RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));

    GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
    GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
}

void PostProcessHDRGX2::EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                                  GX2ContextState* restoreContext,
                                                  GX2ColorBuffer* restoreColor,
                                                  GX2DepthBuffer* restoreDepth,
                                                  uint32_t restoreWidth,
                                                  uint32_t restoreHeight) {
    if (!m_initialized) return;

    m_hdrRT.FlushForSampling();

    const float bloomTexelX = 1.0f / static_cast<float>(m_bloomPingRT.GetWidth());
    const float bloomTexelY = 1.0f / static_cast<float>(m_bloomPingRT.GetHeight());

    float postData[16]{};
    postData[1]  = static_cast<float>(settings.toneMap);
    postData[2]  = settings.exposure;
    postData[3]  = settings.bloomIntensity;
    postData[4]  = bloomTexelX;
    postData[5]  = bloomTexelY;
    postData[6]  = settings.bloomThreshold;
    postData[7]  = settings.gammaEnabled ? 1.0f : 0.0f;
    postData[8]  = settings.vignetteStrength;
    postData[9]  = settings.bloomEnabled ? 1.0f : 0.0f;

    const bool ssaoActive = (settings.ssaoEnabled || settings.ssaoDebugView) &&
                            m_ssaoPass.IsReady() && m_hdrRT.HasSampleableDepth();
    if (ssaoActive) {
        const float aspect = static_cast<float>(std::max(1u, m_width)) / static_cast<float>(std::max(1u, m_height));
        m_ssaoPass.Execute(m_hdrRT.GetDepthTexture(),
                           settings.cameraFovYRad, aspect,
                           settings.cameraNear, settings.cameraFar,
                           settings.ssaoRadius, settings.ssaoIntensity);
    }
    postData[11] = ssaoActive ? settings.ssaoIntensity : 0.0f;
    postData[12] = (ssaoActive && settings.ssaoDebugView) ? 1.0f : 0.0f;
    postData[13] = settings.karisBloom ? 1.0f : 0.0f;

    // 0b. Pases cinematográficos opcionales (DoF, Motion Blur, God Rays, Sobel Outlines)
    CinematicPostParams cinParams{};
    cinParams.dofEnabled          = settings.dofEnabled;
    cinParams.dofFocusDist        = settings.dofFocusDist;
    cinParams.dofFocusRange       = settings.dofFocusRange;
    cinParams.dofMaxBlur          = settings.dofMaxBlur;
    cinParams.motionBlurEnabled   = settings.motionBlurEnabled;
    cinParams.motionBlurStrength  = settings.motionBlurStrength;
    cinParams.invViewProj         = settings.invViewProj;
    cinParams.prevViewProj        = settings.prevViewProj;
    cinParams.hasPrevViewProj     = settings.hasPrevViewProj;
    cinParams.godRaysEnabled      = settings.godRaysEnabled;
    cinParams.sunScreenX          = settings.sunScreenX;
    cinParams.sunScreenY          = settings.sunScreenY;
    cinParams.godRaysDensity      = settings.godRaysDensity;
    cinParams.godRaysIntensity    = settings.godRaysIntensity;
    cinParams.sunInFront          = settings.sunInFront;
    cinParams.sobelOutlineEnabled = settings.sobelOutlineEnabled;
    cinParams.sobelStrength       = settings.sobelStrength;
    cinParams.sobelDepthThreshold = settings.sobelDepthThreshold;
    cinParams.cameraNear            = settings.cameraNear;
    cinParams.cameraFar             = settings.cameraFar;
    cinParams.atmosphericFogEnabled = settings.atmosphericFogEnabled;
    cinParams.fogColor              = settings.fogColor;
    cinParams.fogSunColor           = settings.fogSunColor;
    cinParams.fogSunDir             = settings.fogSunDir;
    cinParams.fogCamPos             = settings.fogCamPos;
    cinParams.fogDensity            = settings.fogDensity;
    cinParams.fogStartDist          = settings.fogStartDist;
    cinParams.fogBaseHeight         = settings.fogBaseHeight;
    cinParams.fogHeightFalloff      = settings.fogHeightFalloff;
    cinParams.fogSunScatter         = settings.fogSunScatter;
    cinParams.fogMaxOpacity         = settings.fogMaxOpacity;
    cinParams.aerialExtinction      = settings.aerialExtinction;
    cinParams.aerialStartDist       = settings.aerialStartDist;
    cinParams.aerialScaleHeight     = settings.aerialScaleHeight;
    cinParams.mistDensity           = settings.mistDensity;
    cinParams.mistBaseHeight        = settings.mistBaseHeight;
    cinParams.mistFalloff           = settings.mistFalloff;

    GX2Texture* activeHdrTex = const_cast<GX2Texture*>(m_cinematicPass.Execute(
        m_hdrRT.GetColorTexture(),
        m_hdrRT.HasSampleableDepth() ? m_hdrRT.GetDepthTexture() : nullptr,
        cinParams));
    if (!activeHdrTex) {
        activeHdrTex = m_hdrRT.GetColorTexture();
    }
    const bool godRaysActive = settings.godRaysEnabled && m_cinematicPass.IsGodRaysReady() && m_hdrRT.HasSampleableDepth();
    GX2Texture* godRaysTex   = godRaysActive ? const_cast<GX2Texture*>(m_cinematicPass.GetGodRaysTexture()) : activeHdrTex;
    postData[14] = godRaysActive ? settings.godRaysIntensity : 0.0f;

    // 1. Pases de Bloom Kawase 2D Isotrópico (Bright-Pass Karis -> Kawase r=1.5 -> Kawase r=2.75)
    if (settings.bloomEnabled) {
        if (m_bloomPingRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 0.0f; // BrightPass
            DrawFullscreenPass(postData, activeHdrTex, activeHdrTex, nullptr, godRaysTex);
            m_bloomPingRT.FlushForSampling();
        }
        if (m_bloomPongRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 1.0f;  // Kawase 2D Pass 1
            postData[10] = 1.5f; // uPostData[2].z = kawaseOffset
            DrawFullscreenPass(postData, m_bloomPingRT.GetColorTexture(), m_bloomPingRT.GetColorTexture());
            m_bloomPongRT.FlushForSampling();
        }
        if (m_bloomPingRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 1.0f;   // Kawase 2D Pass 2
            postData[10] = 2.75f; // uPostData[2].z = kawaseOffset
            DrawFullscreenPass(postData, m_bloomPongRT.GetColorTexture(), m_bloomPongRT.GetColorTexture());
            m_bloomPingRT.FlushForSampling();
        }
    }

    // 2. Restaurar framebuffer principal TV (1280x720) o encadenar Composite -> LDR -> FXAA/LUT -> TV
    GX2Texture* bloomTex = settings.bloomEnabled ? m_bloomPingRT.GetColorTexture() : activeHdrTex;
    GX2Texture* ssaoTex  = ssaoActive ? m_ssaoPass.GetAOTexture() : activeHdrTex;
    const bool lutActive = settings.lutEnabled && (settings.lutStrength > 0.001f) && m_lutReady;
    const bool runFxaaOrLut = (settings.fxaaEnabled || lutActive) && m_ldrRT.IsReady() && m_fxaaReady && (m_fxaaPs != nullptr);

    if (runFxaaOrLut && m_ldrRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
        postData[0] = 3.0f; // Composite HDR -> LDR RGBA8
        DrawFullscreenPass(postData, activeHdrTex, bloomTex, ssaoTex, godRaysTex);
        m_ldrRT.FlushForSampling();

        m_hdrRT.EndPass(restoreContext, restoreColor, restoreDepth, restoreWidth, restoreHeight);

        const float fxaaData[8] = {
            1.0f / static_cast<float>(std::max(1u, m_width)),
            1.0f / static_cast<float>(std::max(1u, m_height)),
            settings.fxaaEnabled ? 1.0f : 0.0f,
            lutActive ? std::clamp(settings.lutStrength, 0.0f, 1.0f) : 0.0f,
            0.0312f, // edgeThresholdMin
            0.125f,  // edgeThreshold
            0.75f,   // subpixQuality
            16.0f
        };
        const size_t lutIdx = std::min<size_t>(static_cast<size_t>(settings.lutPreset), m_lutTextures.size() - 1u);
        DrawFXAAPass(fxaaData, m_ldrRT.GetColorTexture(), &m_lutTextures[lutIdx]);
        return;
    }

    m_hdrRT.EndPass(restoreContext, restoreColor, restoreDepth, restoreWidth, restoreHeight);

    postData[0] = 3.0f; // Composite directo
    DrawFullscreenPass(postData, activeHdrTex, bloomTex, ssaoTex, godRaysTex);
}
#endif

} // namespace Neleo::Graphics
