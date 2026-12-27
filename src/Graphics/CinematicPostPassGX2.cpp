#include "Graphics/CinematicPostPassGX2.hpp"
#include "Graphics/PostProcessDoFShaderBinary.hpp"
#include "Graphics/PostProcessMBlurShaderBinary.hpp"
#include "Graphics/PostProcessGodRaysShaderBinary.hpp"
#include "Graphics/PostProcessSobelShaderBinary.hpp"
#include "Graphics/PostProcessAtmoFogShaderBinary.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Core/AssetManager.hpp"
#include "Core/MemoryManager.hpp"
#include <algorithm>
#include <cmath>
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

namespace {

#if defined(__WIIU__) || defined(__wiiu__)
bool LoadPixelShader(const char* assetPath,
                     const uint8_t* embeddedData,
                     size_t embeddedSize,
                     const char* hdrTag,
                     const char* progTag,
                     GX2PixelShader*& outPs,
                     void*& outProg) {
    std::vector<uint8_t> data;
    if (!AssetManager::LoadBinaryFile(assetPath, data) || data.empty()) {
        data.assign(embeddedData, embeddedData + embeddedSize);
    }
    if (data.empty()) return false;

    const uint32_t hdrSize  = GFDGetPixelShaderHeaderSize(0, data.data());
    const uint32_t progSize = GFDGetPixelShaderProgramSize(0, data.data());
    if (hdrSize == 0u || progSize == 0u) return false;

    outPs   = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(hdrSize, MemoryTag::ShaderProgram, hdrTag));
    outProg = MemoryManager::Instance().AllocAligned(256u, progSize, MemoryTag::ShaderProgram, progTag);
    if (!outPs || !outProg || !GFDGetPixelShader(outPs, outProg, 0, data.data())) {
        return false;
    }
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, outProg, progSize);
    return true;
}

int32_t FindSamplerSlot(const GX2PixelShader* ps, const char* name, int32_t fallback) noexcept {
    if (!ps || !ps->samplerVars || !name) return fallback;
    for (uint32_t i = 0u; i < ps->samplerVarCount; ++i) {
        if (ps->samplerVars[i].name && std::strcmp(ps->samplerVars[i].name, name) == 0) {
            return static_cast<int32_t>(ps->samplerVars[i].location);
        }
    }
    return fallback;
}
#endif

} // namespace

bool CinematicPostPassGX2::Initialize(uint32_t fullWidth, uint32_t fullHeight) {
    const uint32_t w = std::clamp(fullWidth, 64u, 1920u);
    const uint32_t h = std::clamp(fullHeight, 64u, 1080u);
    if (m_initialized && m_width == w && m_height == h) {
        return true;
    }
    Shutdown();

    m_width  = w;
    m_height = h;
    // Múltiplos de 32 para evitar artefactos de macro-tiles en RGBA16_Float
    const uint32_t rawHalfW = std::max(64u, w / 2u);
    const uint32_t rawHalfH = std::max(64u, h / 2u);
    const uint32_t rawGodW  = std::max(64u, w / 4u);
    const uint32_t rawGodH  = std::max(64u, h / 4u);
    m_halfWidth     = (rawHalfW + 31u) & ~31u;
    m_halfHeight    = (rawHalfH + 31u) & ~31u;
    m_godRaysWidth  = (rawGodW + 31u) & ~31u;
    m_godRaysHeight = (rawGodH + 31u) & ~31u;

    if (!m_halfRT.Initialize(m_halfWidth, m_halfHeight, "Cinematic_Half_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_godRaysRT.Initialize(m_godRaysWidth, m_godRaysHeight, "Cinematic_GodRays_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_pingHDRRT.Initialize(m_width, m_height, "Cinematic_PingHDR_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_pongHDRRT.Initialize(m_width, m_height, "Cinematic_PongHDR_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !InitShadersAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool CinematicPostPassGX2::InitShadersAndQuad() {
#if defined(__WIIU__) || defined(__wiiu__)
    std::vector<uint8_t> dofData;
    if (!AssetManager::LoadBinaryFile("shaders/postprocess_dof_gx2.gsh", dofData) || dofData.empty()) {
        dofData.assign(POSTPROCESS_DOF_GX2_GSH_DATA, POSTPROCESS_DOF_GX2_GSH_DATA + POSTPROCESS_DOF_GX2_GSH_SIZE);
    }
    if (dofData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, dofData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, dofData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, dofData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, dofData.data());
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) return false;

    m_vs           = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "CinPost_VS_Hdr"));
    m_vsProgram    = MemoryManager::Instance().AllocAligned(256u, vsProgSize, MemoryTag::ShaderProgram, "CinPost_VS_Prog");
    m_dofPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "CinDoF_PS_Hdr"));
    m_dofPsProgram = MemoryManager::Instance().AllocAligned(256u, psProgSize, MemoryTag::ShaderProgram, "CinDoF_PS_Prog");
    if (!m_vs || !m_vsProgram || !m_dofPs || !m_dofPsProgram ||
        !GFDGetVertexShader(m_vs, m_vsProgram, 0, dofData.data()) ||
        !GFDGetPixelShader(m_dofPs, m_dofPsProgram, 0, dofData.data())) {
        return false;
    }
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_vsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_dofPsProgram, psProgSize);
    m_dofSceneSlot = FindSamplerSlot(m_dofPs, "uSceneHDR", 0);
    m_dofDepthSlot = FindSamplerSlot(m_dofPs, "uDepthTex", 1);
    m_dofHalfSlot  = FindSamplerSlot(m_dofPs, "uHalfDofTex", 2);
    m_dofReady = true;

    m_mblurReady = LoadPixelShader("shaders/postprocess_mblur_gx2.gsh",
                                   POSTPROCESS_MBLUR_GX2_GSH_DATA, POSTPROCESS_MBLUR_GX2_GSH_SIZE,
                                   "CinMB_PS_Hdr", "CinMB_PS_Prog", m_mblurPs, m_mblurPsProgram);
    if (m_mblurReady) {
        m_mblurSceneSlot = FindSamplerSlot(m_mblurPs, "uSceneHDR", 0);
        m_mblurDepthSlot = FindSamplerSlot(m_mblurPs, "uDepthTex", 1);
    }

    m_godRaysReady = LoadPixelShader("shaders/postprocess_godrays_gx2.gsh",
                                     POSTPROCESS_GODRAYS_GX2_GSH_DATA, POSTPROCESS_GODRAYS_GX2_GSH_SIZE,
                                     "CinGR_PS_Hdr", "CinGR_PS_Prog", m_godRaysPs, m_godRaysPsProgram);
    if (m_godRaysReady) {
        m_godRaysDepthSlot = FindSamplerSlot(m_godRaysPs, "uDepthTex", 0);
    }

    m_sobelReady = LoadPixelShader("shaders/postprocess_sobel_gx2.gsh",
                                   POSTPROCESS_SOBEL_GX2_GSH_DATA, POSTPROCESS_SOBEL_GX2_GSH_SIZE,
                                   "CinSobel_PS_Hdr", "CinSobel_PS_Prog", m_sobelPs, m_sobelPsProgram);
    if (m_sobelReady) {
        m_sobelSceneSlot = FindSamplerSlot(m_sobelPs, "uSceneHDR", 0);
        m_sobelDepthSlot = FindSamplerSlot(m_sobelPs, "uDepthTex", 1);
    }

    m_atmoFogReady = LoadPixelShader("shaders/postprocess_atmo_fog_gx2.gsh",
                                     POSTPROCESS_ATMO_FOG_GX2_GSH_DATA, POSTPROCESS_ATMO_FOG_GX2_GSH_SIZE,
                                     "CinAtmoFog_PS_Hdr", "CinAtmoFog_PS_Prog", m_atmoFogPs, m_atmoFogPsProgram);
    if (m_atmoFogReady) {
        m_atmoFogSceneSlot = FindSamplerSlot(m_atmoFogPs, "uSceneHDR", 0);
        m_atmoFogDepthSlot = FindSamplerSlot(m_atmoFogPs, "uDepthTex", 1);
    }

    GX2AttribStream attrs[2]{};
    attrs[0].location   = 0u;
    attrs[0].buffer     = 0u;
    attrs[0].offset     = 0u;
    attrs[0].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[0].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[0].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    attrs[1].location   = 1u;
    attrs[1].buffer     = 0u;
    attrs[1].offset     = 2u * sizeof(float);
    attrs[1].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[1].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[1].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(2u, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_fsProgram = MemoryManager::Instance().AllocAligned(256u, fsSize, MemoryTag::ShaderProgram, "CinPost_FS_Prog");
    if (!m_fsProgram) return false;

    GX2InitFetchShaderEx(&m_fs, static_cast<uint8_t*>(m_fsProgram), 2u, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_fsProgram, fsSize);

    // Samplers single-mip estrictos (sin mipmaps en RenderTargetGX2)
    GX2InitSampler(&m_pointSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);
    GX2InitSamplerXYFilter(&m_pointSampler, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_pointSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_pointSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_pointSampler, 0.0f, 0.0f, 0.0f);

    GX2InitSampler(&m_linearSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerXYFilter(&m_linearSampler, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_linearSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_linearSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_linearSampler, 0.0f, 0.0f, 0.0f);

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
    if (!GX2RCreateBuffer(&m_quadVBO)) return false;

    void* mapped = GX2RLockBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
    if (!mapped) {
        GX2RDestroyBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
        return false;
    }
    std::memcpy(mapped, kQuadVerts, sizeof(kQuadVerts));
    GX2RUnlockBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
    m_quadCreated = true;
    return m_dofReady && m_mblurReady && m_godRaysReady && m_sobelReady;
#else
    return true;
#endif
}

void CinematicPostPassGX2::Shutdown() {
#if defined(__WIIU__) || defined(__wiiu__)
    const bool hasGpu = m_quadCreated || m_vs || m_dofPs || m_mblurPs || m_godRaysPs || m_sobelPs || m_atmoFogPs || m_fsProgram;
    if (hasGpu && ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }

    if (m_quadCreated) {
        GX2RDestroyBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_quadVBO, 0, sizeof(m_quadVBO));
        m_quadCreated = false;
    }
    auto freeHdr = [](void*& p) { if (p) { MemoryManager::Instance().Free(p); p = nullptr; } };
    auto freeAl  = [](void*& p) { if (p) { MemoryManager::Instance().FreeAligned(p); p = nullptr; } };
    if (m_vs) { void* p = m_vs; freeHdr(p); m_vs = nullptr; }
    freeAl(m_vsProgram);
    if (m_dofPs) { void* p = m_dofPs; freeHdr(p); m_dofPs = nullptr; }
    freeAl(m_dofPsProgram);
    if (m_mblurPs) { void* p = m_mblurPs; freeHdr(p); m_mblurPs = nullptr; }
    freeAl(m_mblurPsProgram);
    if (m_godRaysPs) { void* p = m_godRaysPs; freeHdr(p); m_godRaysPs = nullptr; }
    freeAl(m_godRaysPsProgram);
    if (m_sobelPs) { void* p = m_sobelPs; freeHdr(p); m_sobelPs = nullptr; }
    freeAl(m_sobelPsProgram);
    if (m_atmoFogPs) { void* p = m_atmoFogPs; freeHdr(p); m_atmoFogPs = nullptr; }
    freeAl(m_atmoFogPsProgram);
    freeAl(m_fsProgram);
#endif
    m_pongHDRRT.Shutdown();
    m_pingHDRRT.Shutdown();
    m_godRaysRT.Shutdown();
    m_halfRT.Shutdown();
    m_dofReady = false;
    m_mblurReady = false;
    m_godRaysReady = false;
    m_sobelReady = false;
    m_atmoFogReady = false;
    m_initialized = false;
}

const GX2Texture* CinematicPostPassGX2::Execute(const GX2Texture* sceneHdrTex,
                                                const GX2Texture* depthTex,
                                                const CinematicPostParams& params) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !sceneHdrTex || !m_quadCreated) {
        return sceneHdrTex;
    }

    const GX2Texture* activeHDR = sceneHdrTex;
    bool nextToPong = false; // false -> escribe en m_pingHDRRT; true -> escribe en m_pongHDRRT

    auto pickDestRT = [&]() noexcept -> RenderTargetGX2& {
        RenderTargetGX2& rt = nextToPong ? m_pongHDRRT : m_pingHDRRT;
        nextToPong = !nextToPong;
        return rt;
    };

    const float fullInvW = 1.0f / static_cast<float>(std::max(1u, m_width));
    const float fullInvH = 1.0f / static_cast<float>(std::max(1u, m_height));

    // 0. Niebla Atmosférica y de Altura reconstruida desde Depth D32F + Mie solar
    if (params.atmosphericFogEnabled && depthTex && m_atmoFogReady) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            alignas(256) float fogData[44]{};
            std::memcpy(&fogData[0], params.invViewProj.m, 16u * sizeof(float));
            fogData[16] = params.fogCamPos.x;
            fogData[17] = params.fogCamPos.y;
            fogData[18] = params.fogCamPos.z;
            fogData[19] = params.fogDensity;
            fogData[20] = params.fogColor.x;
            fogData[21] = params.fogColor.y;
            fogData[22] = params.fogColor.z;
            fogData[23] = params.fogStartDist;
            fogData[24] = params.fogSunColor.x;
            fogData[25] = params.fogSunColor.y;
            fogData[26] = params.fogSunColor.z;
            fogData[27] = params.fogBaseHeight;
            fogData[28] = params.fogSunDir.x;
            fogData[29] = params.fogSunDir.y;
            fogData[30] = params.fogSunDir.z;
            fogData[31] = params.fogHeightFalloff;
            fogData[32] = params.fogSunScatter;
            fogData[33] = params.fogMaxOpacity;
            fogData[34] = -1.0f; // ndcYSign GX2 (UV y=0 arriba -> ndc=+1)
            fogData[35] = params.mistBaseHeight;
            fogData[36] = params.aerialExtinction;
            fogData[37] = params.aerialStartDist;
            fogData[38] = params.aerialScaleHeight;
            fogData[39] = params.mistDensity;
            fogData[40] = params.mistFalloff;
            fogData[41] = 0.0f;
            fogData[42] = 0.0f;
            fogData[43] = 0.0f;

            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_atmoFogPs);
            GX2SetPixelUniformReg(0u, 44u, fogData);

            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_atmoFogSceneSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_atmoFogSceneSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_atmoFogDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_atmoFogDepthSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 1. Camera Motion Blur (reproyección desde Depth D32F)
    if (params.motionBlurEnabled && params.hasPrevViewProj && depthTex && m_mblurReady) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            Matrix4x4 reproj = params.prevViewProj * params.invViewProj;
            bool reprojFinite = true;
            for (int i = 0; i < 16; ++i) {
                if (!std::isfinite(reproj.m[i])) {
                    reprojFinite = false;
                    break;
                }
            }
            if (!reprojFinite) {
                reproj = Matrix4x4::Identity();
            }
            alignas(256) float mbData[24]{};
            std::memcpy(&mbData[0], reproj.m, 16u * sizeof(float));
            mbData[16] = std::clamp(params.motionBlurStrength, 0.0f, 2.0f);
            mbData[17] = 0.014f; // maxVel en UV
            mbData[18] = fullInvW;
            mbData[19] = fullInvH;
            mbData[20] = -1.0f;  // ndcYSign GX2 (UV y=0 arriba -> ndc=+1)

            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_mblurPs);
            GX2SetPixelUniformReg(0u, 24u, mbData);

            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_mblurSceneSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_mblurSceneSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_mblurDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_mblurDepthSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 2. Depth of Field Half-Res (Blur CoC en 640x384 + Composite full-res)
    if (params.dofEnabled && depthTex && m_dofReady) {
        const float halfInvW = 1.0f / static_cast<float>(std::max(1u, m_halfWidth));
        const float halfInvH = 1.0f / static_cast<float>(std::max(1u, m_halfHeight));
        const float safeNear = std::max(0.05f, params.cameraNear);
        const float safeFar  = std::max(safeNear + 1.0f, params.cameraFar);

        if (m_halfRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            alignas(256) float dofData0[8] = {
                0.0f,
                std::max(0.25f, params.dofFocusDist),
                std::max(0.25f, params.dofFocusRange),
                std::clamp(params.dofMaxBlur, 0.0f, 4.0f),
                halfInvW * 2.0f,
                halfInvH * 2.0f,
                safeNear,
                safeFar
            };
            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_dofPs);
            GX2SetPixelUniformReg(0u, 8u, dofData0);

            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_dofSceneSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_dofSceneSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_dofDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_dofDepthSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_dofHalfSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_dofHalfSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            m_halfRT.FlushForSampling();
        }

        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            alignas(256) float dofData1[8] = {
                1.0f,
                std::max(0.25f, params.dofFocusDist),
                std::max(0.25f, params.dofFocusRange),
                std::clamp(params.dofMaxBlur, 0.0f, 4.0f),
                fullInvW,
                fullInvH,
                safeNear,
                safeFar
            };
            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_dofPs);
            GX2SetPixelUniformReg(0u, 8u, dofData1);

            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_dofSceneSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_dofSceneSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_dofDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_dofDepthSlot));
            GX2SetPixelTexture(m_halfRT.GetColorTexture(), static_cast<uint32_t>(m_dofHalfSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_dofHalfSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 3. Screen-Space God Rays (320x192, radial march de cielo desde Depth D32F)
    if (params.godRaysEnabled && depthTex && m_godRaysReady) {
        if (m_godRaysRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            alignas(256) float grData[8] = {
                params.sunScreenX,
                params.sunScreenY,
                std::clamp(params.godRaysDensity, 0.1f, 1.25f),
                0.86f,
                0.22f,
                1.0f,
                params.sunInFront ? 1.0f : 0.0f,
                0.0f
            };
            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_godRaysPs);
            GX2SetPixelUniformReg(0u, 8u, grData);

            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_godRaysDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_godRaysDepthSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            m_godRaysRT.FlushForSampling();
        }
    }

    // 4. Outlines Screen-Space Sobel (Depth + Luminancia NPR)
    if (params.sobelOutlineEnabled && depthTex && m_sobelReady) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            const float safeNear = std::max(0.05f, params.cameraNear);
            const float safeFar  = std::max(safeNear + 1.0f, params.cameraFar);
            alignas(256) float sobelData[12] = {
                fullInvW,
                fullInvH,
                std::max(0.01f, params.sobelDepthThreshold),
                std::max(0.01f, params.sobelLumaThreshold),
                params.inkR,
                params.inkG,
                params.inkB,
                std::clamp(params.sobelStrength, 0.0f, 1.0f),
                safeNear,
                safeFar,
                0.0f,
                0.0f
            };
            GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
            GX2SetFetchShader(&m_fs);
            GX2SetVertexShader(m_vs);
            GX2SetPixelShader(m_sobelPs);
            GX2SetPixelUniformReg(0u, 12u, sobelData);

            GX2SetPixelTexture(const_cast<GX2Texture*>(activeHDR), static_cast<uint32_t>(m_sobelSceneSlot));
            GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_sobelSceneSlot));
            GX2SetPixelTexture(const_cast<GX2Texture*>(depthTex), static_cast<uint32_t>(m_sobelDepthSlot));
            GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_sobelDepthSlot));

            RHIPipelineCache::Instance().BindState(
                RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
            GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
            GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    return activeHDR;
#else
    (void)depthTex;
    (void)params;
    return sceneHdrTex;
#endif
}

} // namespace Neleo::Graphics
