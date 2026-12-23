#include "Graphics/ForwardRendererGX2.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Graphics/Mesh/MorphTargetMesh.hpp"
#include "Graphics/DecalSystem.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/AssetManager.hpp"
#if defined(__WIIU__) || defined(__wiiu__)
#include "Core/Window.hpp"
#endif
#include "Graphics/SkyboxShaderBinary.hpp"
#include "Graphics/AdvancedMeshShaderBinary.hpp"
#include "Graphics/AdvancedSkelShaderBinary.hpp"
#include "Graphics/InstancedMeshShaderBinary.hpp"
#include "Graphics/ShadowDepthShaderBinary.hpp"
#include "Graphics/PBRMeshShaderBinary.hpp"
#include "Graphics/PBRVariantsShaderBinary.hpp"
#include "Graphics/PBRSpecializedShaderBinary.hpp"
#include "Graphics/PBRLightmapShaderBinary.hpp"
#include "Graphics/WaterGlassShaderBinary.hpp"
#include "Graphics/HDRFogShaderBinary.hpp"
#include "Graphics/NPRProcShaderBinary.hpp"
#include "Graphics/SkydomeAtmoShaderBinary.hpp"
#include "Graphics/SoftParticleShaderBinary.hpp"
#include "Graphics/MorphPBRShaderBinary.hpp"
#include "Graphics/DecalShaderBinary.hpp"
#include "Graphics/PBRClusteredShaderBinary.hpp"
#include "Graphics/SoftParticleInstShaderBinary.hpp"
#include "Graphics/ClusteredLightCuller.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <algorithm>
#include <cstring>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/registers.h>
#include <gx2/mem.h>
#include <gx2/state.h>
#include <gx2/clear.h>
#include <gx2/enum.h>
#include <gx2/utils.h>
#include <gfd.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo {

#if defined(__WIIU__) || defined(__wiiu__)
namespace {
void UploadSkinnedVertexUniforms(uint32_t mvpOffset,
                                 uint32_t modelOffset,
                                 uint32_t bonesOffset,
                                 const Matrix4x4& vpMatrix,
                                 const Matrix4x4& modelMatrix,
                                 const Matrix4x4* boneMatrices,
                                 uint32_t boneCount) {
    alignas(256) float mvpBuf[16];
    alignas(256) float modelBuf[16];
    alignas(256) float bonePaletteBuf[24 * 16];

    const Matrix4x4 mvp = vpMatrix * modelMatrix;
    std::memcpy(mvpBuf, mvp.m, sizeof(mvpBuf));
    std::memcpy(modelBuf, modelMatrix.m, sizeof(modelBuf));

    const uint32_t clampedBones = (boneCount > 24u) ? 24u : boneCount;
    const Matrix4x4 ident = Matrix4x4::Identity();
    for (uint32_t b = 0u; b < clampedBones; ++b) {
        std::memcpy(&bonePaletteBuf[b * 16u], boneMatrices[b].m, 16u * sizeof(float));
    }
    for (uint32_t b = clampedBones; b < 24u; ++b) {
        std::memcpy(&bonePaletteBuf[b * 16u], ident.m, 16u * sizeof(float));
    }

    GX2SetVertexUniformReg(mvpOffset, 16u, mvpBuf);
    GX2SetVertexUniformReg(modelOffset, 16u, modelBuf);
    GX2SetVertexUniformReg(bonesOffset, 24u * 16u, bonePaletteBuf);
}
} // namespace
#endif

ForwardRendererGX2& ForwardRendererGX2::Instance() noexcept {
    static ForwardRendererGX2 s_instance;
    return s_instance;
}

bool ForwardRendererGX2::Initialize() {
    if (m_initialized) return true;

#if defined(__WIIU__) || defined(__wiiu__)
    if (!InitSkyShader())      { Shutdown(); return false; }
    if (!InitMeshShader())     { Shutdown(); return false; }
    if (!InitSkinningShader()) { Shutdown(); return false; }
    (void)InitInstancedShader();
    (void)InitDepthPrePassShader();
    (void)InitPBRShader();
    (void)InitPBRVariants();
    (void)InitWaterGlassShader();
    (void)InitHDRFogShader();
    (void)InitNPRProcShader();
    (void)InitPBRSpecializedShaders();
    (void)InitPBRInstancedShader();
    (void)InitAtmosphericAndParticleShaders();
    (void)InitMorphTargetShader();
    (void)InitDecalShader();
    (void)InitClusteredPBRShader();

    GX2InitSampler(&m_depthPointSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);
    GX2InitSamplerXYFilter(&m_depthPointSampler, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_depthPointSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_depthPointSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_depthPointSampler, 0.0f, 0.0f, 0.0f);
    m_depthPointSamplerCreated = true;

    // Inicializar Samplers GX2 (todos los samplers single-mip fijan MIP_FILTER_NONE + MIP_PERF_DISABLE + LOD 0..0
    // para evitar bloqueos TA/TD en AMD Latte R700 cuando MIP_ADDRESS == NULL)
    GX2InitSampler(&m_skySampler, GX2_TEX_CLAMP_MODE_WRAP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerXYFilter(&m_skySampler, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_skySampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_skySampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_skySampler, 0.0f, 0.0f, 0.0f);

    GX2InitSampler(&m_meshSampler, GX2_TEX_CLAMP_MODE_WRAP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerLOD(&m_meshSampler, 0.0f, 10.0f, 0.0f);
    GX2InitSampler(&m_meshNoMipSampler, GX2_TEX_CLAMP_MODE_WRAP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerZMFilter(&m_meshNoMipSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_meshNoMipSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_meshNoMipSampler, 0.0f, 0.0f, 0.0f);
    ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile());
    ApplyTextureFilterMode(EngineConfig::Instance().graphics.textureFilter);

    GX2InitSampler(&m_cubeSampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);
    GX2InitSamplerXYFilter(&m_cubeSampler, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_cubeSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_cubeSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_cubeSampler, 0.0f, 0.0f, 0.0f);
    m_cubeSamplerCreated = true;

    // Textura neutra 4x4 (0,0,0,0) en búfer estático alineado a 256B (0 leaks en MemoryManager).
    // Activa la ruta vColor.rgb en advanced_mesh_gx2.frag cuando diffuseTexture == nullptr.
    alignas(256) static uint8_t s_defaultNeutralTexData[4096]{};
    std::memset(&m_defaultNeutralTex, 0, sizeof(m_defaultNeutralTex));
    m_defaultNeutralTex.surface.dim       = GX2_SURFACE_DIM_TEXTURE_2D;
    m_defaultNeutralTex.surface.width     = 4;
    m_defaultNeutralTex.surface.height    = 4;
    m_defaultNeutralTex.surface.depth     = 1;
    m_defaultNeutralTex.surface.mipLevels = 1;
    m_defaultNeutralTex.surface.format    = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    m_defaultNeutralTex.surface.aa        = GX2_AA_MODE1X;
    m_defaultNeutralTex.surface.use       = GX2_SURFACE_USE_TEXTURE;
    m_defaultNeutralTex.surface.tileMode  = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(&m_defaultNeutralTex.surface);
    if (m_defaultNeutralTex.surface.imageSize <= sizeof(s_defaultNeutralTexData)) {
        std::memset(s_defaultNeutralTexData, 0, m_defaultNeutralTex.surface.imageSize);
        m_defaultNeutralTex.surface.image    = s_defaultNeutralTexData;
        m_defaultNeutralTex.viewFirstMip     = 0;
        m_defaultNeutralTex.viewNumMips      = 1;
        m_defaultNeutralTex.viewFirstSlice   = 0;
        m_defaultNeutralTex.viewNumSlices    = 1;
        m_defaultNeutralTex.compMap          = 0x00010203;
        GX2InitTextureRegs(&m_defaultNeutralTex);
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, s_defaultNeutralTexData, m_defaultNeutralTex.surface.imageSize);
        m_defaultTexCreated = true;
    }

    alignas(256) static uint8_t s_defaultWhiteTexData[4096]{};
    m_defaultWhiteTex = m_defaultNeutralTex;
    if (m_defaultWhiteTex.surface.imageSize <= sizeof(s_defaultWhiteTexData)) {
        std::memset(s_defaultWhiteTexData, 0xFF, m_defaultWhiteTex.surface.imageSize);
        m_defaultWhiteTex.surface.image = s_defaultWhiteTexData;
        GX2InitTextureRegs(&m_defaultWhiteTex);
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, s_defaultWhiteTexData, m_defaultWhiteTex.surface.imageSize);
        m_defaultWhiteTexCreated = true;
    }

    // CubeMap neutro fallback 1x1 (6 caras) en bufer estatico alineado a 256B (0 leaks)
    alignas(256) static uint8_t s_defaultNeutralCubeData[16384]{};
    std::memset(&m_defaultNeutralCubeMap, 0, sizeof(m_defaultNeutralCubeMap));
    m_defaultNeutralCubeMap.surface.dim       = GX2_SURFACE_DIM_TEXTURE_CUBE;
    m_defaultNeutralCubeMap.surface.width     = 4;
    m_defaultNeutralCubeMap.surface.height    = 4;
    m_defaultNeutralCubeMap.surface.depth     = 6;
    m_defaultNeutralCubeMap.surface.mipLevels = 1;
    m_defaultNeutralCubeMap.surface.format    = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    m_defaultNeutralCubeMap.surface.aa        = GX2_AA_MODE1X;
    m_defaultNeutralCubeMap.surface.use       = GX2_SURFACE_USE_TEXTURE;
    m_defaultNeutralCubeMap.surface.tileMode  = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(&m_defaultNeutralCubeMap.surface);
    if (m_defaultNeutralCubeMap.surface.imageSize <= sizeof(s_defaultNeutralCubeData)) {
        std::memset(s_defaultNeutralCubeData, 0, m_defaultNeutralCubeMap.surface.imageSize);
        m_defaultNeutralCubeMap.surface.image  = s_defaultNeutralCubeData;
        m_defaultNeutralCubeMap.viewFirstMip   = 0;
        m_defaultNeutralCubeMap.viewNumMips    = 1;
        m_defaultNeutralCubeMap.viewFirstSlice = 0;
        m_defaultNeutralCubeMap.viewNumSlices  = 6;
        m_defaultNeutralCubeMap.compMap        = 0x00010203;
        GX2InitTextureRegs(&m_defaultNeutralCubeMap);
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, s_defaultNeutralCubeData, m_defaultNeutralCubeMap.surface.imageSize);
        m_defaultCubeCreated = true;
    }
#endif

    m_brdfLutCreated = Graphics::TextureLoaderGX2::CreateProceduralBRDFLUT(m_brdfLutTex, 64u, 64u, "Forward_BRDFLUT");
    m_initialized = true;
    return true;
}

void ForwardRendererGX2::Shutdown() {
#if defined(__WIIU__) || defined(__wiiu__)
    bool anyPbrVariant = false;
    for (const auto& v : m_pbrVariants) {
        if (v.loaded || v.vs != nullptr) {
            anyPbrVariant = true;
            break;
        }
    }
    const bool hasGpuResources =
        m_skyShaderLoaded || m_meshShaderLoaded || m_skelShaderLoaded ||
        m_instShaderLoaded || m_depthPreShaderLoaded || m_pbrShaderLoaded || anyPbrVariant ||
        m_waterGlassShaderLoaded || m_hdrFogPipe.loaded || m_nprProcPipe.loaded || m_pbrInstShaderLoaded ||
        m_pbrPomPipe.loaded || m_pbrClearcoatPipe.loaded || m_pbrClothSssPipe.loaded || m_pbrLightmapPipe.loaded ||
        m_atmoSkyPipe.loaded || m_softParticlePipe.loaded || m_softPartBatchPipe.loaded || m_morphPipe.loaded || m_decalPipe.loaded ||
        m_clusteredPipe.loaded || m_clusteredTexCreated ||
        m_instanceBufferCreated || m_brdfLutCreated || m_pbrInstShadowLoaded || (m_softParticleRingBuffer != nullptr) ||
        m_skyVs || m_meshVs || m_skelVs || m_instVs || m_depthPreVs || m_pbrVs ||
        m_waterGlassVs || m_hdrFogPipe.vs || m_nprProcPipe.vs || m_pbrInstVs || m_pbrInstShadowVs ||
        m_pbrPomPipe.vs || m_pbrClearcoatPipe.vs || m_pbrClothSssPipe.vs || m_pbrLightmapPipe.vs ||
        m_atmoSkyPipe.vs || m_softParticlePipe.vs || m_softPartBatchPipe.vs || m_morphPipe.vs || m_decalPipe.vs || m_clusteredPipe.vs;
    if (hasGpuResources && ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }

    // Liberacion incondicional de cualquier puntero no nulo (0 leaks ante fallos parciales de Init*)
    auto freeShaderPtrs = [](GX2VertexShader*& vs, void*& vsPgm, GX2PixelShader*& ps, void*& psPgm, void*& fsPgm) {
        if (vs)    { void* raw = static_cast<void*>(vs); MemoryManager::Instance().Free(raw); vs = nullptr; }
        if (vsPgm) { MemoryManager::Instance().FreeAligned(vsPgm); vsPgm = nullptr; }
        if (ps)    { void* raw = static_cast<void*>(ps); MemoryManager::Instance().Free(raw); ps = nullptr; }
        if (psPgm) { MemoryManager::Instance().FreeAligned(psPgm); psPgm = nullptr; }
        if (fsPgm) { MemoryManager::Instance().FreeAligned(fsPgm); fsPgm = nullptr; }
    };

    freeShaderPtrs(m_skyVs, m_skyVsProgram, m_skyPs, m_skyPsProgram, m_skyFsProgram);
    m_skyShaderLoaded = false;

    freeShaderPtrs(m_meshVs, m_meshVsProgram, m_meshPs, m_meshPsProgram, m_meshFsProgram);
    m_meshShaderLoaded = false;

    freeShaderPtrs(m_skelVs, m_skelVsProgram, m_skelPs, m_skelPsProgram, m_skelFsProgram);
    m_skelMvpRegOffset = 0u;
    m_skelModelRegOffset = 16u;
    m_skelBonesRegOffset = 32u;
    m_skelDiffuseSlot = 0u;
    m_skelShaderLoaded = false;

    if (m_instanceBufferCreated) {
        GX2RDestroyBufferEx(&m_instanceMatrixBuffer, GX2R_RESOURCE_BIND_NONE);
        std::memset(&m_instanceMatrixBuffer, 0, sizeof(m_instanceMatrixBuffer));
        m_instanceBufferCreated = false;
    }
    freeShaderPtrs(m_instVs, m_instVsProgram, m_instPs, m_instPsProgram, m_instFsProgram);
    m_instShaderLoaded = false;

    if (m_depthPreVs)        { void* raw = static_cast<void*>(m_depthPreVs); MemoryManager::Instance().Free(raw); m_depthPreVs = nullptr; }
    if (m_depthPreVsProgram) { MemoryManager::Instance().FreeAligned(m_depthPreVsProgram); m_depthPreVsProgram = nullptr; }
    if (m_depthPrePs)        { void* raw = static_cast<void*>(m_depthPrePs); MemoryManager::Instance().Free(raw); m_depthPrePs = nullptr; }
    if (m_depthPrePsProgram) { MemoryManager::Instance().FreeAligned(m_depthPrePsProgram); m_depthPrePsProgram = nullptr; }
    if (m_depthPreFsProgram) { MemoryManager::Instance().FreeAligned(m_depthPreFsProgram); m_depthPreFsProgram = nullptr; }
    m_depthPreShaderLoaded = false;
    m_inDepthPrePass = false;
    m_depthPrePassEnabled = false;

    freeShaderPtrs(m_pbrVs, m_pbrVsProgram, m_pbrPs, m_pbrPsProgram, m_pbrFsProgram);
    m_pbrDiffuseSlot = 0;
    m_pbrSkyboxSlot = -1;
    m_pbrShadowSlot = 1;
    m_pbrShaderLoaded = false;

    for (auto& v : m_pbrVariants) {
        freeShaderPtrs(v.vs, v.vsProgram, v.ps, v.psProgram, v.fsProgram);
        v.diffuseSlot = 0;
        v.skyboxSlot = -1;
        v.shadowSlot = -1;
        v.brdfLutSlot = -1;
        v.lightmapSlot = -1;
        v.loaded = false;
    }

    freeShaderPtrs(m_waterGlassVs, m_waterGlassVsProgram, m_waterGlassPs, m_waterGlassPsProgram, m_waterGlassFsProgram);
    m_waterGlassDiffuseSlot = 0;
    m_waterGlassSkyboxSlot = -1;
    m_waterGlassShaderLoaded = false;

    freeShaderPtrs(m_hdrFogPipe.vs, m_hdrFogPipe.vsProgram, m_hdrFogPipe.ps, m_hdrFogPipe.psProgram, m_hdrFogPipe.fsProgram);
    m_hdrFogPipe.diffuseSlot = 0;
    m_hdrFogPipe.skyboxSlot = -1;
    m_hdrFogPipe.shadowSlot = -1;
    m_hdrFogPipe.loaded = false;

    freeShaderPtrs(m_nprProcPipe.vs, m_nprProcPipe.vsProgram, m_nprProcPipe.ps, m_nprProcPipe.psProgram, m_nprProcPipe.fsProgram);
    m_nprProcPipe.diffuseSlot = -1;
    m_nprProcPipe.skyboxSlot = -1;
    m_nprProcPipe.shadowSlot = -1;
    m_nprProcPipe.loaded = false;

    for (PBRShaderPipeline* specPipe : {&m_pbrPomPipe, &m_pbrClearcoatPipe, &m_pbrClothSssPipe, &m_pbrLightmapPipe, &m_atmoSkyPipe, &m_softParticlePipe, &m_softPartBatchPipe, &m_morphPipe, &m_decalPipe, &m_clusteredPipe}) {
        freeShaderPtrs(specPipe->vs, specPipe->vsProgram, specPipe->ps, specPipe->psProgram, specPipe->fsProgram);
        specPipe->diffuseSlot = 0;
        specPipe->skyboxSlot = -1;
        specPipe->shadowSlot = -1;
        specPipe->brdfLutSlot = -1;
        specPipe->lightmapSlot = -1;
        specPipe->loaded = false;
    }
    if (m_softParticleRingBuffer) {
        MemoryManager::Instance().FreeAligned(m_softParticleRingBuffer);
        m_softParticleRingBuffer = nullptr;
    }
    m_softParticleFrameSlice = 0u;
    m_softParticleWriteCursor = 0u;
    for (uint32_t s = 0u; s < CLUSTER_TEX_SLOTS; ++s) {
        if (m_clusterGridTexData[s]) {
            MemoryManager::Instance().FreeAligned(m_clusterGridTexData[s]);
            m_clusterGridTexData[s] = nullptr;
        }
        if (m_lightDataTexData[s]) {
            MemoryManager::Instance().FreeAligned(m_lightDataTexData[s]);
            m_lightDataTexData[s] = nullptr;
        }
    }
    std::memset(m_clusterGridTex, 0, sizeof(m_clusterGridTex));
    std::memset(m_lightDataTex, 0, sizeof(m_lightDataTex));
    m_clusterTexSlot = 0u;
    m_clusteredTexCreated = false;
    m_uploadedClusterGen = 0u;
    m_uploadedClusterPtr = nullptr;
    m_activeClusteredCuller = nullptr;
    m_depthPointSamplerCreated = false;
    m_defaultWhiteTexCreated = false;

    void* dummyFs = nullptr;
    freeShaderPtrs(m_pbrInstVs, m_pbrInstVsProgram, m_pbrInstPs, m_pbrInstPsProgram, dummyFs);
    m_pbrInstDiffuseSlot = 0;
    m_pbrInstSkyboxSlot = -1;
    m_pbrInstBrdfLutSlot = -1;
    m_pbrInstShaderLoaded = false;

    void* dummyFs2 = nullptr;
    freeShaderPtrs(m_pbrInstShadowVs, m_pbrInstShadowVsProgram, m_pbrInstShadowPs, m_pbrInstShadowPsProgram, dummyFs2);
    m_pbrInstShadowDiffuseSlot = 0;
    m_pbrInstShadowSkyboxSlot = -1;
    m_pbrInstShadowBrdfLutSlot = -1;
    m_pbrInstShadowMapSlot = -1;
    m_pbrInstShadowLoaded = false;

    m_boundShaderKind = BoundShaderKind::None;
    m_boundPbrVariantIndex = 0xFFu;
#endif
    if (m_brdfLutCreated) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_brdfLutTex);
        m_brdfLutCreated = false;
    }
    m_renderQueue.Clear();
    m_initialized = false;
}

void ForwardRendererGX2::BeginFrame(const Point3D& camPos, const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
#if defined(__WIIU__) || defined(__wiiu__)
    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    // Sincronizar caché RHI tras Window::Clear() o pases 2D externos que mutan estado GX2
    RHIPipelineCache::Instance().Invalidate();
    m_boundShaderKind = BoundShaderKind::None;
    m_boundPbrVariantIndex = 0xFFu;
    // Rotar slice del Multi-Frame Ring Buffer de instancing (0 carreras CPU/GPU entre frames en vuelo)
    m_instanceFrameSlice = (m_instanceFrameSlice + 1u) % MAX_FRAMES_IN_FLIGHT;
    m_instanceWriteCursor = 0;
    m_softParticleFrameSlice = (m_softParticleFrameSlice + 1u) % MAX_FRAMES_IN_FLIGHT;
    m_softParticleWriteCursor = 0u;
#endif
    m_camPos = camPos;
    m_viewMatrix = viewMatrix;
    m_renderQueue.Clear();
    m_projMatrix = projMatrix;
    m_vpMatrix = projMatrix * viewMatrix;
    m_activeFrustum.ExtractFromViewProj(m_vpMatrix);
    m_frustumCulledCount = 0u;
    m_autoBatchedDraws = 0u;
    m_depthPrePassEnabled = false;
    m_drawCallsCount = 0;
    m_trianglesCount = 0;
    m_instancedDrawCalls = 0;
    m_instancedCount = 0;
    m_shadowMode = 0u;
    m_csmEnabled = false;
    m_activeClusteredCuller = nullptr;
    ClearActiveSHProbe();
}

void ForwardRendererGX2::SetActiveSHProbe(const SHProbeUniformBlock& block) noexcept {
    m_activeShProbe = block;
}

void ForwardRendererGX2::ClearActiveSHProbe() noexcept {
    std::memset(&m_activeShProbe, 0, sizeof(m_activeShProbe));
}

void ForwardRendererGX2::RenderSkydome(StaticMesh& skydomeMesh, GX2Texture* skyTexture) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!skydomeMesh.IsLoaded() || !skyTexture || !m_skyShaderLoaded) return;
    NELEO_PROFILE_SCOPE(ProfileZone::SkyboxWater);

    if (m_boundShaderKind != BoundShaderKind::Sky) {
        GX2SetFetchShader(&m_skyFs);
        GX2SetVertexShader(m_skyVs);
        GX2SetPixelShader(m_skyPs);
        m_boundShaderKind = BoundShaderKind::Sky;
    }

    // Cancelar traslación de la cámara para que el domo permanezca en el infinito óptico
    Matrix4x4 skyView = m_viewMatrix;
    skyView.m[12] = 0.0f;
    skyView.m[13] = 0.0f;
    skyView.m[14] = 0.0f;
    Matrix4x4 skyVP = m_projMatrix * skyView;

    alignas(256) float skyUniforms[16];
    std::memcpy(skyUniforms, skyVP.m, 16 * sizeof(float));
    GX2SetVertexUniformReg(0, 16, skyUniforms);

    const bool skyHasMips = (skyTexture->surface.mipLevels > 1u) && (skyTexture->surface.mipmaps != nullptr);
    GX2SetPixelTexture(skyTexture, 0);
    GX2SetPixelSampler(skyHasMips ? &m_meshSampler : &m_skySampler, 0);

    // Depth Test ON, Depth Write OFF (Z=W=1.0)
    RHIPipelineCache::Instance().BindState(RHIPipelineState(true, false, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false));

    if (skydomeMesh.GetVBO() && skydomeMesh.GetIBO() && skydomeMesh.GetIndexCount() > 0) {
        const GX2IndexType idxType = (skydomeMesh.GetHeader().indexFormat == 1) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
        GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(skydomeMesh.GetVBO()), 0, skydomeMesh.GetHeader().vertexStride, 0);
        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(skydomeMesh.GetIBO()), 
                        idxType, skydomeMesh.GetIndexCount(), 0, 0, 1);
        m_drawCallsCount += 1;
        m_trianglesCount += skydomeMesh.GetIndexCount() / 3;
    }
#else
    (void)skydomeMesh; (void)skyTexture;
#endif
}

void ForwardRendererGX2::RenderStaticMesh(const StaticMesh& mesh, 
                                         const Matrix4x4& modelMatrix, 
                                         GX2Texture* diffuseTexture,
                                         GX2Texture* envCubeMap,
                                         float reflectionIntensity,
                                         bool normalMapEnabled,
                                         float bumpScale,
                                         float ambientIntensity) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!mesh.IsLoaded() || !m_meshShaderLoaded) return;

    if (m_boundShaderKind != BoundShaderKind::Mesh) {
        GX2SetFetchShader(&m_meshFs);
        GX2SetVertexShader(m_meshVs);
        GX2SetPixelShader(m_meshPs);
        m_boundShaderKind = BoundShaderKind::Mesh;
    }

    Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[32];
    std::memcpy(&vsUniforms[0], mvp.m, 16 * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16 * sizeof(float));
    GX2SetVertexUniformReg(0, 32, vsUniforms);

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    alignas(256) float psParams[16];
    psParams[0] = m_camPos.x; psParams[1] = m_camPos.y; psParams[2] = m_camPos.z; psParams[3] = 0.0f; // uCamPosTime
    psParams[4] = lights.dirLightDir[0]; psParams[5] = lights.dirLightDir[1]; psParams[6] = lights.dirLightDir[2]; psParams[7] = lights.dirLightDir[3];
    psParams[8] = lights.dirLightColor[0]; psParams[9] = lights.dirLightColor[1]; psParams[10] = lights.dirLightColor[2]; psParams[11] = lights.dirLightColor[3];
    psParams[12] = (envCubeMap && m_cubeSamplerCreated) ? reflectionIntensity : 0.0f;                                                              // uMaterialParams.x
    psParams[13] = normalMapEnabled ? 1.0f : 0.0f;                                                   // uMaterialParams.y
    psParams[14] = bumpScale;                                                                        // uMaterialParams.z
    psParams[15] = ambientIntensity;                                                                 // uMaterialParams.w
    GX2SetPixelUniformReg(0, 16, psParams);

    const GX2Texture* activeDiffuseTex = diffuseTexture ? diffuseTexture : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
    BindMeshTextureAndSampler(activeDiffuseTex, 0u);
    if (m_cubeSamplerCreated) {
        GX2Texture* activeCube = envCubeMap ? envCubeMap : (m_defaultCubeCreated ? &m_defaultNeutralCubeMap : nullptr);
        if (activeCube) {
            GX2SetPixelTexture(activeCube, 1);
            GX2SetPixelSampler(&m_cubeSampler, 1);
        }
    }

    RHIPipelineCache::Instance().BindState(RHIPipelineState(true, true, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false));

    if (mesh.GetVBO() && mesh.GetIBO()) {
        const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
        GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 0, mesh.GetHeader().vertexStride, 0);
        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(mesh.GetIBO()), 
                        idxType, mesh.GetIndexCount(), 0, 0, 1);
        m_drawCallsCount += 1;
        m_trianglesCount += mesh.GetIndexCount() / 3;
    }
#else
    (void)mesh; (void)modelMatrix; (void)diffuseTexture; (void)envCubeMap;
    (void)reflectionIntensity; (void)normalMapEnabled; (void)bumpScale; (void)ambientIntensity;
#endif
}

void ForwardRendererGX2::RenderMeshBuffers(GX2RBuffer& vbo,
                                          GX2RBuffer& ibo,
                                          uint32_t indexCount,
                                          uint32_t vertexStride,
                                          const Matrix4x4& modelMatrix,
                                          GX2Texture* diffuseTexture,
                                          GX2Texture* envCubeMap,
                                          float reflectionIntensity,
                                          bool normalMapEnabled,
                                          float bumpScale,
                                          float ambientIntensity,
                                          bool use32BitIndices,
                                          BlendMode blendMode,
                                          bool depthTest,
                                          bool depthWrite,
                                          uint8_t depthCompare) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_meshShaderLoaded || indexCount == 0) return;

    if (m_boundShaderKind != BoundShaderKind::Mesh) {
        GX2SetFetchShader(&m_meshFs);
        GX2SetVertexShader(m_meshVs);
        GX2SetPixelShader(m_meshPs);
        m_boundShaderKind = BoundShaderKind::Mesh;
    }

    Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[32];
    std::memcpy(&vsUniforms[0], mvp.m, 16 * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16 * sizeof(float));
    GX2SetVertexUniformReg(0, 32, vsUniforms);

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    alignas(256) float psParams[16];
    psParams[0] = m_camPos.x; psParams[1] = m_camPos.y; psParams[2] = m_camPos.z; psParams[3] = 0.0f;
    psParams[4] = lights.dirLightDir[0]; psParams[5] = lights.dirLightDir[1]; psParams[6] = lights.dirLightDir[2]; psParams[7] = lights.dirLightDir[3];
    psParams[8] = lights.dirLightColor[0]; psParams[9] = lights.dirLightColor[1]; psParams[10] = lights.dirLightColor[2]; psParams[11] = lights.dirLightColor[3];
    psParams[12] = (envCubeMap && m_cubeSamplerCreated) ? reflectionIntensity : 0.0f;
    psParams[13] = normalMapEnabled ? 1.0f : 0.0f;
    psParams[14] = bumpScale;
    psParams[15] = ambientIntensity;
    GX2SetPixelUniformReg(0, 16, psParams);

    const GX2Texture* activeDiffuseTex = diffuseTexture ? diffuseTexture
                                      : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
    BindMeshTextureAndSampler(activeDiffuseTex, 0u);
    if (m_cubeSamplerCreated) {
        GX2Texture* activeCube = envCubeMap ? envCubeMap : (m_defaultCubeCreated ? &m_defaultNeutralCubeMap : nullptr);
        if (activeCube) {
            GX2SetPixelTexture(activeCube, 1);
            GX2SetPixelSampler(&m_cubeSampler, 1);
        }
    }

    RHIPipelineCache::Instance().BindState(RHIPipelineState(depthTest, depthWrite, depthCompare, blendMode, false));

    GX2RSetAttributeBuffer(&vbo, 0, vertexStride, 0);
    const GX2IndexType idxType = use32BitIndices ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, &ibo, idxType, indexCount, 0, 0, 1);
    m_drawCallsCount += 1;
    m_trianglesCount += indexCount / 3;
#else
    (void)vbo; (void)ibo; (void)indexCount; (void)vertexStride; (void)modelMatrix;
    (void)diffuseTexture; (void)envCubeMap; (void)reflectionIntensity;
    (void)normalMapEnabled; (void)bumpScale; (void)ambientIntensity;
    (void)use32BitIndices; (void)blendMode; (void)depthTest; (void)depthWrite; (void)depthCompare;
#endif
}

void ForwardRendererGX2::RenderSkinnedMesh(const StaticMesh& skinnedMesh,
                                           const Matrix4x4& modelMatrix,
                                           const Matrix4x4* boneMatrices,
                                           uint32_t boneCount,
                                           GX2Texture* diffuseTexture,
                                           GX2Texture* envCubeMap,
                                           float reflectionIntensity,
                                           bool clayMode) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!skinnedMesh.IsLoaded() || !skinnedMesh.GetVBO() || !skinnedMesh.GetIBO()) {
        return;
    }
    const bool isU32 = (skinnedMesh.GetHeader().indexFormat == 1);
    RenderSkinnedMesh(
        *const_cast<GX2RBuffer*>(skinnedMesh.GetVBO()),
        *const_cast<GX2RBuffer*>(skinnedMesh.GetIBO()),
        skinnedMesh.GetIndexCount(),
        skinnedMesh.GetHeader().vertexStride,
        modelMatrix,
        boneMatrices,
        boneCount,
        diffuseTexture,
        envCubeMap,
        reflectionIntensity,
        clayMode,
        isU32
    );
#else
    (void)skinnedMesh; (void)modelMatrix; (void)boneMatrices; (void)boneCount;
    (void)diffuseTexture; (void)envCubeMap; (void)reflectionIntensity; (void)clayMode;
#endif
}

#if defined(__WIIU__) || defined(__wiiu__)
void ForwardRendererGX2::BindMeshTextureAndSampler(const GX2Texture* tex, uint32_t slot) noexcept {
    if (!tex) return;
    GX2SetPixelTexture(const_cast<GX2Texture*>(tex), slot);
    const bool hasValidMipChain = (tex->surface.mipLevels > 1u) && (tex->surface.mipmaps != nullptr);
    GX2SetPixelSampler(hasValidMipChain ? &m_meshSampler : &m_meshNoMipSampler, slot);
}

void ForwardRendererGX2::BindSkinnedPipeline(GX2Texture* diffuseTexture,
                                               float reflectionIntensity,
                                               bool clayMode) {
    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    m_boundShaderKind = BoundShaderKind::None;
    GX2SetFetchShader(&m_skelFs);
    GX2SetVertexShader(m_skelVs);
    GX2SetPixelShader(m_skelPs);

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    alignas(256) float psParams[16];
    psParams[0] = m_camPos.x; psParams[1] = m_camPos.y; psParams[2] = m_camPos.z; psParams[3] = 0.0f;
    psParams[4] = lights.dirLightDir[0]; psParams[5] = lights.dirLightDir[1]; psParams[6] = lights.dirLightDir[2]; psParams[7] = lights.dirLightDir[3];
    psParams[8] = lights.dirLightColor[0]; psParams[9] = lights.dirLightColor[1]; psParams[10] = lights.dirLightColor[2]; psParams[11] = lights.dirLightColor[3];
    psParams[12] = reflectionIntensity;
    psParams[13] = clayMode ? 1.0f : 0.0f;
    psParams[14] = 2.0f;
    psParams[15] = 0.38f;
    GX2SetPixelUniformReg(0, 16, psParams);

    const GX2Texture* activeDiffuse = diffuseTexture ? diffuseTexture
                                    : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
    BindMeshTextureAndSampler(activeDiffuse, m_skelDiffuseSlot);

    RHIPipelineCache::Instance().BindState(RHIPipelineState(true, true, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false));
}
#endif

void ForwardRendererGX2::RenderSkinnedMesh(GX2RBuffer& vbo, 
                                          GX2RBuffer& ibo, 
                                          uint32_t indexCount, 
                                          uint32_t vertexStride,
                                          const Matrix4x4& modelMatrix, 
                                          const Matrix4x4* boneMatrices, 
                                          uint32_t boneCount,
                                          GX2Texture* diffuseTexture,
                                          GX2Texture* envCubeMap,
                                          float reflectionIntensity,
                                          bool clayMode,
                                          bool use32BitIndices) {
#if defined(__WIIU__) || defined(__wiiu__)
    (void)envCubeMap;
    if (!m_skelShaderLoaded || indexCount == 0 || boneCount == 0 || !boneMatrices ||
        vertexStride < SKINNED_VERTEX_STRIDE) {
        return;
    }

    BindSkinnedPipeline(diffuseTexture, reflectionIntensity, clayMode);
    m_boundShaderKind = BoundShaderKind::None;
    UploadSkinnedVertexUniforms(m_skelMvpRegOffset, m_skelModelRegOffset, m_skelBonesRegOffset,
                                m_vpMatrix, modelMatrix, boneMatrices, boneCount);

    const GX2IndexType idxType = use32BitIndices ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(&vbo, 0, vertexStride, 0);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, &ibo, idxType, indexCount, 0, 0, 1);
    m_drawCallsCount += 1;
    m_trianglesCount += indexCount / 3;
#else
    (void)vbo; (void)ibo; (void)indexCount; (void)vertexStride; (void)modelMatrix;
    (void)boneMatrices; (void)boneCount; (void)diffuseTexture; (void)envCubeMap;
    (void)reflectionIntensity; (void)clayMode; (void)use32BitIndices;
#endif
}

void ForwardRendererGX2::SubmitStaticMeshPBR(const StaticMesh& mesh,
                                             const Matrix4x4& modelMatrix,
                                             const MaterialPropertyBlock& material,
                                             uint32_t shadingMode) {
    if (!m_initialized || !mesh.IsLoaded()) {
        return;
    }
    if (m_frustumCullingEnabled && shadingMode != 6u &&
        !IsMeshVisibleInFrustum(mesh, modelMatrix, m_activeFrustum)) {
        ++m_frustumCulledCount;
        return;
    }
    if (!m_renderQueue.Submit(mesh, modelMatrix, material, shadingMode, m_camPos)) {
        // Fallback seguro si la cola alcanza MAX_COMMANDS: vaciar y encolar sin perder draws
        FlushRenderQueue();
        (void)m_renderQueue.Submit(mesh, modelMatrix, material, shadingMode, m_camPos);
    }
}

void ForwardRendererGX2::FlushRenderQueue() {
    if (m_renderQueue.GetCount() == 0u) {
        return;
    }
    NELEO_PROFILE_SCOPE(ProfileZone::QueueFlush);
    m_renderQueue.Sort();
    const uint32_t count = m_renderQueue.GetCount();

    // [OPT-462] Depth Pre-Pass opcional sobre la cubeta Opaque (ya ordenada Front-to-Back al frente de la cola)
    uint32_t prePassedOpaques = 0u;
    if (m_depthPrePassEnabled && IsDepthPrePassShaderLoaded()) {
        uint32_t opaqueCount = 0u;
        while (opaqueCount < count) {
            const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(opaqueCount);
            const bool isCutout = (cmd.material.blendMode == BlendMode::AlphaCutout) ||
                                  (cmd.shadingMode == 7u && cmd.material.materialParams[0] > 0.5f);
            if (cmd.material.blendMode != BlendMode::Opaque || isCutout || !cmd.material.depthWrite || !cmd.material.depthTest) {
                break;
            }
            ++opaqueCount;
        }
        if (opaqueCount >= 2u) {
            NELEO_PROFILE_SCOPE(ProfileZone::DepthPrePass);
            BeginDepthPrePass();
            for (uint32_t i = 0u; i < opaqueCount; ++i) {
                const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(i);
                if (cmd.mesh != nullptr && cmd.mesh->GetVBO() && cmd.mesh->GetIBO()) {
                    const bool use32 = (cmd.mesh->GetHeader().indexFormat == 1u);
                    RenderDepthPrePassBuffers(*const_cast<GX2RBuffer*>(cmd.mesh->GetVBO()),
                                              *const_cast<GX2RBuffer*>(cmd.mesh->GetIBO()),
                                              cmd.mesh->GetIndexCount(),
                                              cmd.mesh->GetHeader().vertexStride,
                                              cmd.modelMatrix,
                                              use32);
                }
            }
            EndDepthPrePass();
            prePassedOpaques = opaqueCount;
        }
    }

    const LightBlockUBO& activeLights = MaterialRegistry::Instance().GetActiveLightBlock();
#if defined(__WIIU__) || defined(__wiiu__)
    const bool pbrInstReady = m_pbrInstShaderLoaded && m_instShaderLoaded && m_instanceBufferCreated;
    const bool pbrInstShadowReady = pbrInstReady && m_pbrInstShadowLoaded;
#else
    const bool pbrInstReady = true;
    const bool pbrInstShadowReady = true;
#endif
    const bool anySpotActive = (activeLights.spotLightIntensity > 0.01f) ||
                               (activeLights.extraSpotIntensity[0] > 0.01f) ||
                               (activeLights.extraSpotIntensity[1] > 0.01f);
    const bool canAutoBatch = m_autoBatchingEnabled && pbrInstReady &&
                              (m_shadowMode == 0u || pbrInstShadowReady) &&
                              (activeLights.activePointLights == 0u) &&
                              !anySpotActive &&
                              (activeLights.areaLightColorIntensity[3] <= 0.01f);
    constexpr uint32_t kAutoBatchMinRun = 4u;
    constexpr uint32_t kAutoBatchMaxRun = 64u;
    Matrix4x4 batchMatrices[kAutoBatchMaxRun];

    MaterialPropertyBlock matBlock{};
    for (uint32_t i = 0u; i < count; ) {
        const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(i);
        if (cmd.mesh == nullptr) {
            ++i;
            continue;
        }
        cmd.material.ToBlock(matBlock);
        if (i < prePassedOpaques) {
            // Z-Buffer ya poblado en el Pre-Pass: desactivar escritura Z en pase de color para Early-Z/HiZ
            matBlock.depthWrite = false;
        }

        const ProfileZone itemZone = (cmd.shadingMode >= 4u && cmd.shadingMode <= 6u)
            ? ProfileZone::SkyboxWater
            : ProfileZone::OpaquePBR;
        NELEO_PROFILE_SCOPE(itemZone);

        if (canAutoBatch) {
            const uint32_t maxRun = (i < prePassedOpaques)
                ? std::min(kAutoBatchMaxRun, prePassedOpaques - i)
                : kAutoBatchMaxRun;
            const uint32_t runLen = m_renderQueue.FindAutoBatchRun(i, batchMatrices, maxRun);
            if (runLen >= kAutoBatchMinRun) {
                RenderStaticMeshInstanced(*cmd.mesh,
                                          batchMatrices,
                                          runLen,
                                          static_cast<GX2Texture*>(matBlock.diffuseTexture),
                                          static_cast<GX2Texture*>(matBlock.envCubeMap),
                                          &matBlock,
                                          true);
                m_autoBatchedDraws += runLen;
                i += runLen;
                continue;
            }
        }

        RenderStaticMeshPBR(*cmd.mesh, cmd.modelMatrix, matBlock, cmd.shadingMode);
        ++i;
    }
    m_renderQueue.Clear();
}

void ForwardRendererGX2::EndFrame() {
    FlushRenderQueue();
#if defined(__WIIU__) || defined(__wiiu__)
    m_boundShaderKind = BoundShaderKind::None;
#endif
}

#if defined(__WIIU__) || defined(__wiiu__)
bool ForwardRendererGX2::InitSkyShader() {
    if (m_skyShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    bool loaded = AssetManager::LoadBinaryFile("shaders/skydome_gx2.gsh", shaderData);
    if (!loaded || shaderData.empty()) {
        loaded = AssetManager::LoadBinaryFile("shaders/skybox_gx2.gsh", shaderData);
        if (!loaded || shaderData.empty()) {
            shaderData.assign(Neleo::SKYBOX_GX2_GSH_DATA, Neleo::SKYBOX_GX2_GSH_DATA + Neleo::SKYBOX_GX2_GSH_SIZE);
            loaded = true;
        }
    }

    if (loaded && !shaderData.empty()) {
        uint32_t vsHdrSize = GFDGetVertexShaderHeaderSize(0, shaderData.data());
        uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
        uint32_t psHdrSize = GFDGetPixelShaderHeaderSize(0, shaderData.data());
        uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
        if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
            return false;
        }

        m_skyVs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "Sky_VS_Hdr"));
        m_skyVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "Sky_VS_Prog");
        m_skyPs = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "Sky_PS_Hdr"));
        m_skyPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "Sky_PS_Prog");

        if (m_skyVs && m_skyVsProgram && m_skyPs && m_skyPsProgram &&
            GFDGetVertexShader(m_skyVs, m_skyVsProgram, 0, shaderData.data()) &&
            GFDGetPixelShader(m_skyPs, m_skyPsProgram, 0, shaderData.data())) {
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skyVsProgram, vsProgSize);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skyPsProgram, psProgSize);

            GX2AttribStream attrs[4]{};
            uint32_t numAttrs = 0;

            if (m_skyVs->attribVarCount > 0 && m_skyVs->attribVars != nullptr) {
                for (uint32_t i = 0; i < m_skyVs->attribVarCount && numAttrs < 4; ++i) {
                    const auto& var = m_skyVs->attribVars[i];
                    if (var.name && std::strcmp(var.name, "aPos") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, pos);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aNormal") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, normal);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aTexCoord") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, texCoord);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aColor") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, color);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    }
                }
            }

            if (numAttrs == 0) {
                // skydome_gx2.gsh contiene aPos (loc 0) y aTexCoord (loc 2)
                attrs[0].location = 0; attrs[0].buffer = 0; attrs[0].offset = offsetof(MeshVertex, pos);
                attrs[0].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32; attrs[0].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[0].aluDivisor = 0; attrs[0].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

                attrs[1].location = 2; attrs[1].buffer = 0; attrs[1].offset = offsetof(MeshVertex, texCoord);
                attrs[1].format = GX2_ATTRIB_FORMAT_FLOAT_32_32; attrs[1].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[1].aluDivisor = 0; attrs[1].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
                attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                numAttrs = 2;
            }

            uint32_t fsSize = GX2CalcFetchShaderSizeEx(numAttrs, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
            m_skyFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "Sky_FS_Prog");
            if (m_skyFsProgram) {
                GX2InitFetchShaderEx(&m_skyFs, static_cast<uint8_t*>(m_skyFsProgram), numAttrs, attrs,
                                     GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skyFsProgram, fsSize);
                m_skyShaderLoaded = true;
            }
        }
    }
    return m_skyShaderLoaded;
}

bool ForwardRendererGX2::InitMeshShader() {
    if (m_meshShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    bool loaded = AssetManager::LoadBinaryFile("shaders/advanced_mesh_gx2.gsh", shaderData);
    if (!loaded || shaderData.empty()) {
        shaderData.assign(ADVANCED_MESH_GX2_GSH_DATA, ADVANCED_MESH_GX2_GSH_DATA + ADVANCED_MESH_GX2_GSH_SIZE);
        loaded = true;
    }

    if (loaded && !shaderData.empty()) {
        uint32_t vsHdrSize = GFDGetVertexShaderHeaderSize(0, shaderData.data());
        uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
        uint32_t psHdrSize = GFDGetPixelShaderHeaderSize(0, shaderData.data());
        uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
        if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
            return false;
        }

        m_meshVs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "Mesh_VS_Hdr"));
        m_meshVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "Mesh_VS_Prog");
        m_meshPs = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "Mesh_PS_Hdr"));
        m_meshPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "Mesh_PS_Prog");

        if (m_meshVs && m_meshVsProgram && m_meshPs && m_meshPsProgram &&
            GFDGetVertexShader(m_meshVs, m_meshVsProgram, 0, shaderData.data()) &&
            GFDGetPixelShader(m_meshPs, m_meshPsProgram, 0, shaderData.data())) {
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_meshVsProgram, vsProgSize);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_meshPsProgram, psProgSize);

            GX2AttribStream attrs[4]{};
            uint32_t numAttrs = 0;

            if (m_meshVs->attribVarCount > 0 && m_meshVs->attribVars != nullptr) {
                for (uint32_t i = 0; i < m_meshVs->attribVarCount && numAttrs < 4; ++i) {
                    const auto& var = m_meshVs->attribVars[i];
                    if (var.name && std::strcmp(var.name, "aPos") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, pos);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aNormal") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, normal);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aTexCoord") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, texCoord);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    } else if (var.name && std::strcmp(var.name, "aColor") == 0) {
                        attrs[numAttrs].location = var.location;
                        attrs[numAttrs].buffer = 0;
                        attrs[numAttrs].offset = offsetof(MeshVertex, color);
                        attrs[numAttrs].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32;
                        attrs[numAttrs].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                        attrs[numAttrs].aluDivisor = 0;
                        attrs[numAttrs].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
                        attrs[numAttrs].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                        numAttrs++;
                    }
                }
            }

            if (numAttrs == 0) {
                attrs[0].location = 0; attrs[0].buffer = 0; attrs[0].offset = offsetof(MeshVertex, pos);
                attrs[0].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32; attrs[0].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[0].aluDivisor = 0; attrs[0].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

                attrs[1].location = 1; attrs[1].buffer = 0; attrs[1].offset = offsetof(MeshVertex, normal);
                attrs[1].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32; attrs[1].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[1].aluDivisor = 0; attrs[1].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

                attrs[2].location = 2; attrs[2].buffer = 0; attrs[2].offset = offsetof(MeshVertex, texCoord);
                attrs[2].format = GX2_ATTRIB_FORMAT_FLOAT_32_32; attrs[2].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[2].aluDivisor = 0; attrs[2].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
                attrs[2].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

                attrs[3].location = 3; attrs[3].buffer = 0; attrs[3].offset = offsetof(MeshVertex, color);
                attrs[3].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32; attrs[3].type = GX2_ATTRIB_INDEX_PER_VERTEX;
                attrs[3].aluDivisor = 0; attrs[3].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
                attrs[3].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;
                numAttrs = 4;
            }

            uint32_t fsSize = GX2CalcFetchShaderSizeEx(numAttrs, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
            m_meshFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "Mesh_FS_Prog");
            if (m_meshFsProgram) {
                GX2InitFetchShaderEx(&m_meshFs, static_cast<uint8_t*>(m_meshFsProgram), numAttrs, attrs,
                                     GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_meshFsProgram, fsSize);
                m_meshShaderLoaded = true;
            }
        }
    }
    return m_meshShaderLoaded;
}

bool ForwardRendererGX2::InitSkinningShader() {
    if (m_skelShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    bool loaded = AssetManager::LoadBinaryFile("shaders/advanced_skel_gx2.gsh", shaderData);
    if (!loaded || shaderData.empty()) {
        shaderData.assign(ADVANCED_SKEL_GX2_GSH_DATA, ADVANCED_SKEL_GX2_GSH_DATA + ADVANCED_SKEL_GX2_GSH_SIZE);
        loaded = true;
    }

    if (loaded && !shaderData.empty()) {
        uint32_t vsHdrSize = GFDGetVertexShaderHeaderSize(0, shaderData.data());
        uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
        uint32_t psHdrSize = GFDGetPixelShaderHeaderSize(0, shaderData.data());
        uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
        if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
            return false;
        }

        m_skelVs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "Skel_VS_Hdr"));
        m_skelVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "Skel_VS_Prog");
        m_skelPs = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "Skel_PS_Hdr"));
        m_skelPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "Skel_PS_Prog");

        if (m_skelVs && m_skelVsProgram && m_skelPs && m_skelPsProgram &&
            GFDGetVertexShader(m_skelVs, m_skelVsProgram, 0, shaderData.data()) &&
            GFDGetPixelShader(m_skelPs, m_skelPsProgram, 0, shaderData.data())) {
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skelVsProgram, vsProgSize);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skelPsProgram, psProgSize);

            m_skelMvpRegOffset = 0u;
            m_skelModelRegOffset = 16u;
            m_skelBonesRegOffset = 32u;
            if (m_skelVs->uniformVars) {
                for (uint32_t i = 0u; i < m_skelVs->uniformVarCount; ++i) {
                    const char* vname = m_skelVs->uniformVars[i].name;
                    if (!vname) continue;
                    if (std::strcmp(vname, "uMVP") == 0) {
                        m_skelMvpRegOffset = m_skelVs->uniformVars[i].offset;
                    } else if (std::strcmp(vname, "uModel") == 0) {
                        m_skelModelRegOffset = m_skelVs->uniformVars[i].offset;
                    } else if (std::strcmp(vname, "uBones") == 0 || std::strcmp(vname, "uBones[0]") == 0) {
                        m_skelBonesRegOffset = m_skelVs->uniformVars[i].offset;
                    }
                }
            }

            m_skelDiffuseSlot = 0u;
            if (m_skelPs->samplerVars) {
                for (uint32_t s = 0u; s < m_skelPs->samplerVarCount; ++s) {
                    const char* sname = m_skelPs->samplerVars[s].name;
                    if (sname && std::strcmp(sname, "uTexture") == 0) {
                        m_skelDiffuseSlot = m_skelPs->samplerVars[s].location;
                        break;
                    }
                }
            }

            GX2AttribStream attrs[6]{};
            attrs[0].location = 0; attrs[0].buffer = 0; attrs[0].offset = offsetof(SkinnedMeshVertex, pos);
            attrs[0].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32; attrs[0].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[0].aluDivisor = 0; attrs[0].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
            attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

            attrs[1].location = 1; attrs[1].buffer = 0; attrs[1].offset = offsetof(SkinnedMeshVertex, normal);
            attrs[1].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32; attrs[1].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[1].aluDivisor = 0; attrs[1].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
            attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

            attrs[2].location = 2; attrs[2].buffer = 0; attrs[2].offset = offsetof(SkinnedMeshVertex, texCoord);
            attrs[2].format = GX2_ATTRIB_FORMAT_FLOAT_32_32; attrs[2].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[2].aluDivisor = 0; attrs[2].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
            attrs[2].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

            attrs[3].location = 3; attrs[3].buffer = 0; attrs[3].offset = offsetof(SkinnedMeshVertex, color);
            attrs[3].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32; attrs[3].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[3].aluDivisor = 0; attrs[3].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
            attrs[3].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

            attrs[4].location = 4; attrs[4].buffer = 0; attrs[4].offset = offsetof(SkinnedMeshVertex, boneIndices);
            attrs[4].format = GX2_ATTRIB_FORMAT_UINT_8_8_8_8; attrs[4].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[4].aluDivisor = 0; attrs[4].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
            attrs[4].endianSwap = GX2_ENDIAN_SWAP_NONE;

            attrs[5].location = 5; attrs[5].buffer = 0; attrs[5].offset = offsetof(SkinnedMeshVertex, boneWeights);
            attrs[5].format = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32; attrs[5].type = GX2_ATTRIB_INDEX_PER_VERTEX;
            attrs[5].aluDivisor = 0; attrs[5].mask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
            attrs[5].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

            uint32_t fsSize = GX2CalcFetchShaderSizeEx(6, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
            m_skelFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "Skel_FS_Prog");
            if (m_skelFsProgram) {
                GX2InitFetchShaderEx(&m_skelFs, static_cast<uint8_t*>(m_skelFsProgram), 6, attrs,
                                     GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_skelFsProgram, fsSize);
                m_skelShaderLoaded = true;
            }
        }
    }
    return m_skelShaderLoaded;
}

bool ForwardRendererGX2::InitInstancedShader() {
    if (m_instShaderLoaded) return true;

    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/instanced_mesh_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(INSTANCED_MESH_GX2_GSH_DATA, INSTANCED_MESH_GX2_GSH_DATA + INSTANCED_MESH_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSize == 0 || vsProgSize == 0 || psHdrSize == 0 || psProgSize == 0) {
        return false;
    }

    auto cleanupInstPartial = [this]() {
        if (m_instVs)        { void* p = m_instVs; MemoryManager::Instance().Free(p); m_instVs = nullptr; }
        if (m_instVsProgram) { MemoryManager::Instance().FreeAligned(m_instVsProgram); m_instVsProgram = nullptr; }
        if (m_instPs)        { void* p = m_instPs; MemoryManager::Instance().Free(p); m_instPs = nullptr; }
        if (m_instPsProgram) { MemoryManager::Instance().FreeAligned(m_instPsProgram); m_instPsProgram = nullptr; }
        if (m_instFsProgram) { MemoryManager::Instance().FreeAligned(m_instFsProgram); m_instFsProgram = nullptr; }
    };

    m_instVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "Inst_VS_Hdr"));
    m_instVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "Inst_VS_Prog");
    m_instPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "Inst_PS_Hdr"));
    m_instPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "Inst_PS_Prog");

    if (!m_instVs || !m_instVsProgram || !m_instPs || !m_instPsProgram ||
        !GFDGetVertexShader(m_instVs, m_instVsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_instPs, m_instPsProgram, 0, shaderData.data())) {
        cleanupInstPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_instVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_instPsProgram, psProgSize);

    // 8 atributos: [0..3] geometria por vertice (buffer 0), [4..7] matriz de modelo por instancia (buffer 1, divisor 1)
    GX2AttribStream attrs[8]{};
    attrs[0] = {0, 0, static_cast<uint32_t>(offsetof(MeshVertex, pos)),      GX2_ATTRIB_FORMAT_FLOAT_32_32_32,    GX2_ATTRIB_INDEX_PER_VERTEX,   0, GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
    attrs[1] = {1, 0, static_cast<uint32_t>(offsetof(MeshVertex, normal)),   GX2_ATTRIB_FORMAT_FLOAT_32_32_32,    GX2_ATTRIB_INDEX_PER_VERTEX,   0, GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
    attrs[2] = {2, 0, static_cast<uint32_t>(offsetof(MeshVertex, texCoord)), GX2_ATTRIB_FORMAT_FLOAT_32_32,       GX2_ATTRIB_INDEX_PER_VERTEX,   0, GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
    attrs[3] = {3, 0, static_cast<uint32_t>(offsetof(MeshVertex, color)),    GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX,   0, GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W), GX2_ENDIAN_SWAP_DEFAULT};

    for (uint32_t col = 0; col < 4; ++col) {
        attrs[4 + col] = {
            4u + col, 1u, col * 16u,
            GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32,
            GX2_ATTRIB_INDEX_PER_INSTANCE,
            1u,
            GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W),
            GX2_ENDIAN_SWAP_DEFAULT
        };
    }

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(8, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_instFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "Inst_FS_Prog");
    if (!m_instFsProgram) {
        cleanupInstPartial();
        return false;
    }

    GX2InitFetchShaderEx(&m_instFs, static_cast<uint8_t*>(m_instFsProgram), 8, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_instFsProgram, fsSize);

    // Pre-alojar Multi-Frame Ring Buffer de matrices por instancia (3 frames * 1024 = 3072 matrices = 192 KB, 0 allocs a 60 FPS)
    std::memset(&m_instanceMatrixBuffer, 0, sizeof(m_instanceMatrixBuffer));
    m_instanceMatrixBuffer.flags = static_cast<GX2RResourceFlags>(
        GX2R_RESOURCE_BIND_VERTEX_BUFFER | GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ);
    m_instanceMatrixBuffer.elemSize  = sizeof(Matrix4x4);
    m_instanceMatrixBuffer.elemCount = INSTANCE_RING_CAPACITY;
    if (GX2RCreateBuffer(&m_instanceMatrixBuffer)) {
        m_instanceBufferCreated = true;
    } else {
        cleanupInstPartial();
        return false;
    }

    m_instShaderLoaded = m_instanceBufferCreated;
    return m_instShaderLoaded;
}

bool ForwardRendererGX2::InitDepthPrePassShader() {
    if (m_depthPreShaderLoaded) return true;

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

    auto cleanupDepthPartial = [this]() {
        if (m_depthPreVs)        { void* p = m_depthPreVs; MemoryManager::Instance().Free(p); m_depthPreVs = nullptr; }
        if (m_depthPreVsProgram) { MemoryManager::Instance().FreeAligned(m_depthPreVsProgram); m_depthPreVsProgram = nullptr; }
        if (m_depthPrePs)        { void* p = m_depthPrePs; MemoryManager::Instance().Free(p); m_depthPrePs = nullptr; }
        if (m_depthPrePsProgram) { MemoryManager::Instance().FreeAligned(m_depthPrePsProgram); m_depthPrePsProgram = nullptr; }
        if (m_depthPreFsProgram) { MemoryManager::Instance().FreeAligned(m_depthPreFsProgram); m_depthPreFsProgram = nullptr; }
    };

    m_depthPreVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "EarlyZ_VS_Hdr"));
    m_depthPreVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, "EarlyZ_VS_Prog");
    m_depthPrePs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "EarlyZ_PS_Hdr"));
    m_depthPrePsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, "EarlyZ_PS_Prog");

    if (!m_depthPreVs || !m_depthPreVsProgram || !m_depthPrePs || !m_depthPrePsProgram ||
        !GFDGetVertexShader(m_depthPreVs, m_depthPreVsProgram, 0, shaderData.data()) ||
        !GFDGetPixelShader(m_depthPrePs, m_depthPrePsProgram, 0, shaderData.data())) {
        cleanupDepthPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthPreVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthPrePsProgram, psProgSize);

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
    m_depthPreFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, "EarlyZ_FS_Prog");
    if (!m_depthPreFsProgram) {
        cleanupDepthPartial();
        return false;
    }

    GX2InitFetchShaderEx(&m_depthPreFs, static_cast<uint8_t*>(m_depthPreFsProgram), 1, &attr,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_depthPreFsProgram, fsSize);
    m_depthPreShaderLoaded = true;
    return true;
}
#endif

void ForwardRendererGX2::RenderStaticMeshWithMaterial(const StaticMesh& mesh,
                                                      const Matrix4x4& modelMatrix,
                                                      const MaterialPropertyBlock& material) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;
    RenderMeshBuffers(*const_cast<GX2RBuffer*>(mesh.GetVBO()),
                      *const_cast<GX2RBuffer*>(mesh.GetIBO()),
                      mesh.GetIndexCount(),
                      mesh.GetHeader().vertexStride,
                      modelMatrix,
                      static_cast<GX2Texture*>(material.diffuseTexture),
                      static_cast<GX2Texture*>(material.envCubeMap),
                      material.ubo.materialParams[0],
                      material.ubo.materialParams[1] > 0.5f,
                      material.ubo.materialParams[2],
                      material.ubo.materialParams[3],
                      mesh.GetHeader().indexFormat == 1,
                      material.blendMode,
                      material.depthTest,
                      material.depthWrite,
                      RHI_COMPARE_LEQUAL);
#else
    (void)mesh; (void)modelMatrix; (void)material;
#endif
}

#if defined(__WIIU__) || defined(__wiiu__)
namespace {
bool LoadPBRVariantFromGSH(const uint8_t* raw,
                           uint32_t rawSize,
                           const char* vsHdrTag,
                           const char* vsProgTag,
                           const char* psHdrTag,
                           const char* psProgTag,
                           const char* fsProgTag,
                           GX2VertexShader*& outVs,
                           void*& outVsProgram,
                           GX2PixelShader*& outPs,
                           void*& outPsProgram,
                           GX2FetchShader& outFs,
                           void*& outFsProgram,
                           int32_t& outDiffuseSlot,
                           int32_t& outSkyboxSlot,
                           int32_t* outShadowSlot,
                           int32_t* outBrdfLutSlot = nullptr,
                           int32_t* outLightmapSlot = nullptr) {
    if (!raw || rawSize == 0u) {
        return false;
    }

    const uint32_t vsHdrSize = GFDGetVertexShaderHeaderSize(0, raw);
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, raw);
    const uint32_t psHdrSize = GFDGetPixelShaderHeaderSize(0, raw);
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, raw);
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) {
        return false;
    }

    auto cleanupPartial = [&]() {
        if (outVs)        { void* p = outVs; MemoryManager::Instance().Free(p); outVs = nullptr; }
        if (outVsProgram) { MemoryManager::Instance().FreeAligned(outVsProgram); outVsProgram = nullptr; }
        if (outPs)        { void* p = outPs; MemoryManager::Instance().Free(p); outPs = nullptr; }
        if (outPsProgram) { MemoryManager::Instance().FreeAligned(outPsProgram); outPsProgram = nullptr; }
        if (outFsProgram) { MemoryManager::Instance().FreeAligned(outFsProgram); outFsProgram = nullptr; }
    };

    outVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, vsHdrTag));
    outVsProgram = MemoryManager::Instance().AllocAligned(256, vsProgSize, MemoryTag::ShaderProgram, vsProgTag);
    outPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, psHdrTag));
    outPsProgram = MemoryManager::Instance().AllocAligned(256, psProgSize, MemoryTag::ShaderProgram, psProgTag);

    if (!outVs || !outVsProgram || !outPs || !outPsProgram ||
        !GFDGetVertexShader(outVs, outVsProgram, 0, raw) ||
        !GFDGetPixelShader(outPs, outPsProgram, 0, raw)) {
        cleanupPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, outVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, outPsProgram, psProgSize);

    GX2AttribStream attrs[5]{};
    uint32_t numAttrs = 0u;
    if (outVs->attribVarCount > 0u && outVs->attribVars != nullptr) {
        for (uint32_t i = 0u; i < outVs->attribVarCount && numAttrs < 5u; ++i) {
            const auto& var = outVs->attribVars[i];
            if (!var.name) continue;
            if (std::strcmp(var.name, "aPos") == 0) {
                attrs[numAttrs] = {var.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, pos)),
                                   GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                                   GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
                ++numAttrs;
            } else if (std::strcmp(var.name, "aNormal") == 0) {
                attrs[numAttrs] = {var.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, normal)),
                                   GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                                   GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
                ++numAttrs;
            } else if (std::strcmp(var.name, "aTexCoord") == 0) {
                attrs[numAttrs] = {var.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, texCoord)),
                                   GX2_ATTRIB_FORMAT_FLOAT_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                                   GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
                ++numAttrs;
            } else if (std::strcmp(var.name, "aColor") == 0) {
                attrs[numAttrs] = {var.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, color)),
                                   GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                                   GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W), GX2_ENDIAN_SWAP_DEFAULT};
                ++numAttrs;
            } else if (std::strcmp(var.name, "aTexCoord2") == 0) {
                attrs[numAttrs] = {var.location, 1u, 0u,
                                   GX2_ATTRIB_FORMAT_FLOAT_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u,
                                   GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
                ++numAttrs;
            }
        }
    }
    if (numAttrs == 0u) {
        cleanupPartial();
        return false;
    }

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(numAttrs, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    outFsProgram = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::ShaderProgram, fsProgTag);
    if (!outFsProgram) {
        cleanupPartial();
        return false;
    }

    GX2InitFetchShaderEx(&outFs, static_cast<uint8_t*>(outFsProgram), numAttrs, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, outFsProgram, fsSize);

    // Reflexion dinamica de slots TMU desde samplerVars (inmune a dead-code elimination de CafeGLSL)
    outDiffuseSlot = -1;
    outSkyboxSlot  = -1;
    if (outShadowSlot) {
        *outShadowSlot = -1;
    }
    if (outBrdfLutSlot) {
        *outBrdfLutSlot = -1;
    }
    if (outLightmapSlot) {
        *outLightmapSlot = -1;
    }
    if (outPs->samplerVarCount > 0u && outPs->samplerVars != nullptr) {
        for (uint32_t s = 0u; s < outPs->samplerVarCount; ++s) {
            const auto& svar = outPs->samplerVars[s];
            if (!svar.name) continue;
            if (std::strcmp(svar.name, "uTexture") == 0) {
                outDiffuseSlot = static_cast<int32_t>(svar.location);
            } else if (std::strcmp(svar.name, "uSkybox") == 0) {
                outSkyboxSlot = static_cast<int32_t>(svar.location);
            } else if (outShadowSlot && std::strcmp(svar.name, "uShadowMap") == 0) {
                *outShadowSlot = static_cast<int32_t>(svar.location);
            } else if (outBrdfLutSlot && std::strcmp(svar.name, "uBrdfLUT") == 0) {
                *outBrdfLutSlot = static_cast<int32_t>(svar.location);
            } else if (outLightmapSlot && std::strcmp(svar.name, "uLightmap") == 0) {
                *outLightmapSlot = static_cast<int32_t>(svar.location);
            }
        }
    }
    if (outDiffuseSlot < 0) {
        outDiffuseSlot = 0;
    }
    return true;
}
} // namespace
#endif

bool ForwardRendererGX2::InitPBRShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_pbrShaderLoaded) return true;
    m_pbrShaderLoaded = LoadPBRVariantFromGSH(
        PBR_MESH_GX2_GSH_DATA, PBR_MESH_GX2_GSH_SIZE,
        "PBR_VS_Hdr", "PBR_VS_Prog", "PBR_PS_Hdr", "PBR_PS_Prog", "PBR_FS_Prog",
        m_pbrVs, m_pbrVsProgram, m_pbrPs, m_pbrPsProgram, m_pbrFs, m_pbrFsProgram,
        m_pbrDiffuseSlot, m_pbrSkyboxSlot, &m_pbrShadowSlot);
    return m_pbrShaderLoaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitPBRVariants() {
#if defined(__WIIU__) || defined(__wiiu__)
    struct VariantDesc {
        PBRVariantIndex index;
        const uint8_t* data;
        uint32_t size;
        const char* vsHdr;
        const char* vsProg;
        const char* psHdr;
        const char* psProg;
        const char* fsProg;
        bool hasShadow;
    };
    static constexpr VariantDesc kDescs[static_cast<size_t>(PBRVariantIndex::Count)] = {
        {PBRVariantIndex::DirOnly,    PBR_DIR_GX2_GSH_DATA,        PBR_DIR_GX2_GSH_SIZE,
         "PBRDir_VS_Hdr",  "PBRDir_VS_Prog",  "PBRDir_PS_Hdr",  "PBRDir_PS_Prog",  "PBRDir_FS_Prog",  false},
        {PBRVariantIndex::DirBump,    PBR_DIR_BUMP_GX2_GSH_DATA,   PBR_DIR_BUMP_GX2_GSH_SIZE,
         "PBRDirB_VS_Hdr", "PBRDirB_VS_Prog", "PBRDirB_PS_Hdr", "PBRDirB_PS_Prog", "PBRDirB_FS_Prog", false},
        {PBRVariantIndex::MultiLight, PBR_MULTI_GX2_GSH_DATA,      PBR_MULTI_GX2_GSH_SIZE,
         "PBRMlt_VS_Hdr",  "PBRMlt_VS_Prog",  "PBRMlt_PS_Hdr",  "PBRMlt_PS_Prog",  "PBRMlt_FS_Prog",  false},
        {PBRVariantIndex::MultiBump,  PBR_MULTI_BUMP_GX2_GSH_DATA, PBR_MULTI_BUMP_GX2_GSH_SIZE,
         "PBRMltB_VS_Hdr", "PBRMltB_VS_Prog", "PBRMltB_PS_Hdr", "PBRMltB_PS_Prog", "PBRMltB_FS_Prog", false},
        {PBRVariantIndex::ShadowDir,  PBR_SHADOW_DIR_GX2_GSH_DATA, PBR_SHADOW_DIR_GX2_GSH_SIZE,
         "PBRShD_VS_Hdr",  "PBRShD_VS_Prog",  "PBRShD_PS_Hdr",  "PBRShD_PS_Prog",  "PBRShD_FS_Prog",  true},
        {PBRVariantIndex::Shadow,     PBR_SHADOW_GX2_GSH_DATA,     PBR_SHADOW_GX2_GSH_SIZE,
         "PBRShd_VS_Hdr",  "PBRShd_VS_Prog",  "PBRShd_PS_Hdr",  "PBRShd_PS_Prog",  "PBRShd_FS_Prog",  true}
    };

    bool allOk = true;
    for (const auto& d : kDescs) {
        auto& slot = m_pbrVariants[static_cast<size_t>(d.index)];
        if (slot.loaded) continue;
        slot.loaded = LoadPBRVariantFromGSH(
            d.data, d.size, d.vsHdr, d.vsProg, d.psHdr, d.psProg, d.fsProg,
            slot.vs, slot.vsProgram, slot.ps, slot.psProgram, slot.fs, slot.fsProgram,
            slot.diffuseSlot, slot.skyboxSlot, d.hasShadow ? &slot.shadowSlot : nullptr, &slot.brdfLutSlot);
        if (!slot.loaded) {
            allOk = false;
        }
    }
    return allOk;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitWaterGlassShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_waterGlassShaderLoaded) return true;
    m_waterGlassShaderLoaded = LoadPBRVariantFromGSH(
        WATER_GLASS_GX2_GSH_DATA, WATER_GLASS_GX2_GSH_SIZE,
        "WtrGls_VS_Hdr", "WtrGls_VS_Prog", "WtrGls_PS_Hdr", "WtrGls_PS_Prog", "WtrGls_FS_Prog",
        m_waterGlassVs, m_waterGlassVsProgram, m_waterGlassPs, m_waterGlassPsProgram, m_waterGlassFs, m_waterGlassFsProgram,
        m_waterGlassDiffuseSlot, m_waterGlassSkyboxSlot, nullptr);
    return m_waterGlassShaderLoaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitHDRFogShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_hdrFogPipe.loaded) return true;
    m_hdrFogPipe.loaded = LoadPBRVariantFromGSH(
        HDR_FOG_GX2_GSH_DATA, HDR_FOG_GX2_GSH_SIZE,
        "HdrFog_VS_Hdr", "HdrFog_VS_Prog", "HdrFog_PS_Hdr", "HdrFog_PS_Prog", "HdrFog_FS_Prog",
        m_hdrFogPipe.vs, m_hdrFogPipe.vsProgram, m_hdrFogPipe.ps, m_hdrFogPipe.psProgram, m_hdrFogPipe.fs, m_hdrFogPipe.fsProgram,
        m_hdrFogPipe.diffuseSlot, m_hdrFogPipe.skyboxSlot, nullptr);
    return m_hdrFogPipe.loaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitNPRProcShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_nprProcPipe.loaded) return true;
    m_nprProcPipe.loaded = LoadPBRVariantFromGSH(
        NPR_PROC_GX2_GSH_DATA, NPR_PROC_GX2_GSH_SIZE,
        "NPRProc_VS_Hdr", "NPRProc_VS_Prog", "NPRProc_PS_Hdr", "NPRProc_PS_Prog", "NPRProc_FS_Prog",
        m_nprProcPipe.vs, m_nprProcPipe.vsProgram, m_nprProcPipe.ps, m_nprProcPipe.psProgram, m_nprProcPipe.fs, m_nprProcPipe.fsProgram,
        m_nprProcPipe.diffuseSlot, m_nprProcPipe.skyboxSlot, nullptr);
    return m_nprProcPipe.loaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitPBRSpecializedShaders() {
#if defined(__WIIU__) || defined(__wiiu__)
    struct SpecDesc {
        PBRShaderPipeline* pipe;
        const uint8_t* data;
        uint32_t size;
        const char* vsHdr;
        const char* vsProg;
        const char* psHdr;
        const char* psProg;
        const char* fsProg;
    };
    const SpecDesc descs[4] = {
        {&m_pbrPomPipe, PBR_DIR_POM_GX2_GSH_DATA, static_cast<uint32_t>(PBR_DIR_POM_GX2_GSH_SIZE),
         "PBRPom_VS_Hdr", "PBRPom_VS_Prog", "PBRPom_PS_Hdr", "PBRPom_PS_Prog", "PBRPom_FS_Prog"},
        {&m_pbrClearcoatPipe, PBR_CLEARCOAT_GX2_GSH_DATA, static_cast<uint32_t>(PBR_CLEARCOAT_GX2_GSH_SIZE),
         "PBRCC_VS_Hdr", "PBRCC_VS_Prog", "PBRCC_PS_Hdr", "PBRCC_PS_Prog", "PBRCC_FS_Prog"},
        {&m_pbrClothSssPipe, PBR_CLOTH_SSS_GX2_GSH_DATA, static_cast<uint32_t>(PBR_CLOTH_SSS_GX2_GSH_SIZE),
         "PBRClS_VS_Hdr", "PBRClS_VS_Prog", "PBRClS_PS_Hdr", "PBRClS_PS_Prog", "PBRClS_FS_Prog"},
        {&m_pbrLightmapPipe, PBR_LIGHTMAP_GX2_GSH_DATA, static_cast<uint32_t>(PBR_LIGHTMAP_GX2_GSH_SIZE),
         "PBRLm_VS_Hdr", "PBRLm_VS_Prog", "PBRLm_PS_Hdr", "PBRLm_PS_Prog", "PBRLm_FS_Prog"}
    };
    bool allOk = true;
    for (const auto& d : descs) {
        if (d.pipe->loaded) continue;
        int32_t* shadowOut = (d.pipe == &m_pbrClearcoatPipe) ? &d.pipe->shadowSlot : nullptr;
        d.pipe->loaded = LoadPBRVariantFromGSH(
            d.data, d.size, d.vsHdr, d.vsProg, d.psHdr, d.psProg, d.fsProg,
            d.pipe->vs, d.pipe->vsProgram, d.pipe->ps, d.pipe->psProgram, d.pipe->fs, d.pipe->fsProgram,
            d.pipe->diffuseSlot, d.pipe->skyboxSlot, shadowOut, &d.pipe->brdfLutSlot, &d.pipe->lightmapSlot);
        if (!d.pipe->loaded) {
            allOk = false;
        }
    }
    return allOk;
#else
    return true;
#endif
}

bool ForwardRendererGX2::InitPBRInstancedShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_pbrInstShaderLoaded) return true;
    const uint8_t* raw = PBR_INST_DIR_GX2_GSH_DATA;
    const uint32_t rawSize = PBR_INST_DIR_GX2_GSH_SIZE;
    if (!raw || rawSize == 0u) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, raw);
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, raw);
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, raw);
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, raw);
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) return false;

    auto cleanupPartial = [this]() {
        if (m_pbrInstVs)        { void* p = m_pbrInstVs; MemoryManager::Instance().Free(p); m_pbrInstVs = nullptr; }
        if (m_pbrInstVsProgram) { MemoryManager::Instance().FreeAligned(m_pbrInstVsProgram); m_pbrInstVsProgram = nullptr; }
        if (m_pbrInstPs)        { void* p = m_pbrInstPs; MemoryManager::Instance().Free(p); m_pbrInstPs = nullptr; }
        if (m_pbrInstPsProgram) { MemoryManager::Instance().FreeAligned(m_pbrInstPsProgram); m_pbrInstPsProgram = nullptr; }
    };

    m_pbrInstVs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "PBRInst_VS_Hdr"));
    m_pbrInstVsProgram = MemoryManager::Instance().AllocAligned(256u, vsProgSize, MemoryTag::ShaderProgram, "PBRInst_VS_Prog");
    m_pbrInstPs        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "PBRInst_PS_Hdr"));
    m_pbrInstPsProgram = MemoryManager::Instance().AllocAligned(256u, psProgSize, MemoryTag::ShaderProgram, "PBRInst_PS_Prog");

    if (!m_pbrInstVs || !m_pbrInstVsProgram || !m_pbrInstPs || !m_pbrInstPsProgram ||
        !GFDGetVertexShader(m_pbrInstVs, m_pbrInstVsProgram, 0, raw) ||
        !GFDGetPixelShader(m_pbrInstPs, m_pbrInstPsProgram, 0, raw)) {
        cleanupPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_pbrInstVsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_pbrInstPsProgram, psProgSize);

    m_pbrInstDiffuseSlot = 0;
    m_pbrInstSkyboxSlot = -1;
    m_pbrInstBrdfLutSlot = -1;
    if (m_pbrInstPs->samplerVars) {
        for (uint32_t i = 0u; i < m_pbrInstPs->samplerVarCount; ++i) {
            const char* sname = m_pbrInstPs->samplerVars[i].name;
            if (!sname) continue;
            if (std::strcmp(sname, "uTexture") == 0) m_pbrInstDiffuseSlot = static_cast<int32_t>(m_pbrInstPs->samplerVars[i].location);
            else if (std::strcmp(sname, "uSkybox") == 0) m_pbrInstSkyboxSlot = static_cast<int32_t>(m_pbrInstPs->samplerVars[i].location);
            else if (std::strcmp(sname, "uBrdfLUT") == 0) m_pbrInstBrdfLutSlot = static_cast<int32_t>(m_pbrInstPs->samplerVars[i].location);
        }
    }

    m_pbrInstShaderLoaded = true;
    if (!m_pbrInstShadowLoaded && PBR_INST_SHADOW_DIR_GX2_GSH_DATA && PBR_INST_SHADOW_DIR_GX2_GSH_SIZE > 0u) {
        const uint8_t* sRaw = PBR_INST_SHADOW_DIR_GX2_GSH_DATA;
        const uint32_t sRawSize = PBR_INST_SHADOW_DIR_GX2_GSH_SIZE;
        const uint32_t sVsHdr = GFDGetVertexShaderHeaderSize(0, sRaw);
        const uint32_t sVsProg = GFDGetVertexShaderProgramSize(0, sRaw);
        const uint32_t sPsHdr = GFDGetPixelShaderHeaderSize(0, sRaw);
        const uint32_t sPsProg = GFDGetPixelShaderProgramSize(0, sRaw);
        if (sVsHdr > 0u && sVsProg > 0u && sPsHdr > 0u && sPsProg > 0u) {
            m_pbrInstShadowVs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(sVsHdr, MemoryTag::ShaderProgram, "PBRInstS_VS_Hdr"));
            m_pbrInstShadowVsProgram = MemoryManager::Instance().AllocAligned(256u, sVsProg, MemoryTag::ShaderProgram, "PBRInstS_VS_Prog");
            m_pbrInstShadowPs = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(sPsHdr, MemoryTag::ShaderProgram, "PBRInstS_PS_Hdr"));
            m_pbrInstShadowPsProgram = MemoryManager::Instance().AllocAligned(256u, sPsProg, MemoryTag::ShaderProgram, "PBRInstS_PS_Prog");
            if (m_pbrInstShadowVs && m_pbrInstShadowVsProgram && m_pbrInstShadowPs && m_pbrInstShadowPsProgram &&
                GFDGetVertexShader(m_pbrInstShadowVs, m_pbrInstShadowVsProgram, 0, sRaw) &&
                GFDGetPixelShader(m_pbrInstShadowPs, m_pbrInstShadowPsProgram, 0, sRaw)) {
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_pbrInstShadowVsProgram, sVsProg);
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_pbrInstShadowPsProgram, sPsProg);
                m_pbrInstShadowDiffuseSlot = 0;
                m_pbrInstShadowSkyboxSlot = -1;
                m_pbrInstShadowBrdfLutSlot = -1;
                m_pbrInstShadowMapSlot = -1;
                if (m_pbrInstShadowPs->samplerVars) {
                    for (uint32_t i = 0u; i < m_pbrInstShadowPs->samplerVarCount; ++i) {
                        const char* sname = m_pbrInstShadowPs->samplerVars[i].name;
                        if (!sname) continue;
                        if (std::strcmp(sname, "uTexture") == 0) m_pbrInstShadowDiffuseSlot = static_cast<int32_t>(m_pbrInstShadowPs->samplerVars[i].location);
                        else if (std::strcmp(sname, "uSkybox") == 0) m_pbrInstShadowSkyboxSlot = static_cast<int32_t>(m_pbrInstShadowPs->samplerVars[i].location);
                        else if (std::strcmp(sname, "uBrdfLUT") == 0) m_pbrInstShadowBrdfLutSlot = static_cast<int32_t>(m_pbrInstShadowPs->samplerVars[i].location);
                        else if (std::strcmp(sname, "uShadowMap") == 0) m_pbrInstShadowMapSlot = static_cast<int32_t>(m_pbrInstShadowPs->samplerVars[i].location);
                    }
                }
                m_pbrInstShadowLoaded = true;
            } else {
                if (m_pbrInstShadowVs) { void* p = m_pbrInstShadowVs; MemoryManager::Instance().Free(p); m_pbrInstShadowVs = nullptr; }
                if (m_pbrInstShadowVsProgram) { MemoryManager::Instance().FreeAligned(m_pbrInstShadowVsProgram); m_pbrInstShadowVsProgram = nullptr; }
                if (m_pbrInstShadowPs) { void* p = m_pbrInstShadowPs; MemoryManager::Instance().Free(p); m_pbrInstShadowPs = nullptr; }
                if (m_pbrInstShadowPsProgram) { MemoryManager::Instance().FreeAligned(m_pbrInstShadowPsProgram); m_pbrInstShadowPsProgram = nullptr; }
            }
        }
    }
    return true;
#else
    return true;
#endif
}

void ForwardRendererGX2::SetDirectionalShadowState(const Matrix4x4& lightVP,
                                                   uint32_t shadowMode,
                                                   float depthBias,
                                                   float texelSize,
                                                   float minLitFactor) noexcept {
    m_shadowLightVP = lightVP;
    m_shadowLightVP1 = lightVP;
    m_shadowMode = shadowMode;
    m_csmEnabled = false;
    m_shadowDepthBias = depthBias;
    m_shadowTexelSize = (texelSize > 0.0f) ? texelSize : (1.0f / 1024.0f);
    m_csmTexelSizeX = m_shadowTexelSize;
    m_csmTexelSizeY = m_shadowTexelSize;
    m_shadowMinLit = minLitFactor;
}

void ForwardRendererGX2::SetDirectionalCSMState(const Matrix4x4& lightVP0,
                                                const Matrix4x4& lightVP1,
                                                float splitDist,
                                                uint32_t shadowMode,
                                                float depthBias,
                                                float texelSizeX,
                                                float texelSizeY,
                                                float minLitFactor) noexcept {
    m_shadowLightVP = lightVP0;
    m_shadowLightVP1 = lightVP1;
    m_csmSplitDist = (splitDist > 0.1f) ? splitDist : 25.0f;
    m_shadowMode = shadowMode;
    m_csmEnabled = true;
    m_shadowDepthBias = depthBias;
    m_csmTexelSizeX = (texelSizeX > 0.0f) ? texelSizeX : (1.0f / 1024.0f);
    m_csmTexelSizeY = (texelSizeY > 0.0f) ? texelSizeY : (1.0f / 512.0f);
    m_shadowTexelSize = m_csmTexelSizeY;
    m_shadowMinLit = minLitFactor;
}

void ForwardRendererGX2::RenderStaticMeshPBR(const StaticMesh& mesh,
                                             const Matrix4x4& modelMatrix,
                                             const MaterialPropertyBlock& material,
                                             uint32_t shadingMode) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;
    if (!m_pbrShaderLoaded) {
        RenderStaticMeshWithMaterial(mesh, modelMatrix, material);
        return;
    }

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const bool shadowActive = (m_shadowMode > 0u) && ShadowMapRendererGX2::Instance().IsReady();
    const bool useWaterGlass = (shadingMode >= 4u && shadingMode <= 6u) && m_waterGlassShaderLoaded;
    const bool useHdrFog = (shadingMode == 7u) && m_hdrFogPipe.loaded;
    const bool useNprProc = (shadingMode == 8u) && m_nprProcPipe.loaded;

    const MaterialDomain specDomain = SelectSpecializedPBRDomain(material.domain, shadingMode);
    PBRShaderPipeline* activeSpecPipe = nullptr;
    BoundShaderKind specKind = BoundShaderKind::None;
    if (!useWaterGlass && !useHdrFog && !useNprProc) {
        if (specDomain == MaterialDomain::ParallaxPOM && m_pbrPomPipe.loaded) {
            activeSpecPipe = &m_pbrPomPipe;
            specKind = BoundShaderKind::PBRPom;
        } else if (specDomain == MaterialDomain::Clearcoat && m_pbrClearcoatPipe.loaded) {
            activeSpecPipe = &m_pbrClearcoatPipe;
            specKind = BoundShaderKind::PBRClearcoat;
        } else if (specDomain == MaterialDomain::ClothSSS && m_pbrClothSssPipe.loaded) {
            activeSpecPipe = &m_pbrClothSssPipe;
            specKind = BoundShaderKind::PBRClothSSS;
        } else if (specDomain == MaterialDomain::BakedLightmap && m_pbrLightmapPipe.loaded) {
            activeSpecPipe = &m_pbrLightmapPipe;
            specKind = BoundShaderKind::PBRLightmap;
        }
    }

    // [OPT-457 / Fase 6] Light-Culling por Bounding Sphere en CPU (Zero-Alloc) acotado por Tier activo
    uint32_t culledIdx[4]{};
    const uint32_t maxPts = std::min<uint32_t>(4u, m_tierMaxPointLights);
    const uint32_t numPoints = (useWaterGlass || activeSpecPipe != nullptr)
        ? 0u
        : CullPointLightsForMesh(mesh, modelMatrix, lights, culledIdx, maxPts);
    const bool anySpot = (lights.spotLightIntensity > 0.01f) ||
                         (lights.extraSpotIntensity[0] > 0.01f) ||
                         (lights.extraSpotIntensity[1] > 0.01f);
    const bool hasExtraLights = (numPoints > 0u) || anySpot;
    const bool hasNormalMap = (material.diffuseTexture != nullptr) &&
                              (material.ubo.materialParams[1] > 0.5f) &&
                              (material.ubo.materialParams[2] > 0.01f);

    PBRVariantIndex chosenVariant = SelectPBRVariant(
        MakeShaderVariantKey(hasExtraLights, hasNormalMap, shadowActive));
    if (chosenVariant == PBRVariantIndex::DirBump &&
        m_pbrVariants[static_cast<size_t>(PBRVariantIndex::MultiBump)].loaded) {
        chosenVariant = PBRVariantIndex::MultiBump;
    }
    const uint8_t variantIdxU8 = static_cast<uint8_t>(chosenVariant);
    const PBRShaderPipeline& variantPipe = m_pbrVariants[variantIdxU8];
    const bool useVariant = !useWaterGlass && !useHdrFog && !useNprProc && (activeSpecPipe == nullptr) &&
                            (shadingMode <= 1u) && variantPipe.loaded;

    if (useWaterGlass) {
        if (m_boundShaderKind != BoundShaderKind::WaterGlass) {
            GX2SetFetchShader(&m_waterGlassFs);
            GX2SetVertexShader(m_waterGlassVs);
            GX2SetPixelShader(m_waterGlassPs);
            m_boundShaderKind = BoundShaderKind::WaterGlass;
            m_boundPbrVariantIndex = 0xFFu;
        }
    } else if (useHdrFog) {
        if (m_boundShaderKind != BoundShaderKind::HDRFog) {
            GX2SetFetchShader(&m_hdrFogPipe.fs);
            GX2SetVertexShader(m_hdrFogPipe.vs);
            GX2SetPixelShader(m_hdrFogPipe.ps);
            m_boundShaderKind = BoundShaderKind::HDRFog;
            m_boundPbrVariantIndex = 0xFFu;
        }
    } else if (useNprProc) {
        if (m_boundShaderKind != BoundShaderKind::NPRProc) {
            GX2SetFetchShader(&m_nprProcPipe.fs);
            GX2SetVertexShader(m_nprProcPipe.vs);
            GX2SetPixelShader(m_nprProcPipe.ps);
            m_boundShaderKind = BoundShaderKind::NPRProc;
            m_boundPbrVariantIndex = 0xFFu;
        }
    } else if (activeSpecPipe != nullptr) {
        if (m_boundShaderKind != specKind) {
            GX2SetFetchShader(&activeSpecPipe->fs);
            GX2SetVertexShader(activeSpecPipe->vs);
            GX2SetPixelShader(activeSpecPipe->ps);
            m_boundShaderKind = specKind;
            m_boundPbrVariantIndex = 0xFFu;
        }
    } else if (useVariant) {
        if (m_boundShaderKind != BoundShaderKind::PBRVariant || m_boundPbrVariantIndex != variantIdxU8) {
            GX2SetFetchShader(const_cast<GX2FetchShader*>(&variantPipe.fs));
            GX2SetVertexShader(variantPipe.vs);
            GX2SetPixelShader(variantPipe.ps);
            m_boundShaderKind = BoundShaderKind::PBRVariant;
            m_boundPbrVariantIndex = variantIdxU8;
        }
    } else {
        if (m_boundShaderKind != BoundShaderKind::PBRUber) {
            GX2SetFetchShader(&m_pbrFs);
            GX2SetVertexShader(m_pbrVs);
            GX2SetPixelShader(m_pbrPs);
            m_boundShaderKind = BoundShaderKind::PBRUber;
            m_boundPbrVariantIndex = 0xFFu;
        }
    }

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    const bool isShadowVariant = useVariant &&
        (chosenVariant == PBRVariantIndex::ShadowDir || chosenVariant == PBRVariantIndex::Shadow);
    const bool needsShadowMats = isShadowVariant || (activeSpecPipe == &m_pbrClearcoatPipe);
    alignas(256) float vsUniforms[64];
    std::memcpy(&vsUniforms[0], mvp.m, 16 * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16 * sizeof(float));
    std::memcpy(&vsUniforms[32], m_shadowLightVP.m, 16 * sizeof(float));
    if (needsShadowMats) {
        std::memcpy(&vsUniforms[48], m_shadowLightVP1.m, 16 * sizeof(float));
        GX2SetVertexUniformReg(0, 64, vsUniforms);
    } else {
        GX2SetVertexUniformReg(0, 48, vsUniforms);
    }

    if (activeSpecPipe != nullptr) {
        alignas(256) float specPsData[48]{};
        specPsData[0] = m_camPos.x; specPsData[1] = m_camPos.y; specPsData[2] = m_camPos.z;
        specPsData[3] = (material.blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f;
        specPsData[4] = lights.dirLightDir[0]; specPsData[5] = lights.dirLightDir[1];
        specPsData[6] = lights.dirLightDir[2]; specPsData[7] = m_shaderTime;
        specPsData[8] = lights.dirLightColor[0]; specPsData[9] = lights.dirLightColor[1];
        specPsData[10] = lights.dirLightColor[2]; specPsData[11] = material.ubo.materialParams[3];
        specPsData[12] = material.ubo.albedoTint[0]; specPsData[13] = material.ubo.albedoTint[1];
        specPsData[14] = material.ubo.albedoTint[2];
        specPsData[15] = (material.envCubeMap != nullptr) ? material.ubo.materialParams[0] : 0.0f;
        specPsData[16] = material.ubo.pbrParams[0];
        specPsData[17] = material.ubo.pbrParams[1];
        specPsData[18] = (material.diffuseTexture != nullptr && material.ubo.materialParams[1] > 0.5f)
            ? material.ubo.materialParams[2] : 0.0f;
        specPsData[19] = (material.ubo.pbrParams[2] > 0.001f) ? material.ubo.pbrParams[2] : 1.0f;
        std::memcpy(&specPsData[20], material.ubo.advancedPbrParams, 4u * sizeof(float));
        std::memcpy(&specPsData[24], material.ubo.pomSssParams, 4u * sizeof(float));
        if (material.diffuseTexture == nullptr) {
            specPsData[24] = 0.0f;
        }
        std::memcpy(&specPsData[28], lights.areaLightPosRadius, 4u * sizeof(float));
        std::memcpy(&specPsData[32], lights.areaLightColorIntensity, 4u * sizeof(float));
        std::memcpy(&specPsData[36], material.ubo.emissive, 4u * sizeof(float));
        if (activeSpecPipe == &m_pbrClearcoatPipe) {
            specPsData[39] = m_linearHdrOutput ? 1.0f : 0.0f;
            specPsData[40] = shadowActive ? static_cast<float>(m_shadowMode) : 0.0f;
            specPsData[41] = m_shadowDepthBias;
            specPsData[42] = m_shadowTexelSize;
            specPsData[43] = m_shadowMinLit;
            specPsData[44] = (shadowActive && m_csmEnabled) ? 1.0f : 0.0f;
            specPsData[45] = m_csmSplitDist * m_csmSplitDist;
            specPsData[46] = m_csmTexelSizeX;
            specPsData[47] = m_csmTexelSizeY;
            GX2SetPixelUniformReg(0, 48, specPsData);
        } else {
            GX2SetPixelUniformReg(0, 40, specPsData);
        }
    } else {
        alignas(256) float psData[136]{};
        // [0] camPos + shadingMode
        psData[0] = m_camPos.x; psData[1] = m_camPos.y; psData[2] = m_camPos.z; psData[3] = static_cast<float>(shadingMode);
        // [1] dirLightDir + (elapsedTime en WaterGlass/HDRFog/NPRProc | globalWetness en PBR template)
        psData[4] = lights.dirLightDir[0]; psData[5] = lights.dirLightDir[1]; psData[6] = lights.dirLightDir[2];
        psData[7] = (useWaterGlass || useHdrFog || useNprProc) ? m_shaderTime : m_globalWetness;
        // [2] dirLightColor
        psData[8] = lights.dirLightColor[0]; psData[9] = lights.dirLightColor[1]; psData[10] = lights.dirLightColor[2]; psData[11] = lights.dirLightColor[3];
        // [3] albedoTint + customParam (alphaCutout flag en modos 0..1 / ior en vidrio / waveAmp en agua)
        psData[12] = material.ubo.albedoTint[0];
        psData[13] = material.ubo.albedoTint[1];
        psData[14] = material.ubo.albedoTint[2];
        psData[15] = (shadingMode <= 1u)
            ? ((material.blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f)
            : material.ubo.pbrParams[3];
        // [4] materialParams (refl, normalMapEnabled, bumpScale, ambient)
        psData[16] = material.ubo.materialParams[0];
        psData[17] = material.ubo.materialParams[1];
        psData[18] = material.ubo.materialParams[2];
        psData[19] = material.ubo.materialParams[3];
        // [5] pbrParams (roughness, metallic, numPoints, spotFlag/linearHdr)
        psData[20] = material.ubo.pbrParams[0];
        psData[21] = material.ubo.pbrParams[1];
        psData[22] = static_cast<float>(numPoints);
        psData[23] = useWaterGlass ? (m_linearHdrOutput ? 1.0f : 0.0f)
                   : (useVariant ? (anySpot ? 1.0f : 0.0f) : lights.spotLightIntensity);

        auto copySHProbe = [&](uint32_t dstFloatOffset) noexcept {
            std::memcpy(&psData[dstFloatOffset], &m_activeShProbe, 28u * sizeof(float));
        };
        auto copyEmissiveHdr = [&](uint32_t dstFloatOffset) noexcept {
            psData[dstFloatOffset + 0u] = material.ubo.emissive[0];
            psData[dstFloatOffset + 1u] = material.ubo.emissive[1];
            psData[dstFloatOffset + 2u] = material.ubo.emissive[2];
            psData[dstFloatOffset + 3u] = m_linearHdrOutput ? 1.0f : 0.0f;
        };

        const bool isDirOnlyVariant = useVariant &&
            (chosenVariant == PBRVariantIndex::DirOnly || chosenVariant == PBRVariantIndex::DirBump);
        const bool isShadowDirVariant = useVariant && (chosenVariant == PBRVariantIndex::ShadowDir);
        if (useWaterGlass) {
            // Ruta rapida 24 floats: water_glass_gx2 (uPsData[5].w = linearHdr)
            GX2SetPixelUniformReg(0, 24, psData);
        } else if (isDirOnlyVariant) {
            // Ruta rapida 56 floats: variantes direccionales + SH L2 [6..12] + emissive/linearHdr [13]
            copySHProbe(24u);
            copyEmissiveHdr(52u);
            GX2SetPixelUniformReg(0, 56, psData);
        } else if (isShadowDirVariant) {
            // Ruta rapida 64 floats: pbr_shadow_dir_gx2 (shadow + CSM + SH L2 [8..14] + emissive/linearHdr [15])
            psData[24] = shadowActive ? static_cast<float>(m_shadowMode) : 0.0f;
            psData[25] = m_shadowDepthBias;
            psData[26] = m_shadowTexelSize;
            psData[27] = m_shadowMinLit;
            psData[28] = (shadowActive && m_csmEnabled) ? 1.0f : 0.0f;
            psData[29] = m_csmSplitDist * m_csmSplitDist;
            psData[30] = m_csmTexelSizeX;
            psData[31] = m_csmTexelSizeY;
            copySHProbe(32u);
            copyEmissiveHdr(60u);
            GX2SetPixelUniformReg(0, 64, psData);
        } else {
            // [6..13] pointLights compactadas tras Light-Culling por Bounding Sphere
            for (uint32_t i = 0u; i < numPoints; ++i) {
                const uint32_t srcIdx = culledIdx[i];
                std::memcpy(&psData[24u + i * 4u], lights.pointLightPosRadius[srcIdx], 4u * sizeof(float));
                std::memcpy(&psData[40u + i * 4u], lights.pointLightColorIntensity[srcIdx], 4u * sizeof(float));
            }
            if (useNprProc) {
                // [OPT-467] Ruta rapida 44 floats: npr_proc_gx2 (uPsData[11], sin Spot ni Shadow)
                GX2SetPixelUniformReg(0, 44, psData);
            } else if (useHdrFog) {
                // Ruta rapida 56 floats: hdr_fog_gx2 (uPsData[14], sin Spot ni Shadow)
                GX2SetPixelUniformReg(0, 56, psData);
            } else if (useVariant) {
                // [14..16] Spot 0, [17..19] Spot 1, [20..22] Spot 2, [23] intensidades
                if (lights.spotLightIntensity > 0.01f) {
                    std::memcpy(&psData[56], lights.spotLightPosRange, 4u * sizeof(float));
                    std::memcpy(&psData[60], lights.spotLightDirInner, 4u * sizeof(float));
                    std::memcpy(&psData[64], lights.spotLightColorOuter, 4u * sizeof(float));
                }
                for (uint32_t e = 0u; e < 2u; ++e) {
                    if (lights.extraSpotIntensity[e] > 0.01f) {
                        const uint32_t base = 68u + e * 12u;
                        std::memcpy(&psData[base + 0u], lights.extraSpotPosRange[e], 4u * sizeof(float));
                        std::memcpy(&psData[base + 4u], lights.extraSpotDirInner[e], 4u * sizeof(float));
                        std::memcpy(&psData[base + 8u], lights.extraSpotColorOuter[e], 4u * sizeof(float));
                    }
                }
                psData[92] = lights.spotLightIntensity;
                psData[93] = lights.extraSpotIntensity[0];
                psData[94] = lights.extraSpotIntensity[1];
                psData[95] = 0.0f;

                if (chosenVariant != PBRVariantIndex::Shadow) {
                    copySHProbe(96u);
                    copyEmissiveHdr(124u);
                    GX2SetPixelUniformReg(0, 128, psData);
                } else {
                    // [24] shadowParams, [25] csmParams, [26..32] SH L2, [33] emissive/linearHdr
                    psData[96] = shadowActive ? static_cast<float>(m_shadowMode) : 0.0f;
                    psData[97] = m_shadowDepthBias;
                    psData[98] = m_shadowTexelSize;
                    psData[99] = m_shadowMinLit;
                    psData[100] = (shadowActive && m_csmEnabled) ? 1.0f : 0.0f;
                    psData[101] = m_csmSplitDist * m_csmSplitDist;
                    psData[102] = m_csmTexelSizeX;
                    psData[103] = m_csmTexelSizeY;
                    copySHProbe(104u);
                    copyEmissiveHdr(132u);
                    GX2SetPixelUniformReg(0, 136, psData);
                }
            } else {
                // Legacy Uber fallback: Spot 0 en [14..16], shadowParams en [17]
                if (lights.spotLightIntensity > 0.01f) {
                    std::memcpy(&psData[56], lights.spotLightPosRange, 4u * sizeof(float));
                    std::memcpy(&psData[60], lights.spotLightDirInner, 4u * sizeof(float));
                    std::memcpy(&psData[64], lights.spotLightColorOuter, 4u * sizeof(float));
                }
                psData[68] = shadowActive ? static_cast<float>(m_shadowMode) : 0.0f;
                psData[69] = m_shadowDepthBias;
                psData[70] = m_shadowTexelSize;
                psData[71] = m_shadowMinLit;
                GX2SetPixelUniformReg(0, 72, psData);
            }
        }
    }

    GX2Texture* diffuseTex = static_cast<GX2Texture*>(material.diffuseTexture);
    GX2Texture* envCube = static_cast<GX2Texture*>(material.envCubeMap);
    const GX2Texture* activeDiffuse = diffuseTex ? diffuseTex : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
    const int32_t diffSlot = (activeSpecPipe != nullptr) ? activeSpecPipe->diffuseSlot
                           : (useWaterGlass ? m_waterGlassDiffuseSlot
                           : (useHdrFog ? m_hdrFogPipe.diffuseSlot
                           : (useNprProc ? -1
                           : (useVariant ? variantPipe.diffuseSlot : m_pbrDiffuseSlot))));
    const int32_t skySlot  = (activeSpecPipe != nullptr) ? activeSpecPipe->skyboxSlot
                           : (useWaterGlass ? m_waterGlassSkyboxSlot
                           : ((useHdrFog || useNprProc) ? -1
                           : (useVariant ? variantPipe.skyboxSlot : m_pbrSkyboxSlot)));
    const int32_t shdSlot  = useVariant ? variantPipe.shadowSlot
                           : ((activeSpecPipe == &m_pbrClearcoatPipe) ? activeSpecPipe->shadowSlot
                           : ((activeSpecPipe != nullptr || useWaterGlass || useHdrFog || useNprProc) ? -1 : m_pbrShadowSlot));
    const int32_t brdfSlot = (activeSpecPipe != nullptr) ? activeSpecPipe->brdfLutSlot
                           : (useVariant ? variantPipe.brdfLutSlot : -1);
    if (diffSlot >= 0 && activeDiffuse) {
        BindMeshTextureAndSampler(activeDiffuse, static_cast<uint32_t>(diffSlot));
    }
    if (skySlot >= 0 && m_cubeSamplerCreated) {
        // uSkybox es sampler2D (Atlas 3x2 de 6 caras); guarda defensiva TEXTURE_2D
        const bool validAtlas2D = (envCube != nullptr) && (envCube->surface.dim == GX2_SURFACE_DIM_TEXTURE_2D);
        GX2Texture* activeCube = validAtlas2D ? envCube : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
        if (activeCube) {
            const uint32_t slot = static_cast<uint32_t>(skySlot);
            GX2SetPixelTexture(activeCube, slot);
            GX2SetPixelSampler(&m_cubeSampler, slot);
        }
    }
    if (shdSlot >= 0) {
        const uint32_t slot = static_cast<uint32_t>(shdSlot);
        if (shadowActive) {
            ShadowMapRendererGX2::Instance().BindShadowMapRaw(slot, slot);
        } else if (m_defaultTexCreated) {
            BindMeshTextureAndSampler(&m_defaultNeutralTex, slot);
        }
    }
    if (brdfSlot >= 0 && m_cubeSamplerCreated) {
        GX2Texture* activeBrdf = m_brdfLutCreated ? &m_brdfLutTex : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
        if (activeBrdf) {
            const uint32_t slot = static_cast<uint32_t>(brdfSlot);
            GX2SetPixelTexture(activeBrdf, slot);
            GX2SetPixelSampler(&m_cubeSampler, slot);
        }
    }
    if (activeSpecPipe == &m_pbrLightmapPipe && m_pbrLightmapPipe.lightmapSlot >= 0) {
        GX2Texture* lmTex = static_cast<GX2Texture*>(material.lightmapTexture);
        GX2Texture* activeLm = lmTex ? lmTex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
        if (activeLm) {
            BindMeshTextureAndSampler(activeLm, static_cast<uint32_t>(m_pbrLightmapPipe.lightmapSlot));
        }
    }

    RHIPipelineCache::Instance().BindState(
        RHIPipelineState(material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL, material.blendMode, false));

    const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 0, mesh.GetHeader().vertexStride, 0);
    if (activeSpecPipe == &m_pbrLightmapPipe) {
        if (mesh.HasLightmapUV2() && mesh.GetUV2VBO() != nullptr) {
            GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetUV2VBO()), 1u, 2u * sizeof(float), 0u);
        } else {
            GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 1u, mesh.GetHeader().vertexStride,
                                   static_cast<uint32_t>(offsetof(MeshVertex, texCoord)));
        }
    }
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(mesh.GetIBO()),
                    idxType, mesh.GetIndexCount(), 0, 0, 1);
    m_drawCallsCount += 1u;
    m_trianglesCount += mesh.GetIndexCount() / 3u;
#else
    (void)mesh; (void)modelMatrix; (void)material; (void)shadingMode;
#endif
}

void ForwardRendererGX2::RenderStaticMeshInstanced(const StaticMesh& mesh,
                                                   const Matrix4x4* modelMatrices,
                                                   uint32_t instanceCount,
                                                   GX2Texture* diffuseTexture,
                                                   GX2Texture* envCubeMap,
                                                   const MaterialPropertyBlock* material,
                                                   bool usePbrShading) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!mesh.IsLoaded() || !modelMatrices || instanceCount == 0 || !mesh.GetVBO() || !mesh.GetIBO()) return;

    const bool pbrPath = usePbrShading && m_pbrInstShaderLoaded;
    if (!m_instShaderLoaded || !m_instanceBufferCreated || (usePbrShading && !m_pbrInstShaderLoaded)) {
        for (uint32_t i = 0; i < instanceCount; ++i) {
            if (material) {
                if (usePbrShading) {
                    RenderStaticMeshPBR(mesh, modelMatrices[i], *material, 0u);
                } else {
                    RenderStaticMeshWithMaterial(mesh, modelMatrices[i], *material);
                }
            } else {
                RenderStaticMesh(mesh, modelMatrices[i], diffuseTexture, envCubeMap);
            }
        }
        return;
    }

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const bool instShadowActive = pbrPath && (m_shadowMode > 0u) && ShadowMapRendererGX2::Instance().IsReady() && m_pbrInstShadowLoaded;

    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    m_boundShaderKind = BoundShaderKind::None;
    m_boundPbrVariantIndex = 0xFFu;
    GX2SetFetchShader(&m_instFs);
    if (instShadowActive) {
        GX2SetVertexShader(m_pbrInstShadowVs);
        GX2SetPixelShader(m_pbrInstShadowPs);
        alignas(256) float vsMats[48];
        std::memcpy(&vsMats[0], m_vpMatrix.m, 16u * sizeof(float));
        std::memcpy(&vsMats[16], m_shadowLightVP.m, 16u * sizeof(float));
        std::memcpy(&vsMats[32], m_shadowLightVP1.m, 16u * sizeof(float));
        GX2SetVertexUniformReg(0, 48, vsMats);
    } else {
        GX2SetVertexShader(pbrPath ? m_pbrInstVs : m_instVs);
        GX2SetPixelShader(pbrPath ? m_pbrInstPs : m_instPs);
        alignas(256) float vpUniform[16];
        std::memcpy(vpUniform, m_vpMatrix.m, sizeof(vpUniform));
        GX2SetVertexUniformReg(0, 16, vpUniform);
    }

    const GX2Texture* activeDiffuseTex = diffuseTexture ? diffuseTexture : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
    if (pbrPath) {
        alignas(256) float psData[64]{};
        psData[0] = m_camPos.x; psData[1] = m_camPos.y; psData[2] = m_camPos.z; psData[3] = 0.0f;
        psData[4] = lights.dirLightDir[0]; psData[5] = lights.dirLightDir[1]; psData[6] = lights.dirLightDir[2]; psData[7] = m_globalWetness;
        psData[8] = lights.dirLightColor[0]; psData[9] = lights.dirLightColor[1]; psData[10] = lights.dirLightColor[2]; psData[11] = lights.dirLightColor[3];
        psData[12] = material ? material->ubo.albedoTint[0] : 1.0f;
        psData[13] = material ? material->ubo.albedoTint[1] : 1.0f;
        psData[14] = material ? material->ubo.albedoTint[2] : 1.0f;
        psData[15] = (material && material->blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f;
        psData[16] = material ? material->ubo.materialParams[0] : 0.0f;
        psData[17] = 0.0f; // normalMap OFF en pbr_inst_*
        psData[18] = material ? material->ubo.materialParams[2] : 2.0f;
        psData[19] = material ? material->ubo.materialParams[3] : 0.38f;
        psData[20] = material ? material->ubo.pbrParams[0] : 0.5f;
        psData[21] = material ? material->ubo.pbrParams[1] : 0.0f;
        psData[22] = 0.0f;
        psData[23] = 0.0f;

        if (instShadowActive) {
            psData[24] = static_cast<float>(m_shadowMode);
            psData[25] = m_shadowDepthBias;
            psData[26] = m_shadowTexelSize;
            psData[27] = m_shadowMinLit;
            psData[28] = m_csmEnabled ? 1.0f : 0.0f;
            psData[29] = m_csmSplitDist * m_csmSplitDist;
            psData[30] = m_csmTexelSizeX;
            psData[31] = m_csmTexelSizeY;
            std::memcpy(&psData[32], &m_activeShProbe, 28u * sizeof(float));
            psData[60] = material ? material->ubo.emissive[0] : 0.0f;
            psData[61] = material ? material->ubo.emissive[1] : 0.0f;
            psData[62] = material ? material->ubo.emissive[2] : 0.0f;
            psData[63] = m_linearHdrOutput ? 1.0f : 0.0f;
            GX2SetPixelUniformReg(0, 64, psData);
        } else {
            std::memcpy(&psData[24], &m_activeShProbe, 28u * sizeof(float));
            psData[52] = material ? material->ubo.emissive[0] : 0.0f;
            psData[53] = material ? material->ubo.emissive[1] : 0.0f;
            psData[54] = material ? material->ubo.emissive[2] : 0.0f;
            psData[55] = m_linearHdrOutput ? 1.0f : 0.0f;
            GX2SetPixelUniformReg(0, 56, psData);
        }

        const int32_t dSlot = instShadowActive ? m_pbrInstShadowDiffuseSlot : m_pbrInstDiffuseSlot;
        const int32_t kSlot = instShadowActive ? m_pbrInstShadowSkyboxSlot : m_pbrInstSkyboxSlot;
        const int32_t bSlot = instShadowActive ? m_pbrInstShadowBrdfLutSlot : m_pbrInstBrdfLutSlot;
        if (dSlot >= 0 && activeDiffuseTex) {
            BindMeshTextureAndSampler(activeDiffuseTex, static_cast<uint32_t>(dSlot));
        }
        if (kSlot >= 0 && m_cubeSamplerCreated) {
            const bool validAtlas2D = (envCubeMap != nullptr) && (envCubeMap->surface.dim == GX2_SURFACE_DIM_TEXTURE_2D);
            GX2Texture* activeCube = validAtlas2D ? envCubeMap : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
            if (activeCube) {
                const uint32_t slot = static_cast<uint32_t>(kSlot);
                GX2SetPixelTexture(activeCube, slot);
                GX2SetPixelSampler(&m_cubeSampler, slot);
            }
        }
        if (bSlot >= 0 && m_cubeSamplerCreated) {
            GX2Texture* activeBrdf = m_brdfLutCreated ? &m_brdfLutTex : (m_defaultTexCreated ? &m_defaultNeutralTex : nullptr);
            if (activeBrdf) {
                const uint32_t slot = static_cast<uint32_t>(bSlot);
                GX2SetPixelTexture(activeBrdf, slot);
                GX2SetPixelSampler(&m_cubeSampler, slot);
            }
        }
        if (instShadowActive && m_pbrInstShadowMapSlot >= 0) {
            const uint32_t slot = static_cast<uint32_t>(m_pbrInstShadowMapSlot);
            ShadowMapRendererGX2::Instance().BindShadowMapRaw(slot, slot);
        }
    } else {
        alignas(256) float psParams[16];
        psParams[0] = m_camPos.x; psParams[1] = m_camPos.y; psParams[2] = m_camPos.z; psParams[3] = 0.0f;
        psParams[4] = lights.dirLightDir[0]; psParams[5] = lights.dirLightDir[1]; psParams[6] = lights.dirLightDir[2]; psParams[7] = lights.dirLightDir[3];
        psParams[8] = lights.dirLightColor[0]; psParams[9] = lights.dirLightColor[1]; psParams[10] = lights.dirLightColor[2]; psParams[11] = lights.dirLightColor[3];
        psParams[12] = (envCubeMap && m_cubeSamplerCreated) ? (material ? material->ubo.materialParams[0] : 0.0f) : 0.0f;
        psParams[13] = material ? material->ubo.materialParams[1] : 1.0f;
        psParams[14] = material ? material->ubo.materialParams[2] : 2.0f;
        psParams[15] = material ? material->ubo.materialParams[3] : 0.38f;
        GX2SetPixelUniformReg(0, 16, psParams);
        BindMeshTextureAndSampler(activeDiffuseTex, 0u);
    }

    RHIPipelineCache::Instance().BindState(RHIPipelineState(
        material ? material->depthTest : true,
        material ? material->depthWrite : true,
        RHI_COMPARE_LEQUAL,
        material ? material->blendMode : BlendMode::Opaque,
        material ? material->backfaceCull : false));

    const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 0, mesh.GetHeader().vertexStride, 0);

    // Multi-Frame Ring Buffer lock-free: 1 memcpy + GX2Invalidate por llamada (0 stalls GX2R por bucket LOD)
    const uint32_t sliceBase = m_instanceFrameSlice * MAX_INSTANCES_PER_FRAME;
    const uint32_t availInSlice = (m_instanceWriteCursor < MAX_INSTANCES_PER_FRAME)
        ? (MAX_INSTANCES_PER_FRAME - m_instanceWriteCursor)
        : 0u;
    const uint32_t hwCount = std::min(instanceCount, availInSlice);
    uint32_t hwRendered = 0u;

    if (hwCount > 0u) {
        const uint32_t startSlot = sliceBase + m_instanceWriteCursor;
        const uint32_t totalByteOffset = startSlot * static_cast<uint32_t>(sizeof(Matrix4x4));
        const uint32_t totalByteSize = hwCount * static_cast<uint32_t>(sizeof(Matrix4x4));
        const uint32_t ringTotalBytes = INSTANCE_RING_CAPACITY * static_cast<uint32_t>(sizeof(Matrix4x4));

        // Escritura directa lock-free sobre el Ring Buffer de 3 frames (rangos disjuntos por frame y por bucket LOD):
        // Evita el deadlock de Cafe OS GX2RLockBufferEx cuando múltiples buckets LOD comparten m_instanceMatrixBuffer
        // dentro del mismo frame antes de GX2Flush().
        uint8_t* basePtr = static_cast<uint8_t*>(m_instanceMatrixBuffer.buffer);
        if (basePtr) {
            std::memcpy(basePtr + totalByteOffset, modelMatrices, totalByteSize);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, basePtr + totalByteOffset, totalByteSize);

            uint32_t offset = 0u;
            while (offset < hwCount) {
                const uint32_t batchCount = std::min(hwCount - offset, MAX_INSTANCES_PER_DRAW);
                const uint32_t batchByteOffset = (startSlot + offset) * static_cast<uint32_t>(sizeof(Matrix4x4));
                GX2SetAttribBuffer(1, ringTotalBytes - batchByteOffset, sizeof(Matrix4x4), basePtr + batchByteOffset);
                GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES,
                                const_cast<GX2RBuffer*>(mesh.GetIBO()),
                                idxType, mesh.GetIndexCount(), 0, 0, batchCount);
                m_drawCallsCount += 1u;
                m_instancedDrawCalls += 1u;
                m_instancedCount += batchCount;
                m_trianglesCount += (mesh.GetIndexCount() / 3u) * batchCount;
                offset += batchCount;
            }
            m_instanceWriteCursor += hwCount;
            hwRendered = hwCount;
        }
    }

    // Si el slice del frame se llena (o basePtr es nulo), delegar el excedente al draw estándar seguro
    for (uint32_t rem = hwRendered; rem < instanceCount; ++rem) {
        if (material) {
            if (usePbrShading) {
                RenderStaticMeshPBR(mesh, modelMatrices[rem], *material, 0u);
            } else {
                RenderStaticMeshWithMaterial(mesh, modelMatrices[rem], *material);
            }
        } else {
            RenderStaticMesh(mesh, modelMatrices[rem], diffuseTexture, envCubeMap);
        }
    }
#else
    (void)mesh; (void)modelMatrices; (void)instanceCount;
    (void)diffuseTexture; (void)envCubeMap; (void)material;
#endif
}

void ForwardRendererGX2::RenderSkinnedMeshInstanced(const StaticMesh& skinnedMesh,
                                                    const Matrix4x4* modelMatrices,
                                                    const Matrix4x4* const* bonePalettes,
                                                    uint32_t boneCount,
                                                    uint32_t instanceCount,
                                                    GX2Texture* diffuseTexture,
                                                    GX2Texture* envCubeMap,
                                                    float reflectionIntensity,
                                                    bool clayMode) {
#if defined(__WIIU__) || defined(__wiiu__)
    (void)envCubeMap;
    if (!m_skelShaderLoaded || !skinnedMesh.IsLoaded() || !skinnedMesh.GetVBO() || !skinnedMesh.GetIBO() ||
        skinnedMesh.GetHeader().vertexStride < SKINNED_VERTEX_STRIDE ||
        !modelMatrices || !bonePalettes || boneCount == 0 || instanceCount == 0) {
        return;
    }

    // Enlace UNICO de pipeline, shaders, texturas, samplers, PSO y VBO fuera del bucle (0 binds redundantes)
    BindSkinnedPipeline(diffuseTexture, reflectionIntensity, clayMode);

    const GX2IndexType idxType = (skinnedMesh.GetHeader().indexFormat == 1) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(skinnedMesh.GetVBO()), 0, skinnedMesh.GetHeader().vertexStride, 0);

    for (uint32_t i = 0; i < instanceCount; ++i) {
        if (!bonePalettes[i]) continue;

        UploadSkinnedVertexUniforms(m_skelMvpRegOffset, m_skelModelRegOffset, m_skelBonesRegOffset,
                                    m_vpMatrix, modelMatrices[i], bonePalettes[i], boneCount);

        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES,
                        const_cast<GX2RBuffer*>(skinnedMesh.GetIBO()),
                        idxType, skinnedMesh.GetIndexCount(), 0, 0, 1);
        m_drawCallsCount += 1;
        m_trianglesCount += skinnedMesh.GetIndexCount() / 3;
    }
#else
    (void)skinnedMesh; (void)modelMatrices; (void)bonePalettes; (void)boneCount;
    (void)instanceCount; (void)diffuseTexture; (void)envCubeMap; (void)reflectionIntensity; (void)clayMode;
#endif
}

void ForwardRendererGX2::BeginDepthPrePass() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_depthPreShaderLoaded || !m_depthPrePs) return;
    m_inDepthPrePass = true;
    // Modo Z-only con Color Writes OFF + Dummy PS (evita crash 0xc0000005 de pixel shader nulo en Cemu 2.6)
    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, FALSE);
    GX2SetTargetChannelMasks(static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0));
    GX2SetAlphaTest(FALSE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);
    GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
    GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_LEQUAL);
    m_boundShaderKind = BoundShaderKind::None;
    m_boundPbrVariantIndex = 0xFFu;
    GX2SetFetchShader(&m_depthPreFs);
    GX2SetVertexShader(m_depthPreVs);
    GX2SetPixelShader(m_depthPrePs);
#endif
}

void ForwardRendererGX2::RenderDepthPrePassBuffers(GX2RBuffer& vbo,
                                                   GX2RBuffer& ibo,
                                                   uint32_t indexCount,
                                                   uint32_t vertexStride,
                                                   const Matrix4x4& modelMatrix,
                                                   bool use32BitIndices) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_inDepthPrePass || !m_depthPreShaderLoaded || indexCount == 0) return;

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float ubo[16];
    std::memcpy(ubo, mvp.m, sizeof(ubo));
    GX2SetVertexUniformReg(0, 16, ubo);

    GX2RSetAttributeBuffer(&vbo, 0, vertexStride, 0);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, &ibo,
                    use32BitIndices ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16,
                    indexCount, 0, 0, 1);
    m_drawCallsCount += 1;
    m_trianglesCount += indexCount / 3;
#else
    (void)vbo; (void)ibo; (void)indexCount; (void)vertexStride; (void)modelMatrix; (void)use32BitIndices;
#endif
}

void ForwardRendererGX2::EndDepthPrePass() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_inDepthPrePass) return;
    m_inDepthPrePass = false;
    GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA);
    // 0x00 = sin blending hardware en RT0..RT7 para pases opacos (RHIPipelineCache habilita 0x01 solo en AlphaBlend/Additive)
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
    RHIPipelineCache::Instance().Invalidate();
#endif
}

void ForwardRendererGX2::SetTextureFilterMode(TextureFilterMode mode) {
    m_activeFilterMode = mode;
    m_activeMipFilterMode = (mode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
    if (!m_initialized) return;
    ApplyMeshSamplerState();
}

void ForwardRendererGX2::SetTextureWrapMode(TextureWrapMode mode) {
    m_activeWrapMode = mode;
    if (!m_initialized) return;
    ApplyMeshSamplerState();
}

void ForwardRendererGX2::SetTextureMipFilter(TextureMipFilterMode mode) {
    m_activeMipFilterMode = mode;
    if (!m_initialized) return;
    ApplyMeshSamplerState();
}

void ForwardRendererGX2::ResetMeshSamplerDefaults() {
    m_activeWrapMode = TextureWrapMode::Wrap;
    m_activeFilterMode = EngineConfig::Instance().graphics.textureFilter;
    m_activeMipFilterMode = (m_activeFilterMode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
    if (!m_initialized) return;
    ApplyMeshSamplerState();
}

void ForwardRendererGX2::ApplyTierBudget(const TierBudgetProfile& profile) noexcept {
    m_activeQualityTier = profile.tier;
    m_tierMaxAnisotropy = std::clamp(profile.maxAnisotropy, 1u, 16u);
    m_tierMaxPointLights = std::clamp(profile.maxActivePointLights, 1u, LightBlockUBO::MAX_POINT_LIGHTS);
    if (m_initialized) {
        ApplyMeshSamplerState();
    }
}

void ForwardRendererGX2::ApplyTextureFilterMode(TextureFilterMode mode) {
    m_activeFilterMode = mode;
    m_activeMipFilterMode = (mode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
    ApplyMeshSamplerState();
}

void ForwardRendererGX2::ApplyMeshSamplerState() {
#if defined(__WIIU__) || defined(__wiiu__)
    GX2TexXYFilterMode magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
    GX2TexXYFilterMode minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
    GX2TexAnisoRatio anisoRatio = GX2_TEX_ANISO_RATIO_NONE;

    switch (m_activeFilterMode) {
        case TextureFilterMode::Point:
            magFilter = GX2_TEX_XY_FILTER_MODE_POINT;
            minFilter = GX2_TEX_XY_FILTER_MODE_POINT;
            anisoRatio = GX2_TEX_ANISO_RATIO_NONE;
            break;
        case TextureFilterMode::Bilinear:
            magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            anisoRatio = GX2_TEX_ANISO_RATIO_NONE;
            break;
        case TextureFilterMode::Aniso2x:
            magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            anisoRatio = GX2_TEX_ANISO_RATIO_2_TO_1;
            break;
        case TextureFilterMode::Aniso4x:
            magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            anisoRatio = GX2_TEX_ANISO_RATIO_4_TO_1;
            break;
        case TextureFilterMode::Aniso8x:
            magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            anisoRatio = GX2_TEX_ANISO_RATIO_8_TO_1;
            break;
        case TextureFilterMode::Aniso16x:
            magFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            minFilter = GX2_TEX_XY_FILTER_MODE_LINEAR;
            anisoRatio = GX2_TEX_ANISO_RATIO_16_TO_1;
            break;
    }

    if (m_tierMaxAnisotropy < 2u) {
        anisoRatio = GX2_TEX_ANISO_RATIO_NONE;
    } else if (m_tierMaxAnisotropy < 4u &&
               (anisoRatio == GX2_TEX_ANISO_RATIO_4_TO_1 ||
                anisoRatio == GX2_TEX_ANISO_RATIO_8_TO_1 ||
                anisoRatio == GX2_TEX_ANISO_RATIO_16_TO_1)) {
        anisoRatio = GX2_TEX_ANISO_RATIO_2_TO_1;
    } else if (m_tierMaxAnisotropy < 8u &&
               (anisoRatio == GX2_TEX_ANISO_RATIO_8_TO_1 ||
                anisoRatio == GX2_TEX_ANISO_RATIO_16_TO_1)) {
        anisoRatio = GX2_TEX_ANISO_RATIO_4_TO_1;
    } else if (m_tierMaxAnisotropy < 16u &&
               anisoRatio == GX2_TEX_ANISO_RATIO_16_TO_1) {
        anisoRatio = GX2_TEX_ANISO_RATIO_8_TO_1;
    }

    GX2TexClampMode clampMode = GX2_TEX_CLAMP_MODE_WRAP;
    switch (m_activeWrapMode) {
        case TextureWrapMode::Wrap:
            clampMode = GX2_TEX_CLAMP_MODE_WRAP;
            break;
        case TextureWrapMode::Clamp:
            clampMode = GX2_TEX_CLAMP_MODE_CLAMP;
            break;
        case TextureWrapMode::Mirror:
            clampMode = GX2_TEX_CLAMP_MODE_MIRROR;
            break;
    }

    GX2TexMipFilterMode mipFilter = GX2_TEX_MIP_FILTER_MODE_LINEAR;
    float maxLod = 12.0f;
    switch (m_activeMipFilterMode) {
        case TextureMipFilterMode::None:
            mipFilter = GX2_TEX_MIP_FILTER_MODE_NONE;
            maxLod = 0.0f;
            break;
        case TextureMipFilterMode::Point:
            mipFilter = GX2_TEX_MIP_FILTER_MODE_POINT;
            maxLod = 12.0f;
            break;
        case TextureMipFilterMode::Linear:
            mipFilter = GX2_TEX_MIP_FILTER_MODE_LINEAR;
            maxLod = 12.0f;
            break;
    }

    GX2InitSamplerClamping(&m_meshSampler, clampMode, clampMode, GX2_TEX_CLAMP_MODE_WRAP);
    GX2InitSamplerXYFilter(&m_meshSampler, magFilter, minFilter, anisoRatio);
    GX2InitSamplerZMFilter(&m_meshSampler, GX2_TEX_Z_FILTER_MODE_NONE, mipFilter);
    GX2InitSamplerLOD(&m_meshSampler, 0.0f, maxLod, 0.0f);

    // Sampler de seguridad para texturas de 1 solo nivel (mipLevels == 1 / mipmaps == nullptr):
    // En AMD Latte R700, pedir MIP_FILTER_LINEAR o maxLod > 0 con MIP_ADDRESS == NULL cuelga la unidad TA/TD.
    GX2InitSamplerClamping(&m_meshNoMipSampler, clampMode, clampMode, GX2_TEX_CLAMP_MODE_WRAP);
    GX2InitSamplerXYFilter(&m_meshNoMipSampler, magFilter, minFilter, GX2_TEX_ANISO_RATIO_NONE);
    GX2InitSamplerZMFilter(&m_meshNoMipSampler, GX2_TEX_Z_FILTER_MODE_NONE, GX2_TEX_MIP_FILTER_MODE_NONE);
    GX2InitSamplerFilterAdjust(&m_meshNoMipSampler, FALSE, GX2_TEX_MIP_PERF_MODE_DISABLE, GX2_TEX_Z_PERF_MODE_DISABLED);
    GX2InitSamplerLOD(&m_meshNoMipSampler, 0.0f, 0.0f, 0.0f);
#endif
}

bool ForwardRendererGX2::InitAtmosphericAndParticleShaders() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_atmoSkyPipe.loaded) {
        m_atmoSkyPipe.loaded = LoadPBRVariantFromGSH(
            SKYDOME_ATMO_GX2_GSH_DATA, static_cast<uint32_t>(SKYDOME_ATMO_GX2_GSH_SIZE),
            "AtmoSky_VS_Hdr", "AtmoSky_VS_Prog", "AtmoSky_PS_Hdr", "AtmoSky_PS_Prog", "AtmoSky_FS_Prog",
            m_atmoSkyPipe.vs, m_atmoSkyPipe.vsProgram, m_atmoSkyPipe.ps, m_atmoSkyPipe.psProgram,
            m_atmoSkyPipe.fs, m_atmoSkyPipe.fsProgram,
            m_atmoSkyPipe.diffuseSlot, m_atmoSkyPipe.skyboxSlot, nullptr, nullptr, nullptr);
    }
    if (!m_softParticlePipe.loaded) {
        m_softParticlePipe.loaded = LoadPBRVariantFromGSH(
            SOFT_PARTICLE_GX2_GSH_DATA, static_cast<uint32_t>(SOFT_PARTICLE_GX2_GSH_SIZE),
            "SoftPart_VS_Hdr", "SoftPart_VS_Prog", "SoftPart_PS_Hdr", "SoftPart_PS_Prog", "SoftPart_FS_Prog",
            m_softParticlePipe.vs, m_softParticlePipe.vsProgram, m_softParticlePipe.ps, m_softParticlePipe.psProgram,
            m_softParticlePipe.fs, m_softParticlePipe.fsProgram,
            m_softParticlePipe.diffuseSlot, m_softParticlePipe.skyboxSlot, nullptr, nullptr, nullptr);
        if (m_softParticlePipe.loaded && m_softParticlePipe.ps && m_softParticlePipe.ps->samplerVars) {
            for (uint32_t s = 0u; s < m_softParticlePipe.ps->samplerVarCount; ++s) {
                const auto& svar = m_softParticlePipe.ps->samplerVars[s];
                if (svar.name && std::strcmp(svar.name, "uSceneDepth") == 0) {
                    m_softParticlePipe.shadowSlot = static_cast<int32_t>(svar.location);
                    break;
                }
            }
        }
    }
    if (!m_softPartBatchPipe.loaded && SOFT_PARTICLE_INST_GX2_GSH_DATA && SOFT_PARTICLE_INST_GX2_GSH_SIZE > 0u) {
        const uint8_t* raw = SOFT_PARTICLE_INST_GX2_GSH_DATA;
        const uint32_t rawSize = static_cast<uint32_t>(SOFT_PARTICLE_INST_GX2_GSH_SIZE);
        const uint32_t vsHdr = GFDGetVertexShaderHeaderSize(0, raw);
        const uint32_t vsProg = GFDGetVertexShaderProgramSize(0, raw);
        const uint32_t psHdr = GFDGetPixelShaderHeaderSize(0, raw);
        const uint32_t psProg = GFDGetPixelShaderProgramSize(0, raw);
        if (vsHdr > 0u && vsProg > 0u && psHdr > 0u && psProg > 0u) {
            m_softPartBatchPipe.vs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdr, MemoryTag::ShaderProgram, "SPBatch_VS_Hdr"));
            m_softPartBatchPipe.vsProgram = MemoryManager::Instance().AllocAligned(256u, vsProg, MemoryTag::ShaderProgram, "SPBatch_VS_Prog");
            m_softPartBatchPipe.ps = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdr, MemoryTag::ShaderProgram, "SPBatch_PS_Hdr"));
            m_softPartBatchPipe.psProgram = MemoryManager::Instance().AllocAligned(256u, psProg, MemoryTag::ShaderProgram, "SPBatch_PS_Prog");
            if (m_softPartBatchPipe.vs && m_softPartBatchPipe.vsProgram && m_softPartBatchPipe.ps && m_softPartBatchPipe.psProgram &&
                GFDGetVertexShader(m_softPartBatchPipe.vs, m_softPartBatchPipe.vsProgram, 0, raw) &&
                GFDGetPixelShader(m_softPartBatchPipe.ps, m_softPartBatchPipe.psProgram, 0, raw)) {
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_softPartBatchPipe.vsProgram, vsProg);
                GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_softPartBatchPipe.psProgram, psProg);
                GX2AttribStream attrs[5]{};
                uint32_t numAttrs = 0u;
                const uint32_t xyzw = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
                const uint32_t xyz  = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
                const uint32_t xy   = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
                if (m_softPartBatchPipe.vs->attribVars) {
                    for (uint32_t i = 0u; i < m_softPartBatchPipe.vs->attribVarCount && numAttrs < 5u; ++i) {
                        const auto& v = m_softPartBatchPipe.vs->attribVars[i];
                        if (!v.name) continue;
                        if (std::strcmp(v.name, "aPos") == 0) {
                            attrs[numAttrs++] = {v.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, pos)), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u, xyz, GX2_ENDIAN_SWAP_DEFAULT};
                        } else if (std::strcmp(v.name, "aTexCoord") == 0) {
                            attrs[numAttrs++] = {v.location, 0u, static_cast<uint32_t>(offsetof(MeshVertex, texCoord)), GX2_ATTRIB_FORMAT_FLOAT_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u, xy, GX2_ENDIAN_SWAP_DEFAULT};
                        } else if (std::strcmp(v.name, "aInstPosRadius") == 0) {
                            attrs[numAttrs++] = {v.location, 1u, 0u, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, GX2_ATTRIB_INDEX_PER_INSTANCE, 1u, xyzw, GX2_ENDIAN_SWAP_DEFAULT};
                        } else if (std::strcmp(v.name, "aInstColorAlpha") == 0) {
                            attrs[numAttrs++] = {v.location, 1u, 16u, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, GX2_ATTRIB_INDEX_PER_INSTANCE, 1u, xyzw, GX2_ENDIAN_SWAP_DEFAULT};
                        } else if (std::strcmp(v.name, "aInstStretchSoft") == 0) {
                            attrs[numAttrs++] = {v.location, 1u, 32u, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, GX2_ATTRIB_INDEX_PER_INSTANCE, 1u, xyzw, GX2_ENDIAN_SWAP_DEFAULT};
                        }
                    }
                }
                const uint32_t fsSize = (numAttrs > 0u) ? GX2CalcFetchShaderSizeEx(numAttrs, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE) : 0u;
                if (fsSize > 0u) {
                    m_softPartBatchPipe.fsProgram = MemoryManager::Instance().AllocAligned(256u, fsSize, MemoryTag::ShaderProgram, "SPBatch_FS_Prog");
                }
                if (m_softPartBatchPipe.fsProgram) {
                    GX2InitFetchShaderEx(&m_softPartBatchPipe.fs, static_cast<uint8_t*>(m_softPartBatchPipe.fsProgram), numAttrs, attrs,
                                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
                    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_softPartBatchPipe.fsProgram, fsSize);
                    m_softPartBatchPipe.shadowSlot = -1;
                    if (m_softPartBatchPipe.ps->samplerVars) {
                        for (uint32_t s = 0u; s < m_softPartBatchPipe.ps->samplerVarCount; ++s) {
                            if (m_softPartBatchPipe.ps->samplerVars[s].name &&
                                std::strcmp(m_softPartBatchPipe.ps->samplerVars[s].name, "uSceneDepth") == 0) {
                                m_softPartBatchPipe.shadowSlot = static_cast<int32_t>(m_softPartBatchPipe.ps->samplerVars[s].location);
                                break;
                            }
                        }
                    }
                    if (!m_softParticleRingBuffer) {
                        const uint32_t ringBytes = MAX_FRAMES_IN_FLIGHT * MAX_PARTICLE_BATCH * static_cast<uint32_t>(sizeof(Graphics::SoftParticleInstance));
                        m_softParticleRingBuffer = MemoryManager::Instance().AllocAligned(256u, ringBytes, MemoryTag::VertexBuffer, "SPBatch_RingBuf");
                    }
                    if (m_softParticleRingBuffer) {
                        m_softPartBatchPipe.loaded = true;
                    }
                }
                if (!m_softPartBatchPipe.loaded) {
                    if (m_softPartBatchPipe.vs)        { void* p = m_softPartBatchPipe.vs; MemoryManager::Instance().Free(p); m_softPartBatchPipe.vs = nullptr; }
                    if (m_softPartBatchPipe.vsProgram) { MemoryManager::Instance().FreeAligned(m_softPartBatchPipe.vsProgram); m_softPartBatchPipe.vsProgram = nullptr; }
                    if (m_softPartBatchPipe.ps)        { void* p = m_softPartBatchPipe.ps; MemoryManager::Instance().Free(p); m_softPartBatchPipe.ps = nullptr; }
                    if (m_softPartBatchPipe.psProgram) { MemoryManager::Instance().FreeAligned(m_softPartBatchPipe.psProgram); m_softPartBatchPipe.psProgram = nullptr; }
                    if (m_softPartBatchPipe.fsProgram) { MemoryManager::Instance().FreeAligned(m_softPartBatchPipe.fsProgram); m_softPartBatchPipe.fsProgram = nullptr; }
                }
            }
        }
    }
    return m_atmoSkyPipe.loaded && m_softParticlePipe.loaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::IsAtmosphericSkyReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    return m_initialized && m_atmoSkyPipe.loaded;
#else
    return m_initialized;
#endif
}

bool ForwardRendererGX2::IsSoftParticleReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    return m_initialized && m_softParticlePipe.loaded;
#else
    return m_initialized;
#endif
}

void ForwardRendererGX2::RenderAtmosphericSky(StaticMesh& skydomeMesh, const AtmosphericSkyParams& params) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !skydomeMesh.IsLoaded() || !m_atmoSkyPipe.loaded) return;
    NELEO_PROFILE_SCOPE(ProfileZone::SkyboxWater);

    if (m_boundShaderKind != BoundShaderKind::AtmoSky) {
        GX2SetFetchShader(&m_atmoSkyPipe.fs);
        GX2SetVertexShader(m_atmoSkyPipe.vs);
        GX2SetPixelShader(m_atmoSkyPipe.ps);
        m_boundShaderKind = BoundShaderKind::AtmoSky;
        m_boundPbrVariantIndex = 0xFFu;
    }

    Matrix4x4 skyView = m_viewMatrix;
    skyView.m[12] = 0.0f;
    skyView.m[13] = 0.0f;
    skyView.m[14] = 0.0f;
    const Matrix4x4 skyVP = m_projMatrix * skyView;

    alignas(256) float skyUniforms[16];
    std::memcpy(skyUniforms, skyVP.m, sizeof(skyUniforms));
    GX2SetVertexUniformReg(0u, 16u, skyUniforms);

    const Point3D sunDir = params.sunDir.Normalized();
    alignas(256) float atmoData[8] = {
        sunDir.x, sunDir.y, sunDir.z, std::clamp(params.turbidity, 1.0f, 8.0f),
        std::max(0.0f, params.rayleighStrength), std::max(0.0f, params.mieStrength),
        std::max(0.0f, params.sunIntensity), std::max(0.1f, params.exposure)
    };
    GX2SetPixelUniformReg(0u, 8u, atmoData);

    // Early-Z Reversed Draw Order: Z = W = 1.0, compare = LEQUAL, depthWrite = false
    RHIPipelineCache::Instance().BindState(RHIPipelineState(true, false, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false));

    if (skydomeMesh.GetVBO() && skydomeMesh.GetIBO() && skydomeMesh.GetIndexCount() > 0u) {
        const GX2IndexType idxType = (skydomeMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
        GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(skydomeMesh.GetVBO()), 0u, skydomeMesh.GetHeader().vertexStride, 0u);
        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(skydomeMesh.GetIBO()),
                        idxType, skydomeMesh.GetIndexCount(), 0u, 0u, 1u);
        m_drawCallsCount += 1u;
        m_trianglesCount += skydomeMesh.GetIndexCount() / 3u;
    }
#else
    (void)skydomeMesh;
    (void)params;
#endif
}

GX2Texture* ForwardRendererGX2::PrepareSoftParticleDepth(GX2Texture* sceneDepthTex,
                                                         uint32_t width,
                                                         uint32_t height) {
    (void)width;
    (void)height;
#if defined(__WIIU__) || defined(__wiiu__)
    if (sceneDepthTex && sceneDepthTex->surface.image && sceneDepthTex->surface.imageSize > 0u) {
        GX2Invalidate(GX2_INVALIDATE_MODE_DEPTH_BUFFER,
                      sceneDepthTex->surface.image, sceneDepthTex->surface.imageSize);
        GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE,
                      sceneDepthTex->surface.image, sceneDepthTex->surface.imageSize);
    }
#endif
    return sceneDepthTex;
}

void ForwardRendererGX2::RenderSoftParticleQuad(const StaticMesh& quadMesh,
                                                const Matrix4x4& modelMatrix,
                                                const SoftParticleRenderParams& params,
                                                GX2Texture* sceneDepthTex,
                                                GX2Texture* spriteTex) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !quadMesh.IsLoaded() || !m_softParticlePipe.loaded ||
        !quadMesh.GetVBO() || !quadMesh.GetIBO() || quadMesh.GetIndexCount() == 0u) {
        return;
    }

    if (m_boundShaderKind != BoundShaderKind::SoftParticle) {
        GX2SetFetchShader(&m_softParticlePipe.fs);
        GX2SetVertexShader(m_softParticlePipe.vs);
        GX2SetPixelShader(m_softParticlePipe.ps);
        m_boundShaderKind = BoundShaderKind::SoftParticle;
        m_boundPbrVariantIndex = 0xFFu;
    }

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[48]{};
    std::memcpy(&vsUniforms[0], mvp.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[32], m_shadowLightVP.m, 16u * sizeof(float));
    GX2SetVertexUniformReg(0u, 48u, vsUniforms);

    const float safeNear = std::max(0.05f, params.nearPlane);
    const float safeFar  = std::max(safeNear + 1.0f, params.farPlane);
    const float invW     = 1.0f / static_cast<float>(std::max(1u, params.viewportWidth));
    const float invH     = 1.0f / static_cast<float>(std::max(1u, params.viewportHeight));
    const bool softOn    = params.useSoftFade && (sceneDepthTex != nullptr);
    const bool hasSprite = (spriteTex != nullptr);

    alignas(256) float psData[12] = {
        params.tint.x, params.tint.y, params.tint.z, std::clamp(params.alpha, 0.0f, 1.0f),
        safeNear, safeFar, std::max(0.05f, params.softRange), invW,
        invH, softOn ? 1.0f : 0.0f, params.isSmoke ? 1.0f : 0.0f, hasSprite ? 1.0f : 0.0f
    };
    GX2SetPixelUniformReg(0u, 12u, psData);

    const GX2Texture* activeSprite = spriteTex ? spriteTex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
    if (activeSprite && m_softParticlePipe.diffuseSlot >= 0) {
        BindMeshTextureAndSampler(activeSprite, static_cast<uint32_t>(m_softParticlePipe.diffuseSlot));
    }
    GX2Texture* activeDepth = sceneDepthTex ? sceneDepthTex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
    if (activeDepth && m_softParticlePipe.shadowSlot >= 0 && m_depthPointSamplerCreated) {
        const uint32_t slot = static_cast<uint32_t>(m_softParticlePipe.shadowSlot);
        GX2SetPixelTexture(activeDepth, slot);
        GX2SetPixelSampler(&m_depthPointSampler, slot);
    }

    const BlendMode bmode = params.additiveBlend ? BlendMode::Additive : BlendMode::AlphaBlend;
    RHIPipelineCache::Instance().BindState(RHIPipelineState(true, false, RHI_COMPARE_LEQUAL, bmode, false));

    const GX2IndexType idxType = (quadMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(quadMesh.GetVBO()), 0u, quadMesh.GetHeader().vertexStride, 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(quadMesh.GetIBO()),
                    idxType, quadMesh.GetIndexCount(), 0u, 0u, 1u);
    m_drawCallsCount += 1u;
    m_trianglesCount += quadMesh.GetIndexCount() / 3u;
#else
    (void)quadMesh;
    (void)modelMatrix;
    (void)params;
    (void)sceneDepthTex;
    (void)spriteTex;
#endif
}

bool ForwardRendererGX2::InitMorphTargetShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_morphPipe.loaded) return true;
    const uint8_t* raw = MORPH_PBR_GX2_GSH_DATA;
    const uint32_t rawSize = static_cast<uint32_t>(MORPH_PBR_GX2_GSH_SIZE);
    if (!raw || rawSize == 0u) return false;

    const uint32_t vsHdrSize  = GFDGetVertexShaderHeaderSize(0, raw);
    const uint32_t vsProgSize = GFDGetVertexShaderProgramSize(0, raw);
    const uint32_t psHdrSize  = GFDGetPixelShaderHeaderSize(0, raw);
    const uint32_t psProgSize = GFDGetPixelShaderProgramSize(0, raw);
    if (vsHdrSize == 0u || vsProgSize == 0u || psHdrSize == 0u || psProgSize == 0u) return false;

    auto cleanupPartial = [this]() {
        if (m_morphPipe.vs)        { void* p = m_morphPipe.vs; MemoryManager::Instance().Free(p); m_morphPipe.vs = nullptr; }
        if (m_morphPipe.vsProgram) { MemoryManager::Instance().FreeAligned(m_morphPipe.vsProgram); m_morphPipe.vsProgram = nullptr; }
        if (m_morphPipe.ps)        { void* p = m_morphPipe.ps; MemoryManager::Instance().Free(p); m_morphPipe.ps = nullptr; }
        if (m_morphPipe.psProgram) { MemoryManager::Instance().FreeAligned(m_morphPipe.psProgram); m_morphPipe.psProgram = nullptr; }
        if (m_morphPipe.fsProgram) { MemoryManager::Instance().FreeAligned(m_morphPipe.fsProgram); m_morphPipe.fsProgram = nullptr; }
    };

    m_morphPipe.vs        = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "MorphPBR_VS_Hdr"));
    m_morphPipe.vsProgram = MemoryManager::Instance().AllocAligned(256u, vsProgSize, MemoryTag::ShaderProgram, "MorphPBR_VS_Prog");
    m_morphPipe.ps        = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "MorphPBR_PS_Hdr"));
    m_morphPipe.psProgram = MemoryManager::Instance().AllocAligned(256u, psProgSize, MemoryTag::ShaderProgram, "MorphPBR_PS_Prog");

    if (!m_morphPipe.vs || !m_morphPipe.vsProgram || !m_morphPipe.ps || !m_morphPipe.psProgram ||
        !GFDGetVertexShader(m_morphPipe.vs, m_morphPipe.vsProgram, 0, raw) ||
        !GFDGetPixelShader(m_morphPipe.ps, m_morphPipe.psProgram, 0, raw)) {
        cleanupPartial();
        return false;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_morphPipe.vsProgram, vsProgSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_morphPipe.psProgram, psProgSize);

    struct MorphAttribDesc {
        const char* name;
        uint32_t stream;
        uint32_t offset;
        GX2AttribFormat format;
        uint32_t mask;
    };
    const uint32_t xyzMask  = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1);
    const uint32_t xyMask   = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    const uint32_t xyzwMask = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
    const MorphAttribDesc attribMap[12] = {
        {"aPos",        0u, static_cast<uint32_t>(offsetof(MeshVertex, pos)),             GX2_ATTRIB_FORMAT_FLOAT_32_32_32,    xyzMask},
        {"aNormal",     0u, static_cast<uint32_t>(offsetof(MeshVertex, normal)),          GX2_ATTRIB_FORMAT_FLOAT_32_32_32,    xyzMask},
        {"aTexCoord",   0u, static_cast<uint32_t>(offsetof(MeshVertex, texCoord)),        GX2_ATTRIB_FORMAT_FLOAT_32_32,       xyMask},
        {"aColor",      0u, static_cast<uint32_t>(offsetof(MeshVertex, color)),           GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32, xyzwMask},
        {"aMorphPos0",  1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaPos[0])),    GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphPos1",  1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaPos[1])),    GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphPos2",  1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaPos[2])),    GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphPos3",  1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaPos[3])),    GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphNorm0", 1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaNormal[0])), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphNorm1", 1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaNormal[1])), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphNorm2", 1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaNormal[2])), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask},
        {"aMorphNorm3", 1u, static_cast<uint32_t>(offsetof(MorphDeltaVertex, deltaNormal[3])), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, xyzMask}
    };

    GX2AttribStream attrs[12]{};
    uint32_t numAttrs = 0u;
    if (m_morphPipe.vs->attribVarCount > 0u && m_morphPipe.vs->attribVars != nullptr) {
        for (uint32_t i = 0u; i < m_morphPipe.vs->attribVarCount && numAttrs < 12u; ++i) {
            const auto& var = m_morphPipe.vs->attribVars[i];
            if (!var.name) continue;
            for (const auto& entry : attribMap) {
                if (std::strcmp(var.name, entry.name) == 0) {
                    attrs[numAttrs] = {var.location, entry.stream, entry.offset, entry.format,
                                       GX2_ATTRIB_INDEX_PER_VERTEX, 0u, entry.mask, GX2_ENDIAN_SWAP_DEFAULT};
                    ++numAttrs;
                    break;
                }
            }
        }
    }
    if (numAttrs == 0u) {
        cleanupPartial();
        return false;
    }

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(numAttrs, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_morphPipe.fsProgram = MemoryManager::Instance().AllocAligned(256u, fsSize, MemoryTag::ShaderProgram, "MorphPBR_FS_Prog");
    if (!m_morphPipe.fsProgram) {
        cleanupPartial();
        return false;
    }

    GX2InitFetchShaderEx(&m_morphPipe.fs, static_cast<uint8_t*>(m_morphPipe.fsProgram), numAttrs, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_morphPipe.fsProgram, fsSize);

    m_morphPipe.diffuseSlot = -1;
    if (m_morphPipe.ps->samplerVarCount > 0u && m_morphPipe.ps->samplerVars != nullptr) {
        for (uint32_t s = 0u; s < m_morphPipe.ps->samplerVarCount; ++s) {
            const auto& svar = m_morphPipe.ps->samplerVars[s];
            if (svar.name && std::strcmp(svar.name, "uTexture") == 0) {
                m_morphPipe.diffuseSlot = static_cast<int32_t>(svar.location);
                break;
            }
        }
    }

    m_morphPipe.loaded = true;
    return true;
#else
    return true;
#endif
}

bool ForwardRendererGX2::IsMorphTargetReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    return m_initialized && m_morphPipe.loaded;
#else
    return m_initialized;
#endif
}

void ForwardRendererGX2::RenderMorphTargetMesh(const MorphTargetMesh& mesh,
                                               const Matrix4x4& modelMatrix,
                                               const MaterialPropertyBlock& material) {
#if defined(__WIIU__) || defined(__wiiu__)
    const StaticMesh& base = mesh.GetBaseMesh();
    if (!m_initialized || !mesh.IsLoaded() || !m_morphPipe.loaded ||
        !base.GetVBO() || !base.GetIBO() || !mesh.GetDeltaVBO() || base.GetIndexCount() == 0u) {
        return;
    }
    NELEO_PROFILE_SCOPE(ProfileZone::OpaquePBR);

    if (m_boundShaderKind != BoundShaderKind::MorphPBR) {
        GX2SetFetchShader(&m_morphPipe.fs);
        GX2SetVertexShader(m_morphPipe.vs);
        GX2SetPixelShader(m_morphPipe.ps);
        m_boundShaderKind = BoundShaderKind::MorphPBR;
        m_boundPbrVariantIndex = 0xFFu;
    }

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[36]{};
    std::memcpy(&vsUniforms[0], mvp.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[32], mesh.GetWeights(), 4u * sizeof(float));
    GX2SetVertexUniformReg(0u, 36u, vsUniforms);

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const GX2Texture* tex = static_cast<const GX2Texture*>(material.diffuseTexture);
    const bool hasTex = (tex != nullptr);
    alignas(256) float psData[24] = {
        m_camPos.x, m_camPos.y, m_camPos.z, std::clamp(material.ubo.pbrParams[0], 0.06f, 1.0f),
        lights.dirLightDir[0], lights.dirLightDir[1], lights.dirLightDir[2], std::clamp(material.ubo.pbrParams[1], 0.0f, 1.0f),
        lights.dirLightColor[0], lights.dirLightColor[1], lights.dirLightColor[2], lights.dirLightColor[3],
        material.ubo.albedoTint[0], material.ubo.albedoTint[1], material.ubo.albedoTint[2], hasTex ? 1.0f : 0.0f,
        std::max(material.ubo.materialParams[3], 0.25f), std::max(material.ubo.pbrParams[2], 1.0f), 0.0f, 0.0f,
        material.ubo.emissive[0], material.ubo.emissive[1], material.ubo.emissive[2], 0.0f
    };
    GX2SetPixelUniformReg(0u, 24u, psData);

    const GX2Texture* activeTex = hasTex ? tex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
    if (activeTex && m_morphPipe.diffuseSlot >= 0) {
        BindMeshTextureAndSampler(activeTex, static_cast<uint32_t>(m_morphPipe.diffuseSlot));
    }

    RHIPipelineCache::Instance().BindState(RHIPipelineState(
        material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL, material.blendMode, material.backfaceCull));

    const GX2IndexType idxType = (base.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(base.GetVBO()), 0u, base.GetHeader().vertexStride, 0u);
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetDeltaVBO()), 1u, sizeof(MorphDeltaVertex), 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(base.GetIBO()),
                    idxType, base.GetIndexCount(), 0u, 0u, 1u);
    m_drawCallsCount += 1u;
    m_trianglesCount += base.GetIndexCount() / 3u;
#else
    (void)mesh;
    (void)modelMatrix;
    (void)material;
#endif
}

bool ForwardRendererGX2::InitDecalShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (m_decalPipe.loaded) return true;
    m_decalPipe.loaded = LoadPBRVariantFromGSH(
        DECAL_GX2_GSH_DATA, static_cast<uint32_t>(DECAL_GX2_GSH_SIZE),
        "Decal_VS_Hdr", "Decal_VS_Prog", "Decal_PS_Hdr", "Decal_PS_Prog", "Decal_FS_Prog",
        m_decalPipe.vs, m_decalPipe.vsProgram, m_decalPipe.ps, m_decalPipe.psProgram,
        m_decalPipe.fs, m_decalPipe.fsProgram,
        m_decalPipe.diffuseSlot, m_decalPipe.skyboxSlot, nullptr, nullptr, nullptr);
    if (m_decalPipe.loaded && m_decalPipe.ps && m_decalPipe.ps->samplerVars) {
        for (uint32_t s = 0u; s < m_decalPipe.ps->samplerVarCount; ++s) {
            const auto& svar = m_decalPipe.ps->samplerVars[s];
            if (svar.name && std::strcmp(svar.name, "uSceneDepth") == 0) {
                m_decalPipe.shadowSlot = static_cast<int32_t>(svar.location);
                break;
            }
        }
    }
    return m_decalPipe.loaded;
#else
    return true;
#endif
}

bool ForwardRendererGX2::IsDecalShaderReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    return m_initialized && m_decalPipe.loaded;
#else
    return m_initialized;
#endif
}

void ForwardRendererGX2::RenderProjectedDecal(const StaticMesh& unitCubeMesh,
                                              const ProjectedDecal& decal,
                                              GX2Texture* sceneDepthTex,
                                              uint32_t viewportWidth,
                                              uint32_t viewportHeight) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !decal.active || !unitCubeMesh.IsLoaded() || !m_decalPipe.loaded ||
        !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() || unitCubeMesh.GetIndexCount() == 0u ||
        sceneDepthTex == nullptr) {
        return;
    }

    Matrix4x4 invVP{};
    if (!DecalSystem::InvertMatrix4x4(m_vpMatrix, invVP)) {
        return;
    }

    if (m_boundShaderKind != BoundShaderKind::Decal) {
        GX2SetFetchShader(&m_decalPipe.fs);
        GX2SetVertexShader(m_decalPipe.vs);
        GX2SetPixelShader(m_decalPipe.ps);
        m_boundShaderKind = BoundShaderKind::Decal;
        m_boundPbrVariantIndex = 0xFFu;
    }

    if (sceneDepthTex && m_decalPipe.shadowSlot >= 0 && m_depthPointSamplerCreated) {
        const uint32_t slot = static_cast<uint32_t>(m_decalPipe.shadowSlot);
        GX2SetPixelTexture(sceneDepthTex, slot);
        GX2SetPixelSampler(&m_depthPointSampler, slot);
    }

    // Front-Face Culling + Depth Test GEQUAL: rasteriza solo caras traseras detras de escena
    // (evita doble sombreado/blending por pixel tanto fuera como dentro del OBB).
    RHIPipelineCache::Instance().BindState(
        RHIPipelineState(true, false, RHI_COMPARE_GEQUAL, BlendMode::AlphaBlend, true, RHI_FRONT_FACE_CW));
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(unitCubeMesh.GetVBO()), 0u, unitCubeMesh.GetHeader().vertexStride, 0u);

    float alpha = std::clamp(decal.tint[3], 0.0f, 1.0f);
    if (decal.maxLifetime > 0.0f) {
        const float rem = decal.maxLifetime - decal.lifetime;
        if (rem <= 0.0f) return;
        if (rem < decal.fadeOutDuration) {
            alpha *= std::clamp(rem / std::max(decal.fadeOutDuration, 0.05f), 0.0f, 1.0f);
        }
    }

    const Matrix4x4 mvp = m_vpMatrix * decal.modelMatrix;
    alignas(256) float vsUniforms[16]{};
    std::memcpy(vsUniforms, mvp.m, sizeof(vsUniforms));
    GX2SetVertexUniformReg(0u, 16u, vsUniforms);

    const Matrix4x4 invVPToLocal = decal.invModelMatrix * invVP;
    const float invW = 1.0f / static_cast<float>(std::max(1u, viewportWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, viewportHeight));
    const bool hasTex = (decal.texture != nullptr);

    alignas(256) float psData[28]{};
    std::memcpy(&psData[0], invVPToLocal.m, 16u * sizeof(float));
    psData[16] = decal.tint[0];
    psData[17] = decal.tint[1];
    psData[18] = decal.tint[2];
    psData[19] = alpha;
    psData[20] = invW;
    psData[21] = invH;
    psData[22] = -2.0f; // ndcYScale en GX2 (origen top-left)
    psData[23] = 1.0f;  // ndcYBias en GX2
    psData[24] = hasTex ? 1.0f : 0.0f;
    psData[25] = 0.15f;
    psData[26] = 0.0f;
    psData[27] = 0.0f;
    GX2SetPixelUniformReg(0u, 28u, psData);

    const GX2Texture* activeTex = hasTex ? decal.texture : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
    if (activeTex && m_decalPipe.diffuseSlot >= 0) {
        BindMeshTextureAndSampler(activeTex, static_cast<uint32_t>(m_decalPipe.diffuseSlot));
    }

    const GX2IndexType idxType = (unitCubeMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(unitCubeMesh.GetIBO()),
                    idxType, unitCubeMesh.GetIndexCount(), 0u, 0u, 1u);
    m_drawCallsCount += 1u;
    m_trianglesCount += unitCubeMesh.GetIndexCount() / 3u;
#else
    (void)unitCubeMesh;
    (void)decal;
    (void)sceneDepthTex;
    (void)viewportWidth;
    (void)viewportHeight;
#endif
}

void ForwardRendererGX2::RenderDecalSystem(const StaticMesh& unitCubeMesh,
                                           const DecalSystem& decals,
                                           GX2Texture* sceneDepthTex,
                                           uint32_t viewportWidth,
                                           uint32_t viewportHeight) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || decals.GetActiveCount() == 0u || !unitCubeMesh.IsLoaded() ||
        !m_decalPipe.loaded || !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() ||
        unitCubeMesh.GetIndexCount() == 0u || sceneDepthTex == nullptr) {
        return;
    }

    Matrix4x4 invVP{};
    if (!DecalSystem::InvertMatrix4x4(m_vpMatrix, invVP)) {
        return;
    }

    if (m_boundShaderKind != BoundShaderKind::Decal) {
        GX2SetFetchShader(&m_decalPipe.fs);
        GX2SetVertexShader(m_decalPipe.vs);
        GX2SetPixelShader(m_decalPipe.ps);
        m_boundShaderKind = BoundShaderKind::Decal;
        m_boundPbrVariantIndex = 0xFFu;
    }

    if (m_decalPipe.shadowSlot >= 0 && m_depthPointSamplerCreated) {
        const uint32_t slot = static_cast<uint32_t>(m_decalPipe.shadowSlot);
        GX2SetPixelTexture(sceneDepthTex, slot);
        GX2SetPixelSampler(&m_depthPointSampler, slot);
    }

    RHIPipelineCache::Instance().BindState(
        RHIPipelineState(true, false, RHI_COMPARE_GEQUAL, BlendMode::AlphaBlend, true, RHI_FRONT_FACE_CW));
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(unitCubeMesh.GetVBO()), 0u, unitCubeMesh.GetHeader().vertexStride, 0u);
    const GX2IndexType idxType = (unitCubeMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    const float invW = 1.0f / static_cast<float>(std::max(1u, viewportWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, viewportHeight));

    const ProjectedDecal* pool = decals.GetPool();
    for (uint32_t i = 0u; i < DecalSystem::GetCapacity(); ++i) {
        const ProjectedDecal& d = pool[i];
        if (!d.active) continue;
        const float effAlpha = decals.ComputeEffectiveAlpha(i);
        if (effAlpha <= 0.001f) continue;

        const Matrix4x4 mvp = m_vpMatrix * d.modelMatrix;
        alignas(256) float vsUniforms[16]{};
        std::memcpy(vsUniforms, mvp.m, sizeof(vsUniforms));
        GX2SetVertexUniformReg(0u, 16u, vsUniforms);

        const Matrix4x4 invVPToLocal = d.invModelMatrix * invVP;
        const bool hasTex = (d.texture != nullptr);
        alignas(256) float psData[28]{};
        std::memcpy(&psData[0], invVPToLocal.m, 16u * sizeof(float));
        psData[16] = d.tint[0];
        psData[17] = d.tint[1];
        psData[18] = d.tint[2];
        psData[19] = effAlpha;
        psData[20] = invW;
        psData[21] = invH;
        psData[22] = -2.0f;
        psData[23] = 1.0f;
        psData[24] = hasTex ? 1.0f : 0.0f;
        psData[25] = 0.15f;
        psData[26] = 0.0f;
        psData[27] = 0.0f;
        GX2SetPixelUniformReg(0u, 28u, psData);

        const GX2Texture* activeTex = hasTex ? d.texture : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
        if (activeTex && m_decalPipe.diffuseSlot >= 0) {
            BindMeshTextureAndSampler(activeTex, static_cast<uint32_t>(m_decalPipe.diffuseSlot));
        }

        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(unitCubeMesh.GetIBO()),
                        idxType, unitCubeMesh.GetIndexCount(), 0u, 0u, 1u);
        m_drawCallsCount += 1u;
        m_trianglesCount += unitCubeMesh.GetIndexCount() / 3u;
    }
#else
    (void)unitCubeMesh;
    (void)decals;
    (void)sceneDepthTex;
    (void)viewportWidth;
    (void)viewportHeight;
#endif
}

bool ForwardRendererGX2::InitClusteredPBRShader() {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_clusteredPipe.loaded) {
        m_clusteredPipe.loaded = LoadPBRVariantFromGSH(
            PBR_CLUSTERED_GX2_GSH_DATA, static_cast<uint32_t>(PBR_CLUSTERED_GX2_GSH_SIZE),
            "ClusteredPBR_VS_Hdr", "ClusteredPBR_VS_Prog", "ClusteredPBR_PS_Hdr", "ClusteredPBR_PS_Prog",
            "ClusteredPBR_FS_Prog",
            m_clusteredPipe.vs, m_clusteredPipe.vsProgram, m_clusteredPipe.ps, m_clusteredPipe.psProgram,
            m_clusteredPipe.fs, m_clusteredPipe.fsProgram,
            m_clusteredPipe.diffuseSlot, m_clusteredPipe.skyboxSlot, nullptr, nullptr, nullptr);
        if (m_clusteredPipe.loaded && m_clusteredPipe.ps && m_clusteredPipe.ps->samplerVars) {
            for (uint32_t s = 0u; s < m_clusteredPipe.ps->samplerVarCount; ++s) {
                const auto& svar = m_clusteredPipe.ps->samplerVars[s];
                if (!svar.name) continue;
                if (std::strcmp(svar.name, "uClusterGrid") == 0) {
                    m_clusteredPipe.skyboxSlot = static_cast<int32_t>(svar.location);
                } else if (std::strcmp(svar.name, "uLightData") == 0) {
                    m_clusteredPipe.shadowSlot = static_cast<int32_t>(svar.location);
                }
            }
        }
    }

    if (!m_clusteredTexCreated) {
        bool allAllocOk = true;
        for (uint32_t s = 0u; s < CLUSTER_TEX_SLOTS; ++s) {
            std::memset(&m_clusterGridTex[s], 0, sizeof(m_clusterGridTex[s]));
            m_clusterGridTex[s].surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
            m_clusterGridTex[s].surface.width = ClusteredLightCuller::GRID_TEX_WIDTH;
            m_clusterGridTex[s].surface.height = ClusteredLightCuller::GRID_TEX_HEIGHT;
            m_clusterGridTex[s].surface.depth = 1u;
            m_clusterGridTex[s].surface.mipLevels = 1u;
            m_clusterGridTex[s].surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
            m_clusterGridTex[s].surface.aa = GX2_AA_MODE1X;
            m_clusterGridTex[s].surface.use = GX2_SURFACE_USE_TEXTURE;
            m_clusterGridTex[s].surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
            GX2CalcSurfaceSizeAndAlignment(&m_clusterGridTex[s].surface);

            std::memset(&m_lightDataTex[s], 0, sizeof(m_lightDataTex[s]));
            m_lightDataTex[s].surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
            m_lightDataTex[s].surface.width = ClusteredLightCuller::LIGHT_TEX_WIDTH;
            m_lightDataTex[s].surface.height = ClusteredLightCuller::LIGHT_TEX_HEIGHT;
            m_lightDataTex[s].surface.depth = 1u;
            m_lightDataTex[s].surface.mipLevels = 1u;
            m_lightDataTex[s].surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
            m_lightDataTex[s].surface.aa = GX2_AA_MODE1X;
            m_lightDataTex[s].surface.use = GX2_SURFACE_USE_TEXTURE;
            m_lightDataTex[s].surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
            GX2CalcSurfaceSizeAndAlignment(&m_lightDataTex[s].surface);

            const uint32_t gridAlign = std::max<uint32_t>(m_clusterGridTex[s].surface.alignment, 256u);
            const uint32_t lightAlign = std::max<uint32_t>(m_lightDataTex[s].surface.alignment, 256u);
            m_clusterGridTexData[s] = MemoryManager::Instance().AllocAligned(
                gridAlign, m_clusterGridTex[s].surface.imageSize, MemoryTag::Texture, "ClusterGridTex");
            m_lightDataTexData[s] = MemoryManager::Instance().AllocAligned(
                lightAlign, m_lightDataTex[s].surface.imageSize, MemoryTag::Texture, "ClusterLightTex");

            if (!m_clusterGridTexData[s] || !m_lightDataTexData[s]) {
                allAllocOk = false;
                break;
            }

            std::memset(m_clusterGridTexData[s], 0xFF, m_clusterGridTex[s].surface.imageSize);
            std::memset(m_lightDataTexData[s], 0, m_lightDataTex[s].surface.imageSize);

            m_clusterGridTex[s].surface.image = m_clusterGridTexData[s];
            m_clusterGridTex[s].viewNumMips = 1u;
            m_clusterGridTex[s].viewNumSlices = 1u;
            m_clusterGridTex[s].compMap = 0x00010203u;
            GX2InitTextureRegs(&m_clusterGridTex[s]);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, m_clusterGridTexData[s], m_clusterGridTex[s].surface.imageSize);

            m_lightDataTex[s].surface.image = m_lightDataTexData[s];
            m_lightDataTex[s].viewNumMips = 1u;
            m_lightDataTex[s].viewNumSlices = 1u;
            m_lightDataTex[s].compMap = 0x00010203u;
            GX2InitTextureRegs(&m_lightDataTex[s]);
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, m_lightDataTexData[s], m_lightDataTex[s].surface.imageSize);
        }

        if (!allAllocOk) {
            for (uint32_t s = 0u; s < CLUSTER_TEX_SLOTS; ++s) {
                if (m_clusterGridTexData[s]) {
                    MemoryManager::Instance().FreeAligned(m_clusterGridTexData[s]);
                    m_clusterGridTexData[s] = nullptr;
                }
                if (m_lightDataTexData[s]) {
                    MemoryManager::Instance().FreeAligned(m_lightDataTexData[s]);
                    m_lightDataTexData[s] = nullptr;
                }
            }
        } else {
            m_clusterTexSlot = 0u;
            m_clusteredTexCreated = true;
        }
    }
    return m_clusteredPipe.loaded && m_clusteredTexCreated;
#else
    return true;
#endif
}

bool ForwardRendererGX2::IsClusteredPBRReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    return m_initialized && m_clusteredPipe.loaded && m_clusteredTexCreated;
#else
    return m_initialized;
#endif
}

void ForwardRendererGX2::RenderStaticMeshClustered(const StaticMesh& mesh,
                                                   const Matrix4x4& modelMatrix,
                                                   const MaterialPropertyBlock& material) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() || mesh.GetIndexCount() == 0u) {
        return;
    }
    if (!m_clusteredPipe.loaded || !m_clusteredTexCreated || !m_activeClusteredCuller) {
        RenderStaticMeshPBR(mesh, modelMatrix, material, 0u);
        return;
    }

    if (m_uploadedClusterPtr != m_activeClusteredCuller ||
        m_uploadedClusterGen != m_activeClusteredCuller->GetFrameGeneration()) {
        m_clusterTexSlot = (m_clusterTexSlot + 1u) % CLUSTER_TEX_SLOTS;
        GX2Texture& gridTex = m_clusterGridTex[m_clusterTexSlot];
        GX2Texture& lightTex = m_lightDataTex[m_clusterTexSlot];
        void* gridPtr = m_clusterGridTexData[m_clusterTexSlot];
        void* lightPtr = m_lightDataTexData[m_clusterTexSlot];

        const uint8_t* srcGrid = m_activeClusteredCuller->GetClusterGridTexels();
        uint8_t* dstGrid = static_cast<uint8_t*>(gridPtr);
        const uint32_t gridPitchBytes = std::max<uint32_t>(gridTex.surface.pitch, ClusteredLightCuller::GRID_TEX_WIDTH) * 4u;
        const uint32_t gridRowBytes = ClusteredLightCuller::GRID_TEX_WIDTH * 4u;
        for (uint32_t y = 0u; y < ClusteredLightCuller::GRID_TEX_HEIGHT; ++y) {
            std::memcpy(dstGrid + y * gridPitchBytes, srcGrid + y * gridRowBytes, gridRowBytes);
        }
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, gridPtr, gridTex.surface.imageSize);

        const uint8_t* srcLights = m_activeClusteredCuller->GetPackedLightDataTexels();
        uint8_t* dstLights = static_cast<uint8_t*>(lightPtr);
        const uint32_t lightPitchBytes = std::max<uint32_t>(lightTex.surface.pitch, ClusteredLightCuller::LIGHT_TEX_WIDTH) * 4u;
        const uint32_t lightRowBytes = ClusteredLightCuller::LIGHT_TEX_WIDTH * 4u;
        for (uint32_t y = 0u; y < ClusteredLightCuller::LIGHT_TEX_HEIGHT; ++y) {
            std::memcpy(dstLights + y * lightPitchBytes, srcLights + y * lightRowBytes, lightRowBytes);
        }
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, lightPtr, lightTex.surface.imageSize);
        m_uploadedClusterPtr = m_activeClusteredCuller;
        m_uploadedClusterGen = m_activeClusteredCuller->GetFrameGeneration();
    }

    if (m_boundShaderKind != BoundShaderKind::ClusteredPBR) {
        GX2SetFetchShader(&m_clusteredPipe.fs);
        GX2SetVertexShader(m_clusteredPipe.vs);
        GX2SetPixelShader(m_clusteredPipe.ps);
        m_boundShaderKind = BoundShaderKind::ClusteredPBR;
        m_boundPbrVariantIndex = 0xFFu;
    }

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[48]{};
    std::memcpy(&vsUniforms[0], mvp.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[32], m_viewMatrix.m, 16u * sizeof(float));
    GX2SetVertexUniformReg(0u, 48u, vsUniforms);

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const float nearZ = std::max(m_activeClusteredCuller->GetNearPlane(), 0.05f);
    const float farZ = std::max(m_activeClusteredCuller->GetFarPlane(), nearZ + 0.5f);
    const float logScale = static_cast<float>(ClusteredLightCuller::CLUSTER_Z) / std::log2(farZ / nearZ);

    const float* bMin = m_activeClusteredCuller->GetLightBoundsMin();
    const float* bExt = m_activeClusteredCuller->GetLightBoundsExtent();
    alignas(256) float psData[32]{
        m_camPos.x, m_camPos.y, m_camPos.z, 1.0f / nearZ,
        lights.dirLightDir[0], lights.dirLightDir[1], lights.dirLightDir[2], logScale,
        lights.dirLightColor[0], lights.dirLightColor[1], lights.dirLightColor[2],
            m_activeClusteredCuller->IsHeatmapMode() ? 1.0f : 0.0f,
        material.ubo.albedoTint[0], material.ubo.albedoTint[1], material.ubo.albedoTint[2], material.ubo.albedoTint[3],
        std::clamp(material.ubo.pbrParams[0], 0.06f, 0.99f),
            std::clamp(material.ubo.pbrParams[1], 0.0f, 1.0f),
            std::max(material.ubo.pbrParams[2], 1.0f),
            std::max(material.ubo.materialParams[3], 0.22f),
        material.ubo.emissive[0], material.ubo.emissive[1], material.ubo.emissive[2],
            ((material.ubo.pbrParams[3] > -0.5f) ? 1.0f : 0.0f) + (m_linearHdrOutput ? 2.0f : 0.0f),
        bMin[0], bMin[1], bMin[2], m_activeClusteredCuller->GetMaxLightRadius(),
        bExt[0], bExt[1], bExt[2], m_activeClusteredCuller->GetMaxLightIntensity()
    };
    GX2SetPixelUniformReg(0u, 32u, psData);

    const GX2Texture* tex = static_cast<const GX2Texture*>(material.diffuseTexture);
    const GX2Texture* activeTex = tex ? tex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
    if (activeTex && m_clusteredPipe.diffuseSlot >= 0) {
        BindMeshTextureAndSampler(activeTex, static_cast<uint32_t>(m_clusteredPipe.diffuseSlot));
    }
    if (m_clusteredPipe.skyboxSlot >= 0 && m_depthPointSamplerCreated) {
        const uint32_t s = static_cast<uint32_t>(m_clusteredPipe.skyboxSlot);
        GX2SetPixelTexture(&m_clusterGridTex[m_clusterTexSlot], s);
        GX2SetPixelSampler(&m_depthPointSampler, s);
    }
    if (m_clusteredPipe.shadowSlot >= 0 && m_depthPointSamplerCreated) {
        const uint32_t s = static_cast<uint32_t>(m_clusteredPipe.shadowSlot);
        GX2SetPixelTexture(&m_lightDataTex[m_clusterTexSlot], s);
        GX2SetPixelSampler(&m_depthPointSampler, s);
    }

    RHIPipelineCache::Instance().BindState(RHIPipelineState(
        material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL, material.blendMode, material.backfaceCull));

    const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 0u, mesh.GetHeader().vertexStride, 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(mesh.GetIBO()),
                    idxType, mesh.GetIndexCount(), 0u, 0u, 1u);
    m_drawCallsCount += 1u;
    m_trianglesCount += mesh.GetIndexCount() / 3u;
#else
    (void)mesh;
    (void)modelMatrix;
    (void)material;
#endif
}

void ForwardRendererGX2::RenderOcclusionProxyBox(const StaticMesh& unitCubeMesh, const Matrix4x4& modelMatrix) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !m_depthPreShaderLoaded || !m_depthPrePs || !unitCubeMesh.IsLoaded() ||
        !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() || unitCubeMesh.GetIndexCount() == 0u) {
        return;
    }
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, FALSE);
    GX2SetTargetChannelMasks(static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0),
                             static_cast<GX2ChannelMask>(0), static_cast<GX2ChannelMask>(0));
    GX2SetDepthOnlyControl(TRUE, FALSE, GX2_COMPARE_FUNC_LEQUAL);
    GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
    GX2SetFetchShader(&m_depthPreFs);
    GX2SetVertexShader(m_depthPreVs);
    GX2SetPixelShader(m_depthPrePs);
    m_boundShaderKind = BoundShaderKind::None;
    m_boundPbrVariantIndex = 0xFFu;

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float ubo[16];
    std::memcpy(ubo, mvp.m, sizeof(ubo));
    GX2SetVertexUniformReg(0u, 16u, ubo);

    const GX2IndexType idxType = (unitCubeMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(unitCubeMesh.GetVBO()), 0u, unitCubeMesh.GetHeader().vertexStride, 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(unitCubeMesh.GetIBO()),
                    idxType, unitCubeMesh.GetIndexCount(), 0u, 0u, 1u);

    GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA);
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
    RHIPipelineCache::Instance().Invalidate();
#else
    (void)unitCubeMesh;
    (void)modelMatrix;
#endif
}

void ForwardRendererGX2::RenderSoftParticleBatch(const StaticMesh& quadMesh,
                                                 const Graphics::SoftParticleInstance* instances,
                                                 uint32_t instanceCount,
                                                 GX2Texture* sceneDepthTex,
                                                 BlendMode blendMode,
                                                 float nearPlane,
                                                 float farPlane) {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !instances || instanceCount == 0u || !quadMesh.IsLoaded() ||
        !quadMesh.GetVBO() || !quadMesh.GetIBO() || quadMesh.GetIndexCount() == 0u) {
        return;
    }

    static_assert((MAX_PARTICLE_BATCH * sizeof(Graphics::SoftParticleInstance)) % 256u == 0u,
                  "SoftParticle ring slice must be 256-byte aligned");
    const uint32_t alignedCursor = (m_softParticleWriteCursor + 15u) & ~15u;
    const uint32_t avail = (alignedCursor < MAX_PARTICLE_BATCH)
        ? (MAX_PARTICLE_BATCH - alignedCursor) : 0u;
    const uint32_t hwCount = std::min(instanceCount, avail);
    if (m_softPartBatchPipe.loaded && m_softParticleRingBuffer && hwCount > 0u) {
        const uint32_t slot = m_softParticleFrameSlice * MAX_PARTICLE_BATCH + alignedCursor;
        const uint32_t byteOffset = slot * static_cast<uint32_t>(sizeof(Graphics::SoftParticleInstance));
        const uint32_t byteSize = hwCount * static_cast<uint32_t>(sizeof(Graphics::SoftParticleInstance));
        const uint32_t invalSize = (byteSize + 255u) & ~255u;
        uint8_t* dst = static_cast<uint8_t*>(m_softParticleRingBuffer) + byteOffset;
        std::memcpy(dst, instances, byteSize);
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, dst, invalSize);

        if (m_boundShaderKind != BoundShaderKind::SoftParticleBatch) {
            GX2SetFetchShader(&m_softPartBatchPipe.fs);
            GX2SetVertexShader(m_softPartBatchPipe.vs);
            GX2SetPixelShader(m_softPartBatchPipe.ps);
            m_boundShaderKind = BoundShaderKind::SoftParticleBatch;
            m_boundPbrVariantIndex = 0xFFu;
        }

        const bool hasStreak = (instances[0].stretchSoft[0] * instances[0].stretchSoft[0] +
                                instances[0].stretchSoft[1] * instances[0].stretchSoft[1] +
                                instances[0].stretchSoft[2] * instances[0].stretchSoft[2]) > 1e-4f;
        alignas(256) float vsData[24]{};
        std::memcpy(&vsData[0], m_vpMatrix.m, 16u * sizeof(float));
        vsData[16] = m_viewMatrix.m[0]; vsData[17] = m_viewMatrix.m[4]; vsData[18] = m_viewMatrix.m[8];  vsData[19] = 0.0f;
        vsData[20] = m_viewMatrix.m[1]; vsData[21] = m_viewMatrix.m[5]; vsData[22] = m_viewMatrix.m[9];  vsData[23] = 0.0f;
        GX2SetVertexUniformReg(0u, 24u, vsData);

        const float safeNear = std::max(0.05f, nearPlane);
        const float safeFar  = std::max(safeNear + 1.0f, farPlane);
        alignas(256) float psData[8] = {
            safeNear, safeFar, 1.0f / 1280.0f, 1.0f / 720.0f,
            (sceneDepthTex != nullptr) ? 1.0f : 0.0f, hasStreak ? 1.0f : 0.0f, 0.0f, 0.0f
        };
        GX2SetPixelUniformReg(0u, 8u, psData);

        GX2Texture* activeDepth = sceneDepthTex ? sceneDepthTex : (m_defaultWhiteTexCreated ? &m_defaultWhiteTex : nullptr);
        if (activeDepth && m_softPartBatchPipe.shadowSlot >= 0 && m_depthPointSamplerCreated) {
            const uint32_t s = static_cast<uint32_t>(m_softPartBatchPipe.shadowSlot);
            GX2SetPixelTexture(activeDepth, s);
            GX2SetPixelSampler(&m_depthPointSampler, s);
        }

        RHIPipelineCache::Instance().BindState(RHIPipelineState(true, false, RHI_COMPARE_LEQUAL, blendMode, false));
        const GX2IndexType idxType = (quadMesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
        GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(quadMesh.GetVBO()), 0u, quadMesh.GetHeader().vertexStride, 0u);
        GX2SetAttribBuffer(1u, byteSize, sizeof(Graphics::SoftParticleInstance), dst);
        GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(quadMesh.GetIBO()),
                        idxType, quadMesh.GetIndexCount(), 0u, 0u, hwCount);

        m_drawCallsCount += 1u;
        m_instancedDrawCalls += 1u;
        m_instancedCount += hwCount;
        m_trianglesCount += (quadMesh.GetIndexCount() / 3u) * hwCount;
        m_softParticleWriteCursor = alignedCursor + hwCount;
        return;
    }

    // Fallback seguro si el shader instanciado no está disponible
    const Point3D camRight{m_viewMatrix.m[0], m_viewMatrix.m[4], m_viewMatrix.m[8]};
    const Point3D camUp{m_viewMatrix.m[1], m_viewMatrix.m[5], m_viewMatrix.m[9]};
    const Point3D camFwd{-m_viewMatrix.m[2], -m_viewMatrix.m[6], -m_viewMatrix.m[10]};
    const bool additive = (blendMode == BlendMode::Additive);
    const uint32_t fallbackCount = std::min(instanceCount, 64u);
    for (uint32_t i = 0u; i < fallbackCount; ++i) {
        const auto& inst = instances[i];
        const float rad = std::max(0.01f, inst.posRadius[3]);
        Matrix4x4 m = Matrix4x4::Identity();
        m.m[0] = camRight.x * rad; m.m[1] = camRight.y * rad; m.m[2]  = camRight.z * rad;
        m.m[4] = camUp.x * rad;    m.m[5] = camUp.y * rad;    m.m[6]  = camUp.z * rad;
        m.m[8] = -camFwd.x * rad;  m.m[9] = -camFwd.y * rad;  m.m[10] = -camFwd.z * rad;
        m.m[12] = inst.posRadius[0]; m.m[13] = inst.posRadius[1]; m.m[14] = inst.posRadius[2];
        SoftParticleRenderParams sp{};
        sp.tint = Point3D{inst.colorAlpha[0], inst.colorAlpha[1], inst.colorAlpha[2]};
        sp.alpha = inst.colorAlpha[3];
        sp.nearPlane = nearPlane;
        sp.farPlane = farPlane;
        sp.softRange = std::fabs(inst.stretchSoft[3]);
        sp.additiveBlend = additive;
        sp.isSmoke = !additive;
        sp.useSoftFade = (sceneDepthTex != nullptr && sp.softRange > 0.01f);
        RenderSoftParticleQuad(quadMesh, m, sp, sceneDepthTex, nullptr);
    }
#else
    (void)quadMesh; (void)instances; (void)instanceCount; (void)sceneDepthTex;
    (void)blendMode; (void)nearPlane; (void)farPlane;
#endif
}

} // namespace Neleo
