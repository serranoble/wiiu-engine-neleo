#include "Graphics/SSAOPassGX2.hpp"
#include "Graphics/SSAOShaderBinary.hpp"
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

bool SSAOPassGX2::Initialize(uint32_t fullWidth, uint32_t fullHeight) {
    const uint32_t halfW = std::clamp(fullWidth / 2u, 32u, 960u);
    const uint32_t halfH = std::clamp(fullHeight / 2u, 32u, 540u);
    if (m_initialized && m_halfWidth == halfW && m_halfHeight == halfH) {
        return true;
    }
    Shutdown();

    m_halfWidth = halfW;
    m_halfHeight = halfH;

    if (!m_ssaoRT.Initialize(m_halfWidth, m_halfHeight, "SSAO_Raw_RT", RenderTargetFormat::RGBA8_UNorm, false, false) ||
        !m_blurRT.Initialize(m_halfWidth, m_halfHeight, "SSAO_Blur_RT", RenderTargetFormat::RGBA8_UNorm, false, false) ||
        !InitShadersAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool SSAOPassGX2::InitShadersAndQuad() {
#if defined(__WIIU__) || defined(__wiiu__)
    std::vector<uint8_t> ssaoData;
    if (!AssetManager::LoadBinaryFile("shaders/ssao_gx2.gsh", ssaoData) || ssaoData.empty()) {
        ssaoData.assign(SSAO_GX2_GSH_DATA, SSAO_GX2_GSH_DATA + SSAO_GX2_GSH_SIZE);
    }
    std::vector<uint8_t> blurData;
    if (!AssetManager::LoadBinaryFile("shaders/ssao_blur_gx2.gsh", blurData) || blurData.empty()) {
        blurData.assign(SSAO_BLUR_GX2_GSH_DATA, SSAO_BLUR_GX2_GSH_DATA + SSAO_BLUR_GX2_GSH_SIZE);
    }
    if (ssaoData.empty() || blurData.empty()) return false;

    const uint32_t vsHdrSize     = GFDGetVertexShaderHeaderSize(0, ssaoData.data());
    const uint32_t vsProgSize    = GFDGetVertexShaderProgramSize(0, ssaoData.data());
    const uint32_t ssaoPsHdr     = GFDGetPixelShaderHeaderSize(0, ssaoData.data());
    const uint32_t ssaoPsProg    = GFDGetPixelShaderProgramSize(0, ssaoData.data());
    const uint32_t blurPsHdr     = GFDGetPixelShaderHeaderSize(0, blurData.data());
    const uint32_t blurPsProg    = GFDGetPixelShaderProgramSize(0, blurData.data());
    if (vsHdrSize == 0u || vsProgSize == 0u || ssaoPsHdr == 0u || ssaoPsProg == 0u ||
        blurPsHdr == 0u || blurPsProg == 0u) {
        return false;
    }

    m_vs            = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "SSAO_VS_Hdr"));
    m_vsProgram     = MemoryManager::Instance().AllocAligned(256u, vsProgSize, MemoryTag::ShaderProgram, "SSAO_VS_Prog");
    m_ssaoPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(ssaoPsHdr, MemoryTag::ShaderProgram, "SSAO_PS_Hdr"));
    m_ssaoPsProgram = MemoryManager::Instance().AllocAligned(256u, ssaoPsProg, MemoryTag::ShaderProgram, "SSAO_PS_Prog");
    m_blurPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(blurPsHdr, MemoryTag::ShaderProgram, "SSAOBlur_PS_Hdr"));
    m_blurPsProgram = MemoryManager::Instance().AllocAligned(256u, blurPsProg, MemoryTag::ShaderProgram, "SSAOBlur_PS_Prog");

    if (!m_vs || !m_vsProgram || !m_ssaoPs || !m_ssaoPsProgram || !m_blurPs || !m_blurPsProgram ||
        !GFDGetVertexShader(m_vs, m_vsProgram, 0, ssaoData.data()) ||
        !GFDGetPixelShader(m_ssaoPs, m_ssaoPsProgram, 0, ssaoData.data()) ||
        !GFDGetPixelShader(m_blurPs, m_blurPsProgram, 0, blurData.data())) {
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_vsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_ssaoPsProgram, ssaoPsProg);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_blurPsProgram, blurPsProg);

    m_ssaoDepthSlot = 0;
    if (m_ssaoPs->samplerVars) {
        for (uint32_t i = 0u; i < m_ssaoPs->samplerVarCount; ++i) {
            if (m_ssaoPs->samplerVars[i].name && std::strcmp(m_ssaoPs->samplerVars[i].name, "uDepthTex") == 0) {
                m_ssaoDepthSlot = static_cast<int32_t>(m_ssaoPs->samplerVars[i].location);
                break;
            }
        }
    }
    m_blurTexSlot = 0;
    if (m_blurPs->samplerVars) {
        for (uint32_t i = 0u; i < m_blurPs->samplerVarCount; ++i) {
            if (m_blurPs->samplerVars[i].name && std::strcmp(m_blurPs->samplerVars[i].name, "uSsaoTex") == 0) {
                m_blurTexSlot = static_cast<int32_t>(m_blurPs->samplerVars[i].location);
                break;
            }
        }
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
    m_fsProgram = MemoryManager::Instance().AllocAligned(256u, fsSize, MemoryTag::ShaderProgram, "SSAO_FS_Prog");
    if (!m_fsProgram) return false;

    GX2InitFetchShaderEx(&m_fs, static_cast<uint8_t*>(m_fsProgram), 2u, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_fsProgram, fsSize);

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
    return true;
#else
    return true;
#endif
}

void SSAOPassGX2::Shutdown() {
#if defined(__WIIU__) || defined(__wiiu__)
    if ((m_quadCreated || m_vs != nullptr || m_ssaoPs != nullptr || m_blurPs != nullptr) &&
        ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }
    if (m_quadCreated) {
        GX2RDestroyBufferEx(&m_quadVBO, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_quadVBO, 0, sizeof(m_quadVBO));
        m_quadCreated = false;
    }
    if (m_vs)            { void* p = m_vs; MemoryManager::Instance().Free(p); m_vs = nullptr; }
    if (m_vsProgram)     { MemoryManager::Instance().FreeAligned(m_vsProgram); m_vsProgram = nullptr; }
    if (m_ssaoPs)        { void* p = m_ssaoPs; MemoryManager::Instance().Free(p); m_ssaoPs = nullptr; }
    if (m_ssaoPsProgram) { MemoryManager::Instance().FreeAligned(m_ssaoPsProgram); m_ssaoPsProgram = nullptr; }
    if (m_blurPs)        { void* p = m_blurPs; MemoryManager::Instance().Free(p); m_blurPs = nullptr; }
    if (m_blurPsProgram) { MemoryManager::Instance().FreeAligned(m_blurPsProgram); m_blurPsProgram = nullptr; }
    if (m_fsProgram)     { MemoryManager::Instance().FreeAligned(m_fsProgram); m_fsProgram = nullptr; }
#endif
    m_blurRT.Shutdown();
    m_ssaoRT.Shutdown();
    m_initialized = false;
}

#if defined(__WIIU__) || defined(__wiiu__)
void SSAOPassGX2::Execute(GX2Texture* depthTexture,
                          float fovYRad,
                          float aspectRatio,
                          float nearPlane,
                          float farPlane,
                          float radius,
                          float intensity) {
    if (!m_initialized || !depthTexture || !m_quadCreated) return;

    const float tanHalfFovY = std::tan(std::clamp(fovYRad, 0.2f, 2.4f) * 0.5f);
    const float tanHalfFovX = tanHalfFovY * std::max(0.5f, aspectRatio);
    const float invW = 1.0f / static_cast<float>(std::max(1u, m_halfWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, m_halfHeight));

    // 1. Pase SSAO raw (640x360) desde Depth D32F
    if (m_ssaoRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
        GX2SetFetchShader(&m_fs);
        GX2SetVertexShader(m_vs);
        GX2SetPixelShader(m_ssaoPs);

        alignas(256) float ssaoData[12] = {
            tanHalfFovX, tanHalfFovY, std::max(0.05f, nearPlane), std::max(nearPlane + 1.0f, farPlane),
            std::clamp(radius, 0.1f, 3.0f), 0.025f, std::clamp(intensity, 0.0f, 2.0f), invW,
            invH, 1.6f, 0.0f, 0.0f
        };
        GX2SetPixelUniformReg(0u, 12u, ssaoData);
        GX2SetPixelTexture(depthTexture, static_cast<uint32_t>(m_ssaoDepthSlot));
        GX2SetPixelSampler(&m_pointSampler, static_cast<uint32_t>(m_ssaoDepthSlot));

        RHIPipelineCache::Instance().BindState(
            RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
        GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
        GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
        m_ssaoRT.FlushForSampling();
    }

    // 2. Blur Bilateral Separable Horizontal (m_ssaoRT -> m_blurRT)
    if (m_blurRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
        GX2SetFetchShader(&m_fs);
        GX2SetVertexShader(m_vs);
        GX2SetPixelShader(m_blurPs);

        alignas(256) float blurDataH[4] = { invW, 0.0f, 28.0f, 0.0f };
        GX2SetPixelUniformReg(0u, 4u, blurDataH);
        GX2SetPixelTexture(m_ssaoRT.GetColorTexture(), static_cast<uint32_t>(m_blurTexSlot));
        GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_blurTexSlot));

        RHIPipelineCache::Instance().BindState(
            RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
        GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
        GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
        m_blurRT.FlushForSampling();
    }

    // 3. Blur Bilateral Separable Vertical (m_blurRT -> m_ssaoRT)
    if (m_ssaoRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
        GX2SetFetchShader(&m_fs);
        GX2SetVertexShader(m_vs);
        GX2SetPixelShader(m_blurPs);

        alignas(256) float blurDataV[4] = { 0.0f, invH, 28.0f, 0.0f };
        GX2SetPixelUniformReg(0u, 4u, blurDataV);
        GX2SetPixelTexture(m_blurRT.GetColorTexture(), static_cast<uint32_t>(m_blurTexSlot));
        GX2SetPixelSampler(&m_linearSampler, static_cast<uint32_t>(m_blurTexSlot));

        RHIPipelineCache::Instance().BindState(
            RHIPipelineState(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false));
        GX2RSetAttributeBuffer(&m_quadVBO, 0u, m_quadVBO.elemSize, 0u);
        GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLE_STRIP, 4u, 0u, 1u);
        m_ssaoRT.FlushForSampling();
    }
}
#endif

} // namespace Neleo::Graphics
