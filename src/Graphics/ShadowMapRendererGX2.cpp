#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Graphics/ShadowDepthShaderBinary.hpp"
#include "Graphics/ShadowDepthInstShaderBinary.hpp"
#include "Graphics/ShadowDepthSkinShaderBinary.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Core/AssetManager.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/MemoryManager.hpp"
#include "Platform/PlatformClock.hpp"
#include <algorithm>
#include <cstring>
#include <vector>

#if defined(__WIIU__) || defined(__wiiu__)
#include "Core/Window.hpp"
#include <gx2/clear.h>
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/state.h>
#include <gx2/utils.h>
#include <gx2r/draw.h>
#include <gx2r/surface.h>
#include <gfd.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo {

ShadowMapRendererGX2& ShadowMapRendererGX2::Instance() noexcept {
    static ShadowMapRendererGX2 instance;
    return instance;
}

bool ShadowMapRendererGX2::InitializeForActiveTier() {
    return ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile(), true);
}

bool ShadowMapRendererGX2::ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded) {
    m_activeCascadeCount = std::clamp(profile.csmCascadeCount, 1u, MAX_CSM_CASCADES);
    const uint32_t targetRes = std::clamp(profile.shadowMapResolution, 256u, 2048u);
    if (!m_initialized && !initializeIfNeeded) {
        m_resolution = targetRes;
        m_atlasWidth = targetRes;
        m_atlasHeight = targetRes;
        m_isCsmAtlas = false;
        return true;
    }
    if (m_initialized && !m_isCsmAtlas && m_resolution == targetRes) {
        return true;
    }
    // Shutdown() invocado dentro de Initialize() drena GX2DrawDone() bajo guarda completa ProcUI/Window
    return Initialize(targetRes);
}

bool ShadowMapRendererGX2::Initialize(uint32_t resolution) {
    const uint32_t clampedRes = (resolution >= 256u && resolution <= 2048u) ? resolution : DEFAULT_RESOLUTION;
    if (m_initialized && !m_isCsmAtlas && m_resolution == clampedRes) return true;
    Shutdown();

    m_resolution = clampedRes;
    m_atlasWidth = clampedRes;
    m_atlasHeight = clampedRes;
    m_isCsmAtlas = false;
    m_activeCascadeCount = 1u;
    return InitializeSurface(m_atlasWidth, m_atlasHeight);
}

bool ShadowMapRendererGX2::InitializeCSM(uint32_t cascadeResolution, uint32_t cascadeCount) {
    const uint32_t clampedCascades = std::clamp(cascadeCount, 1u, MAX_CSM_CASCADES);
    const uint32_t maxSingleRes = (clampedCascades == 1u) ? 2048u : 1024u;
    const uint32_t clampedRes = std::clamp(cascadeResolution, 256u, maxSingleRes);
    const uint32_t targetW = clampedRes * clampedCascades;
    const uint32_t targetH = clampedRes;
    if (m_initialized && m_isCsmAtlas == (clampedCascades > 1u) &&
        m_resolution == clampedRes && m_activeCascadeCount == clampedCascades &&
        m_atlasWidth == targetW && m_atlasHeight == targetH) {
        return true;
    }
    Shutdown();

    m_resolution = clampedRes;
    m_atlasWidth = targetW;
    m_atlasHeight = targetH;
    m_activeCascadeCount = clampedCascades;
    m_isCsmAtlas = (clampedCascades > 1u);
    return InitializeSurface(m_atlasWidth, m_atlasHeight);
}

bool ShadowMapRendererGX2::InitializeSurface(uint32_t width, uint32_t height) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!InitDepthShader()) {
        Shutdown();
        return false;
    }
    (void)InitDepthInstShader();
    (void)InitDepthSkinShader();

    std::memset(&m_shadowDepthBuffer, 0, sizeof(m_shadowDepthBuffer));
    m_shadowDepthBuffer.surface.dim       = GX2_SURFACE_DIM_TEXTURE_2D;
    m_shadowDepthBuffer.surface.width     = width;
    m_shadowDepthBuffer.surface.height    = height;
    m_shadowDepthBuffer.surface.depth     = 1;
    m_shadowDepthBuffer.surface.mipLevels = 1;
    m_shadowDepthBuffer.surface.format    = GX2_SURFACE_FORMAT_FLOAT_R32;
    m_shadowDepthBuffer.surface.aa        = GX2_AA_MODE1X;
    m_shadowDepthBuffer.surface.use       = static_cast<GX2SurfaceUse>(GX2_SURFACE_USE_DEPTH_BUFFER | GX2_SURFACE_USE_TEXTURE);
    m_shadowDepthBuffer.surface.tileMode  = GX2_TILE_MODE_DEFAULT;
    m_shadowDepthBuffer.viewNumSlices     = 1;
    m_shadowDepthBuffer.depthClear        = 1.0f;
    GX2CalcSurfaceSizeAndAlignment(&m_shadowDepthBuffer.surface);

    const auto flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_DEPTH_BUFFER | GX2R_RESOURCE_BIND_TEXTURE |
        GX2R_RESOURCE_USAGE_GPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ);

    if (!GX2RCreateSurface(&m_shadowDepthBuffer.surface, flags)) {
        Shutdown();
        return false;
    }
    // Orden canonico de Cafe OS: GX2InitDepthBufferRegs PRIMERO, luego GX2InitDepthBufferHiZEnable
    GX2InitDepthBufferRegs(&m_shadowDepthBuffer);
    GX2InitDepthBufferHiZEnable(&m_shadowDepthBuffer, FALSE);
    m_surfaceCreated = true;

    // Vista GX2Texture sobre la misma superficie de profundidad para muestreo PCF 2x2 en TMU
    std::memset(&m_shadowTexture, 0, sizeof(m_shadowTexture));
    m_shadowTexture.surface        = m_shadowDepthBuffer.surface;
    m_shadowTexture.surface.format = GX2_SURFACE_FORMAT_FLOAT_R32;
    m_shadowTexture.viewFirstMip   = 0;
    m_shadowTexture.viewNumMips    = 1;
    m_shadowTexture.viewFirstSlice = 0;
    m_shadowTexture.viewNumSlices  = 1;
    m_shadowTexture.compMap        = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_X, GX2_SQ_SEL_X, GX2_SQ_SEL_1);
    GX2InitTextureRegs(&m_shadowTexture);

    // Sampler hardware PCF 2x2 con comparacion de profundidad nativa en Latte (single-mip safe)
    GX2InitSampler(&m_shadowSampler, GX2_TEX_CLAMP_MODE_CLAMP_BORDER, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerBorderType(&m_shadowSampler, GX2_TEX_BORDER_TYPE_WHITE);
    GX2InitSamplerDepthCompare(&m_shadowSampler, GX2_COMPARE_FUNC_LEQUAL);
    GX2InitSamplerXYFilter(&m_shadowSampler, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_shadowSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_shadowSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_shadowSampler, 0.0f, 0.0f, 0.0f);

    // Sampler de lectura directa de profundidad (sin DepthCompare, single-mip safe) para Hard/PCF/Poisson/Debug
    GX2InitSampler(&m_rawDepthSampler, GX2_TEX_CLAMP_MODE_CLAMP_BORDER, GX2_TEX_XY_FILTER_MODE_POINT);
    GX2InitSamplerBorderType(&m_rawDepthSampler, GX2_TEX_BORDER_TYPE_WHITE);
    GX2InitSamplerXYFilter(&m_rawDepthSampler, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_rawDepthSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_rawDepthSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_rawDepthSampler, 0.0f, 0.0f, 0.0f);

    // ContextState dedicado Depth-Only (sin ColorBuffer RT0 enlazado, evitando conflicto 1280x720 vs 1024x1024 en Cemu/Latte)
    m_shadowContextState = static_cast<GX2ContextState*>(MemoryManager::Instance().AllocAligned(
        GX2_CONTEXT_STATE_ALIGNMENT, sizeof(GX2ContextState), MemoryTag::ContextState, "Shadow_CtxState"));
    if (!m_shadowContextState) {
        Shutdown();
        return false;
    }
    std::memset(m_shadowContextState, 0, sizeof(GX2ContextState));
    GX2SetupContextStateEx(m_shadowContextState, TRUE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, m_shadowContextState, sizeof(GX2ContextState));
#endif

    m_initialized = true;
    return true;
}

bool ShadowMapRendererGX2::InitDepthShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_shaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/shadow_depth_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(SHADOW_DEPTH_GX2_GSH_DATA, SHADOW_DEPTH_GX2_GSH_DATA + SHADOW_DEPTH_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
        return false;
    }

    m_depthVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "ShadowDepth_VS_Hdr"));
    m_depthVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "ShadowDepth_VS_Prog");
    m_depthPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "ShadowDepth_PS_Hdr"));
    m_depthPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "ShadowDepth_PS_Prog");

    if (!m_depthVs || !m_depthVsProgram || !m_depthPs || !m_depthPsProgram ||
        !GFDGetVertexShader(m_depthVs, m_depthVsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_depthPs, m_depthPsProgram, 0, shaderData.data())) {
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthPsProgram, psProgSize);

    GX2AttribStream attr{};
    attr.location   = 0;
    attr.buffer     = 0;
    attr.offset     = offsetof(MeshVertex, pos);
    attr.format     = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
    attr.type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attr.aluDivisor = 0;
    attr.mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
    attr.endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(1, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_depthFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "ShadowDepth_FS_Prog");
    if (!m_depthFsProgram) return false;

    GX2InitFetchShaderEx(&m_depthFs, static_cast<uint8_t*>(m_depthFsProgram), 1, &attr,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthFsProgram, fsSize);
    m_shaderLoaded = true;
    return true;
#else
    return true;
#endif
}

bool ShadowMapRendererGX2::InitDepthInstShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_instShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/shadow_depth_inst_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(SHADOW_DEPTH_INST_GX2_GSH_DATA,
                          SHADOW_DEPTH_INST_GX2_GSH_DATA + SHADOW_DEPTH_INST_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) {
        return false;
    }

    auto cleanupPartial = [this]() {
        if (m_instBufferCreated) {
            GX2RDestroyBufferEx(&m_instMatrixBuffer, GX2R_RESOURCE_BIND_NONE);
            std::memset(&m_instMatrixBuffer, 0, sizeof(m_instMatrixBuffer));
            m_instBufferCreated = false;
        }
        if (m_depthInstVs)        { void* p = m_depthInstVs; MemoryManager::Instance().Free(p); m_depthInstVs = nullptr; }
        if (m_depthInstVsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstVsProgram); m_depthInstVsProgram = nullptr; }
        if (m_depthInstPs)        { void* p = m_depthInstPs; MemoryManager::Instance().Free(p); m_depthInstPs = nullptr; }
        if (m_depthInstPsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstPsProgram); m_depthInstPsProgram = nullptr; }
        if (m_depthInstFsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstFsProgram); m_depthInstFsProgram = nullptr; }
    };

    m_depthInstVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "ShadowInst_VS_Hdr"));
    m_depthInstVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "ShadowInst_VS_Prog");
    m_depthInstPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "ShadowInst_PS_Hdr"));
    m_depthInstPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "ShadowInst_PS_Prog");

    if (!m_depthInstVs || !m_depthInstVsProgram || !m_depthInstPs || !m_depthInstPsProgram ||
        !GFDGetVertexShader(m_depthInstVs, m_depthInstVsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_depthInstPs, m_depthInstPsProgram, 0, shaderData.data())) {
        cleanupPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthInstVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthInstPsProgram, psProgSize);

    m_depthInstVpReg = 0u;
    if (m_depthInstVs->uniformVars) {
        for (uint32_t i = 0u; i < m_depthInstVs->uniformVarCount; ++i) {
            const char* vname = m_depthInstVs->uniformVars[i].name;
            if (vname && std::strcmp(vname, "uLightVP") == 0) {
                m_depthInstVpReg = m_depthInstVs->uniformVars[i].offset;
                break;
            }
        }
    }

    GX2AttribStream attrs[5]{};
    attrs[0] = {0u, 0u, static_cast<uint32_t>(offsetof(MeshVertex, pos)),
                GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1),
                GX2_ENDIAN_SWAP_DEFAULT};
    for (uint32_t col = 0u; col < 4u; ++col) {
        attrs[1u + col] = {
            1u + col, 1u, col * 16u,
            GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32,
            GX2_ATTRIB_INDEX_PER_INSTANCE,
            1u,
            GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W),
            GX2_ENDIAN_SWAP_DEFAULT
        };
    }

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(5, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_depthInstFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "ShadowInst_FS_Prog");
    if (!m_depthInstFsProgram) {
        cleanupPartial();
        return false;
    }

    GX2InitFetchShaderEx(&m_depthInstFs, static_cast<uint8_t*>(m_depthInstFsProgram), 5, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthInstFsProgram, fsSize);

    std::memset(&m_instMatrixBuffer, 0, sizeof(m_instMatrixBuffer));
    m_instMatrixBuffer.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER | GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ);
    m_instMatrixBuffer.elemSize = sizeof(Matrix4x4);
    m_instMatrixBuffer.elemCount = SHADOW_INST_RING_CAPACITY;
    if (!GX2RCreateBuffer(&m_instMatrixBuffer)) {
        cleanupPartial();
        return false;
    }
    m_instBufferCreated = true;
    m_instShaderLoaded = true;
    return true;
#else
    return true;
#endif
}

bool ShadowMapRendererGX2::InitDepthSkinShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_skinShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/shadow_depth_skin_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(SHADOW_DEPTH_SKIN_GX2_GSH_DATA,
                          SHADOW_DEPTH_SKIN_GX2_GSH_DATA + SHADOW_DEPTH_SKIN_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
        return false;
    }

    m_depthSkinVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "ShadowSkin_VS_Hdr"));
    m_depthSkinVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "ShadowSkin_VS_Prog");
    m_depthSkinPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "ShadowSkin_PS_Hdr"));
    m_depthSkinPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "ShadowSkin_PS_Prog");

    if (!m_depthSkinVs || !m_depthSkinVsProgram || !m_depthSkinPs || !m_depthSkinPsProgram ||
        !GFDGetVertexShader(m_depthSkinVs, m_depthSkinVsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_depthSkinPs, m_depthSkinPsProgram, 0, shaderData.data())) {
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthSkinVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthSkinPsProgram, psProgSize);

    m_depthSkinMvpReg = 0u;
    m_depthSkinBonesReg = 16u;
    if (m_depthSkinVs->uniformVars) {
        for (uint32_t i = 0u; i < m_depthSkinVs->uniformVarCount; ++i) {
            const char* vname = m_depthSkinVs->uniformVars[i].name;
            if (!vname) continue;
            if (std::strcmp(vname, "uLightMVP") == 0) {
                m_depthSkinMvpReg = m_depthSkinVs->uniformVars[i].offset;
            } else if (std::strcmp(vname, "uBones") == 0 || std::strcmp(vname, "uBones[0]") == 0) {
                m_depthSkinBonesReg = m_depthSkinVs->uniformVars[i].offset;
            }
        }
    }

    GX2AttribStream attrs[3]{};
    attrs[0].location   = 0;
    attrs[0].buffer     = 0;
    attrs[0].offset     = offsetof(SkinnedMeshVertex, pos);
    attrs[0].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
    attrs[0].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[0].aluDivisor = 0;
    attrs[0].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
    attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    attrs[1].location   = 1;
    attrs[1].buffer     = 0;
    attrs[1].offset     = offsetof(SkinnedMeshVertex, boneIndices);
    attrs[1].format     = GX2_ATTRIB_FORMAT_UINT_8_8_8_8;
    attrs[1].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[1].aluDivisor = 0;
    attrs[1].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
    attrs[1].endianSwap = GX2_ENDIAN_SWAP_NONE;

    attrs[2].location   = 2;
    attrs[2].buffer     = 0;
    attrs[2].offset     = offsetof(SkinnedMeshVertex, boneWeights);
    attrs[2].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32;
    attrs[2].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[2].aluDivisor = 0;
    attrs[2].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
    attrs[2].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(3, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_depthSkinFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "ShadowSkin_FS_Prog");
    if (!m_depthSkinFsProgram) return false;

    GX2InitFetchShaderEx(&m_depthSkinFs, static_cast<uint8_t*>(m_depthSkinFsProgram), 3, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthSkinFsProgram, fsSize);
    m_skinShaderLoaded = true;
    return true;
#else
    return true;
#endif
}

void ShadowMapRendererGX2::Shutdown() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_surfaceCreated || m_shaderLoaded || m_instBufferCreated || m_instShaderLoaded || m_skinShaderLoaded) {
        if (ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
            Window::HasForeground() && !Window::IsExitingProcUI()) {
            GX2DrawDone();
        }
    }
    if (m_shadowContextState) {
        void* rawCtx = static_cast<void*>(m_shadowContextState);
        MemoryManager::Instance().FreeAligned(rawCtx);
        m_shadowContextState = nullptr;
    }
    if (m_surfaceCreated) {
        GX2RDestroySurfaceEx(&m_shadowDepthBuffer.surface, GX2R_RESOURCE_BIND_NONE);
        m_surfaceCreated = false;
    }
    // Liberacion incondicional de cualquier puntero no nulo (0 leaks ante fallos parciales de Init)
    if (m_depthVs)        { void* p = m_depthVs; MemoryManager::Instance().Free(p); m_depthVs = nullptr; }
    if (m_depthVsProgram) { MemoryManager::Instance().FreeAligned(m_depthVsProgram); m_depthVsProgram = nullptr; }
    if (m_depthPs)        { void* p = m_depthPs; MemoryManager::Instance().Free(p); m_depthPs = nullptr; }
    if (m_depthPsProgram) { MemoryManager::Instance().FreeAligned(m_depthPsProgram); m_depthPsProgram = nullptr; }
    if (m_depthFsProgram) { MemoryManager::Instance().FreeAligned(m_depthFsProgram); m_depthFsProgram = nullptr; }
    m_shaderLoaded = false;
    if (m_instBufferCreated) {
        GX2RDestroyBufferEx(&m_instMatrixBuffer, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_instMatrixBuffer, 0, sizeof(m_instMatrixBuffer));
        m_instBufferCreated = false;
    }
    if (m_depthInstVs)        { void* p = m_depthInstVs; MemoryManager::Instance().Free(p); m_depthInstVs = nullptr; }
    if (m_depthInstVsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstVsProgram); m_depthInstVsProgram = nullptr; }
    if (m_depthInstPs)        { void* p = m_depthInstPs; MemoryManager::Instance().Free(p); m_depthInstPs = nullptr; }
    if (m_depthInstPsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstPsProgram); m_depthInstPsProgram = nullptr; }
    if (m_depthInstFsProgram) { MemoryManager::Instance().FreeAligned(m_depthInstFsProgram); m_depthInstFsProgram = nullptr; }
    m_instShaderLoaded = false;
    if (m_depthSkinVs)        { void* p = m_depthSkinVs; MemoryManager::Instance().Free(p); m_depthSkinVs = nullptr; }
    if (m_depthSkinVsProgram) { MemoryManager::Instance().FreeAligned(m_depthSkinVsProgram); m_depthSkinVsProgram = nullptr; }
    if (m_depthSkinPs)        { void* p = m_depthSkinPs; MemoryManager::Instance().Free(p); m_depthSkinPs = nullptr; }
    if (m_depthSkinPsProgram) { MemoryManager::Instance().FreeAligned(m_depthSkinPsProgram); m_depthSkinPsProgram = nullptr; }
    if (m_depthSkinFsProgram) { MemoryManager::Instance().FreeAligned(m_depthSkinFsProgram); m_depthSkinFsProgram = nullptr; }
    m_skinShaderLoaded = false;
    m_boundShader = BoundShadowShader::DepthStatic;
#endif
    m_shadowPassStartTicks = 0u;
    m_initialized = false;
}

#if defined(__WIIU__) || defined(__wiiu__)
bool ShadowMapRendererGX2::BeginShadowPass(const Matrix4x4& lightViewProj, GX2ContextState* contextState,
                                           bool cullFrontFaces,
                                           float depthBiasUnits,
                                           float depthBiasSlope) {
    if (!m_initialized || !m_surfaceCreated || !m_shaderLoaded || !m_shadowContextState || contextState == nullptr) {
        return false;
    }

    m_lightViewProj = lightViewProj;
    m_cascadeLightVP[0] = lightViewProj;
    GX2SetContextState(m_shadowContextState);
    GX2ClearDepthStencilEx(&m_shadowDepthBuffer, 1.0f, 0, GX2_CLEAR_FLAGS_DEPTH);

    GX2SetContextState(m_shadowContextState);
    GX2SetDepthBuffer(&m_shadowDepthBuffer);
    GX2SetViewport(0.0f, 0.0f, static_cast<float>(m_atlasWidth), static_cast<float>(m_atlasHeight), 0.0f, 1.0f);
    GX2SetScissor(0, 0, m_atlasWidth, m_atlasHeight);

    // Modo Z-only a doble tasa de AMD Latte: Color Writes OFF + Null Pixel Shader + Slope Depth Bias hardware
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, FALSE);
    GX2SetTargetChannelMasks(static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0));
    GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);
    GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_LEQUAL);
    GX2SetPolygonControl(GX2_FRONT_FACE_CCW,
                         cullFrontFaces ? TRUE : FALSE,
                         cullFrontFaces ? FALSE : TRUE,
                         FALSE,
                         GX2_POLYGON_MODE_TRIANGLE, GX2_POLYGON_MODE_TRIANGLE,
                         TRUE, TRUE, FALSE);
    GX2SetPolygonOffset(depthBiasUnits, depthBiasSlope, depthBiasUnits, depthBiasSlope, 0.0f);

    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetFetchShader(&m_depthFs);
    GX2SetVertexShader(m_depthVs);
    // En Cemu 2.6 HLE, pasar nullptr a GX2SetPixelShader provoca 0xc0000005; enlazar PS ligero con Color Writes OFF.
    GX2SetPixelShader(m_depthPs);
    m_boundShader = BoundShadowShader::DepthStatic;
    m_instFrameSlice = (m_instFrameSlice + 1u) % SHADOW_INST_RING_FRAMES;
    m_instWriteCursor = 0u;
    m_shadowPassStartTicks = PlatformClock::GetPerformanceCounter();
    return true;
}

bool ShadowMapRendererGX2::BeginShadowPassCSM(const ShadowCascade* cascades,
                                              uint32_t cascadeCount,
                                              GX2ContextState* contextState,
                                              bool cullFrontFaces,
                                              float depthBiasUnits,
                                              float depthBiasSlope) {
    if (!cascades || cascadeCount == 0u) return false;
    const uint32_t count = std::min(cascadeCount, m_activeCascadeCount);
    for (uint32_t i = 0u; i < count; ++i) {
        m_cascadeLightVP[i] = cascades[i].lightViewProjMatrix;
        m_cascadeSplitFar[i] = cascades[i].splitDepthFar;
    }
    if (!BeginShadowPass(m_cascadeLightVP[0], contextState, cullFrontFaces, depthBiasUnits, depthBiasSlope)) {
        return false;
    }
    SelectCascade(0u);
    return true;
}

void ShadowMapRendererGX2::SelectCascade(uint32_t cascadeIndex) {
    if (!m_initialized || m_activeCascadeCount == 0u) return;
    const uint32_t idx = std::min(cascadeIndex, m_activeCascadeCount - 1u);
    m_lightViewProj = m_cascadeLightVP[idx];
    const uint32_t x = m_isCsmAtlas ? (idx * m_resolution) : 0u;
    GX2SetViewport(static_cast<float>(x), 0.0f,
                   static_cast<float>(m_resolution), static_cast<float>(m_resolution),
                   0.0f, 1.0f);
    GX2SetScissor(x, 0u, m_resolution, m_resolution);
}

void ShadowMapRendererGX2::RenderCaster(const StaticMesh& mesh, const Matrix4x4& modelMatrix) {
    if (!mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;
    RenderCasterBuffers(*const_cast<GX2RBuffer*>(mesh.GetVBO()),
                        *const_cast<GX2RBuffer*>(mesh.GetIBO()),
                        mesh.GetIndexCount(),
                        mesh.GetHeader().vertexStride,
                        modelMatrix,
                        mesh.GetHeader().indexFormat == 1);
}

void ShadowMapRendererGX2::RenderCasterInstanced(const StaticMesh& mesh,
                                                 const Matrix4x4* modelMatrices,
                                                 uint32_t instanceCount) {
    if (!m_initialized || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() ||
        !modelMatrices || instanceCount == 0u || mesh.GetIndexCount() == 0u) {
        return;
    }

    GX2RBuffer* vbo = const_cast<GX2RBuffer*>(mesh.GetVBO());
    GX2RBuffer* ibo = const_cast<GX2RBuffer*>(mesh.GetIBO());
    const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    const uint32_t indexCount = mesh.GetIndexCount();
    uint32_t hwRendered = 0u;

    if (m_instShaderLoaded && m_instBufferCreated) {
        const uint32_t sliceBase = m_instFrameSlice * SHADOW_INST_MAX_PER_FRAME;
        const uint32_t availInSlice = (m_instWriteCursor < SHADOW_INST_MAX_PER_FRAME)
            ? (SHADOW_INST_MAX_PER_FRAME - m_instWriteCursor)
            : 0u;
        const uint32_t hwCount = std::min(instanceCount, availInSlice);
        uint8_t* basePtr = static_cast<uint8_t*>(m_instMatrixBuffer.buffer);

        if (hwCount > 0u && basePtr != nullptr) {
            if (m_boundShader != BoundShadowShader::DepthInst) {
                GX2SetFetchShader(&m_depthInstFs);
                GX2SetVertexShader(m_depthInstVs);
                GX2SetPixelShader(m_depthInstPs);
                m_boundShader = BoundShadowShader::DepthInst;
            }

            alignas(256) float vpUniform[16];
            std::memcpy(vpUniform, m_lightViewProj.m, sizeof(vpUniform));
            GX2SetVertexUniformReg(m_depthInstVpReg, 16u, vpUniform);

            const uint32_t startSlot = sliceBase + m_instWriteCursor;
            const uint32_t totalByteOffset = startSlot * static_cast<uint32_t>(sizeof(Matrix4x4));
            const uint32_t totalByteSize = hwCount * static_cast<uint32_t>(sizeof(Matrix4x4));

            std::memcpy(basePtr + totalByteOffset, modelMatrices, totalByteSize);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, basePtr + totalByteOffset, totalByteSize);
            GX2RSetAttributeBuffer(vbo, 0u, mesh.GetHeader().vertexStride, 0u);

            uint32_t offset = 0u;
            while (offset < hwCount) {
                const uint32_t batchCount = std::min(hwCount - offset, SHADOW_INST_MAX_PER_DRAW);
                const uint32_t batchByteOffset = (startSlot + offset) * static_cast<uint32_t>(sizeof(Matrix4x4));
                const uint32_t batchByteSize = batchCount * static_cast<uint32_t>(sizeof(Matrix4x4));
                GX2SetAttribBuffer(1u, batchByteSize, sizeof(Matrix4x4), basePtr + batchByteOffset);
                GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, ibo, idxType, indexCount, 0u, 0u, batchCount);
                offset += batchCount;
            }
            m_instWriteCursor += hwCount;
            hwRendered = hwCount;
        }
    }

    if (hwRendered < instanceCount) {
        if (m_boundShader != BoundShadowShader::DepthStatic) {
            GX2SetFetchShader(&m_depthFs);
            GX2SetVertexShader(m_depthVs);
            GX2SetPixelShader(m_depthPs);
            m_boundShader = BoundShadowShader::DepthStatic;
        }
        GX2RSetAttributeBuffer(vbo, 0u, mesh.GetHeader().vertexStride, 0u);
        alignas(256) float ubo[16];
        for (uint32_t i = hwRendered; i < instanceCount; ++i) {
            const Matrix4x4 lightMVP = m_lightViewProj * modelMatrices[i];
            std::memcpy(ubo, lightMVP.m, sizeof(ubo));
            GX2SetVertexUniformReg(0, 16, ubo);
            GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, ibo, idxType, indexCount, 0, 0, 1);
        }
    }
}

void ShadowMapRendererGX2::RenderCasterBuffers(GX2RBuffer& vbo, GX2RBuffer& ibo, uint32_t indexCount,
                                               uint32_t vertexStride, const Matrix4x4& modelMatrix,
                                               bool use32BitIndices) {
    if (!m_initialized || indexCount == 0) return;

    if (m_boundShader != BoundShadowShader::DepthStatic) {
        GX2SetFetchShader(&m_depthFs);
        GX2SetVertexShader(m_depthVs);
        GX2SetPixelShader(m_depthPs);
        m_boundShader = BoundShadowShader::DepthStatic;
    }

    const Matrix4x4 lightMVP = m_lightViewProj * modelMatrix;
    alignas(256) float ubo[16];
    std::memcpy(ubo, lightMVP.m, sizeof(ubo));
    GX2SetVertexUniformReg(0, 16, ubo);

    GX2RSetAttributeBuffer(&vbo, 0, vertexStride, 0);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, &ibo,
                    use32BitIndices ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16,
                    indexCount, 0, 0, 1);
}

void ShadowMapRendererGX2::RenderSkinnedCaster(const StaticMesh& skinnedMesh,
                                               const Matrix4x4& modelMatrix,
                                               const Matrix4x4* boneMatrices,
                                               uint32_t boneCount) {
    if (!m_initialized || !m_skinShaderLoaded || !skinnedMesh.IsLoaded() ||
        !skinnedMesh.GetVBO() || !skinnedMesh.GetIBO() || skinnedMesh.GetIndexCount() == 0u ||
        !boneMatrices || boneCount == 0u ||
        skinnedMesh.GetHeader().vertexStride < SKINNED_VERTEX_STRIDE) {
        return;
    }

    if (m_boundShader != BoundShadowShader::DepthSkin) {
        GX2SetFetchShader(&m_depthSkinFs);
        GX2SetVertexShader(m_depthSkinVs);
        GX2SetPixelShader(m_depthSkinPs);
        m_boundShader = BoundShadowShader::DepthSkin;
    }

    const Matrix4x4 lightMVP = m_lightViewProj * modelMatrix;
    alignas(256) float mvpBuf[16];
    alignas(256) float bonePaletteBuf[24 * 16];
    std::memcpy(mvpBuf, lightMVP.m, sizeof(mvpBuf));

    const uint32_t clampedBones = (boneCount > 24u) ? 24u : boneCount;
    const Matrix4x4 ident = Matrix4x4::Identity();
    for (uint32_t b = 0u; b < clampedBones; ++b) {
        std::memcpy(&bonePaletteBuf[b * 16u], boneMatrices[b].m, 16u * sizeof(float));
    }
    for (uint32_t b = clampedBones; b < 24u; ++b) {
        std::memcpy(&bonePaletteBuf[b * 16u], ident.m, 16u * sizeof(float));
    }

    GX2SetVertexUniformReg(m_depthSkinMvpReg, 16u, mvpBuf);
    GX2SetVertexUniformReg(m_depthSkinBonesReg, 24u * 16u, bonePaletteBuf);

    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(skinnedMesh.GetVBO()), 0u,
                           skinnedMesh.GetHeader().vertexStride, 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES,
                    const_cast<GX2RBuffer*>(skinnedMesh.GetIBO()),
                    (skinnedMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16,
                    skinnedMesh.GetIndexCount(), 0u, 0u, 1u);
}

void ShadowMapRendererGX2::EndShadowPass(GX2ContextState* contextState,
                                         GX2ColorBuffer* restoreColor,
                                         GX2DepthBuffer* restoreDepth,
                                         uint32_t restoreWidth,
                                         uint32_t restoreHeight) {
    if (!m_initialized) return;

    GX2Flush();
    if (m_shadowDepthBuffer.surface.image != nullptr) {
        GX2Invalidate(GX2_INVALIDATE_MODE_DEPTH_BUFFER, m_shadowDepthBuffer.surface.image,
                      m_shadowDepthBuffer.surface.imageSize);
    }
    if (m_shadowTexture.surface.image != nullptr) {
        GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, m_shadowTexture.surface.image,
                      m_shadowTexture.surface.imageSize);
    }

    if (contextState) {
        GX2SetContextState(contextState);
    }
    if (restoreColor) {
        GX2SetColorBuffer(restoreColor, GX2_RENDER_TARGET_0);
    }
    if (restoreDepth) {
        GX2SetDepthBuffer(restoreDepth);
    }
    GX2SetViewport(0.0f, 0.0f, static_cast<float>(restoreWidth), static_cast<float>(restoreHeight), 0.0f, 1.0f);
    GX2SetScissor(0, 0, restoreWidth, restoreHeight);
    GX2SetPolygonOffset(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    GX2SetPolygonControl(GX2_FRONT_FACE_CCW, FALSE, FALSE, FALSE,
                         GX2_POLYGON_MODE_TRIANGLE, GX2_POLYGON_MODE_TRIANGLE,
                         FALSE, FALSE, FALSE);
    GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA);
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
    RHIPipelineCache::Instance().Invalidate();
    if (m_shadowPassStartTicks != 0u) {
        const uint64_t endTicks = PlatformClock::GetPerformanceCounter();
        const uint64_t delta = (endTicks >= m_shadowPassStartTicks) ? (endTicks - m_shadowPassStartTicks) : 0u;
        EngineProfiler::Instance().AddZoneTicks(ProfileZone::ShadowPass, delta);
        m_shadowPassStartTicks = 0u;
    }
}

void ShadowMapRendererGX2::BindShadowMap(uint32_t texSlot, uint32_t samplerSlot) const {
    if (!m_initialized || !m_surfaceCreated) return;
    GX2SetPixelTexture(const_cast<GX2Texture*>(&m_shadowTexture), texSlot);
    GX2SetPixelSampler(const_cast<GX2Sampler*>(&m_shadowSampler), samplerSlot);
}

void ShadowMapRendererGX2::BindShadowMapRaw(uint32_t texSlot, uint32_t samplerSlot) const {
    if (!m_initialized || !m_surfaceCreated) return;
    GX2SetPixelTexture(const_cast<GX2Texture*>(&m_shadowTexture), texSlot);
    GX2SetPixelSampler(const_cast<GX2Sampler*>(&m_rawDepthSampler), samplerSlot);
}
#endif

} // namespace Neleo
