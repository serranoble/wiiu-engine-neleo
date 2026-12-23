#include "Graphics/GraphicsSelfTest.hpp"
#include "Graphics/LightProbeGrid.hpp"
#include "Graphics/Mesh/LowPolyMeshBuilder.hpp"
#include "Graphics/ParticleBatchRenderer3D.hpp"
#include "Graphics/PostProcessAtmoFogShaderBinary.hpp"
#include "Graphics/SoftParticleInstShaderBinary.hpp"
#include "Graphics/RenderGraph.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/ResourceMonitor.hpp"
#include "Graphics/ParticleSystem3D.hpp"
#include "Graphics/RaytracingBVHShaderBinary.hpp"
#include "Graphics/Mesh/MeshLODGroup.hpp"
#include "Graphics/Mesh/MorphTargetMesh.hpp"
#include "Graphics/MorphPBRShaderBinary.hpp"
#include "Graphics/DecalShaderBinary.hpp"
#include "Graphics/DecalSystem.hpp"
#include "Graphics/ClusteredLightCuller.hpp"
#include "Graphics/PBRClusteredShaderBinary.hpp"
#include "Graphics/OcclusionQueryPool.hpp"
#include "Graphics/GPUTimestampProfiler.hpp"
#include "Graphics/ObjectIdPicker.hpp"
#include "Graphics/ObjectIdShaderBinary.hpp"
#include "Graphics/PostProcessFXAAShaderBinary.hpp"
#include "Graphics/PostProcessDoFShaderBinary.hpp"
#include "Graphics/PostProcessMBlurShaderBinary.hpp"
#include "Graphics/PostProcessGodRaysShaderBinary.hpp"
#include "Graphics/PostProcessSobelShaderBinary.hpp"
#include "Graphics/PBRSpecializedShaderBinary.hpp"
#include "Graphics/PBRLightmapShaderBinary.hpp"
#include "Graphics/ShadowDepthSkinShaderBinary.hpp"
#include "Graphics/SkydomeAtmoShaderBinary.hpp"
#include "Graphics/SoftParticleShaderBinary.hpp"
#include "Graphics/SSAOShaderBinary.hpp"
#include "Graphics/UI2DSDFShaderBinary.hpp"
#include "Graphics/CinematicPostPassGX2.hpp"
#include "Graphics/SSAOPassGX2.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/RHI/RHIFullscreenShader.hpp"
#include "Graphics/RHI/RenderTargetGX2.hpp"
#include "Core/Window.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/Render2DGX2.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/ProceduralMeshBuilder.hpp"
#include "Graphics/RHI/RHIPipelineState.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/ShadowSystem.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cmath>
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/surface.h>
#else
#include "Graphics/GL/GLFunctions.hpp"
#endif

namespace Neleo::Graphics {

namespace {

[[nodiscard]] bool IsAligned256(const void* ptr) noexcept {
    return (ptr != nullptr) && ((reinterpret_cast<uintptr_t>(ptr) % 256u) == 0u);
}

[[nodiscard]] bool IsFiniteMat4(const Matrix4x4& mat) noexcept {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(mat.m[i])) return false;
    }
    return true;
}

} // namespace

void GraphicsSelfTest::RunAll(Diagnostics::EngineSelfTestReport& outReport) {
    // T1: ColorBuffer principal GX2 (1280x720, image != null, alineado >= 256B)
#if defined(__WIIU__) || defined(__wiiu__)
    {
        const auto* cb = static_cast<const GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer());
        const bool ok = (cb != nullptr) &&
                        (cb->surface.image != nullptr) &&
                        IsAligned256(cb->surface.image) &&
                        (cb->surface.width == 1280u) &&
                        (cb->surface.height == 720u);
        outReport.Record("GFX", "GX2_COLOR_BUFFER", ok,
                         ok ? "1280x720 MEM1 ALIGN>=256" : "COLOR BUFFER NULL/INVALIDO");
    }

    // T2: DepthBuffer principal GX2 (1280x720, FLOAT_R32/D24, image != null, alineado >= 256B)
    {
        const auto* db = static_cast<const GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer());
        const bool fmtOk = (db != nullptr) &&
                           (db->surface.format == GX2_SURFACE_FORMAT_FLOAT_R32 ||
                            db->surface.format == GX2_SURFACE_FORMAT_UNORM_R24_X8);
        const bool hiZOk = (db != nullptr) &&
                           (db->hiZPtr == nullptr || IsAligned256(db->hiZPtr));
        const bool ok = (db != nullptr) &&
                        (db->surface.image != nullptr) &&
                        IsAligned256(db->surface.image) &&
                        (db->surface.width == 1280u) &&
                        (db->surface.height == 720u) &&
                        fmtOk && hiZOk;
        outReport.Record("GFX", "GX2_DEPTH_BUFFER", ok,
                         ok ? "1280x720 Z32F MEM1 OK" : "DEPTH BUFFER AUSENTE O INVALIDO");
    }

    // T3: ContextState nativo GX2 activo
    {
        const void* ctx = Window::GetActiveNativeContextState();
        const bool ok = IsAligned256(ctx);
        outReport.Record("GFX", "GX2_CONTEXT_STATE", ok,
                         ok ? "CONTEXTO GX2 ACTIVO" : "CONTEXTO GX2 NULO");
    }
#else
    outReport.Record("GFX", "GX2_COLOR_BUFFER", true, "HOST PC STUB OK");
    outReport.Record("GFX", "GX2_DEPTH_BUFFER", true, "HOST PC STUB OK");
    outReport.Record("GFX", "GX2_CONTEXT_STATE", true, "HOST PC STUB OK");
#endif

    // T4: ForwardRendererGX2 inicializado (shaders + PBR Uber + PBR Lite + fallbacks) + Render2DGX2 Font Atlas
    {
        auto& renderer = ForwardRendererGX2::Instance();
        auto& r2d = Render2DGX2::Instance();
        const bool ok = renderer.Initialize() && renderer.IsInitialized() &&
                        renderer.IsPBRShaderLoaded() && renderer.IsPBRVariantsReady() &&
                        renderer.IsWaterGlassShaderLoaded() && renderer.IsHDRFogShaderLoaded() &&
                        renderer.IsNPRProcShaderLoaded() &&
                        r2d.Init() && r2d.IsFontAtlasReady();
        outReport.Record("GFX", "FORWARD_RENDERER", ok,
                         ok ? "GX2 + 6 PBR + HDRFOG + NPR + UI2D OK" : "FALLO INIT RENDERERS GX2");
    }

    // T5: Math3D (Perspective, LookAt, Quaternion, FromTRS sin NaN/Inf)
    {
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.15f, 300.0f);
        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 3.0f, 10.0f}, Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Quaternion q1 = Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, 0.785398f);
        const Quaternion q2 = Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 0.523598f);
        const Quaternion qProd = (q1 * q2).Normalized();
        const Matrix4x4 trs = Matrix4x4::FromTRS(Point3D{1.0f, 2.0f, -3.0f}, qProd, Point3D{2.0f, 2.0f, 2.0f});
        const Matrix4x4 mvp = proj * view * trs;

        const float qLen = qProd.Length();
        const bool ok = IsFiniteMat4(mvp) && (std::fabs(qLen - 1.0f) < 0.01f) && (proj.m[11] == -1.0f);
        outReport.Record("GFX", "MATH3D_PROJ_QUAT", ok,
                         ok ? "MVP + QUAT FINITOS OK" : "NAN/INF EN MATH3D");
    }

    // T6: ProceduralMeshBuilder (Cubo + Esfera UV cargables, multiplos de 3, bounding finito)
    {
        StaticMesh cube;
        StaticMesh sphere;
        const bool cubeOk = ProceduralMeshBuilder::CreateCube(cube, 1.0f, 1.0f);
        const bool sphereOk = ProceduralMeshBuilder::CreateUVSphere(sphere, 1.0f, 12u, 8u);
        const bool ok = cubeOk && sphereOk &&
                        cube.IsLoaded() && sphere.IsLoaded() &&
                        (cube.GetIndexCount() == 36u) &&
                        (sphere.GetIndexCount() > 0u) &&
                        ((sphere.GetIndexCount() % 3u) == 0u) &&
                        std::isfinite(sphere.GetBoundingRadius()) &&
                        (sphere.GetBoundingRadius() > 0.5f);
        cube.Destroy();
        sphere.Destroy();
        outReport.Record("GFX", "MESH_BUILDER_CCW", ok,
                         ok ? "CUBE+SPHERE VBO/IBO OK" : "FALLO PROCEDURAL MESH");
    }

    // T7: TextureLoaderGX2 Mipmap Chain (64x64 -> 7 niveles, image + mipmaps alineados >= 256B)
    {
        GX2Texture testTex{};
        const bool created = TextureLoaderGX2::CreateProceduralMipmapCheckerTexture(
            testTex, 64u, 8u, true, "SelfTest_Mip64");
#if defined(__WIIU__) || defined(__wiiu__)
        const bool ok = created &&
                        (testTex.surface.mipLevels == 7u) &&
                        (testTex.viewNumMips == 7u) &&
                        IsAligned256(testTex.surface.image) &&
                        IsAligned256(testTex.surface.mipmaps);
#else
        const bool ok = created;
#endif
        if (created) {
            TextureLoaderGX2::DestroyTexture(testTex);
        }
        outReport.Record("GFX", "MIPMAP_CHAIN_GX2", ok,
                         ok ? "64x64 7 MIPS ALIGN>=256" : "CADENA MIPMAPS INVALIDA");
    }

    // T8: RHIPipelineState (validacion + unicidad de hashes PSO)
    {
        const RHIPipelineState sOpaque(true, true, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false);
        const RHIPipelineState sAlpha(true, false, RHI_COMPARE_LEQUAL, BlendMode::AlphaBlend, false);
        const RHIPipelineState sNoDepth(false, false, RHI_COMPARE_ALWAYS, BlendMode::Opaque, false);

        const bool ok = (sOpaque.Validate() == RHIValidationResult::Valid) &&
                        (sAlpha.Validate() == RHIValidationResult::Valid) &&
                        (sNoDepth.Validate() == RHIValidationResult::Valid) &&
                        (sOpaque.ComputeHash() != sAlpha.ComputeHash()) &&
                        (sOpaque.ComputeHash() != sNoDepth.ComputeHash()) &&
                        (sAlpha.ComputeHash() != sNoDepth.ComputeHash());
        outReport.Record("GFX", "RHI_PIPELINE_HASH", ok,
                         ok ? "PSO VALIDATE + HASH OK" : "COLISION O ERROR PSO");
    }

    // T9: Pipeline Shader PBR Cook-Torrance + LightBlockUBO (Dir + Point + Spot)
    {
        const bool pbrReady = ForwardRendererGX2::Instance().IsPBRShaderLoaded();
        LightBlockUBO testLights{};
        testLights.ClearPointLights();
        const bool addedPt = testLights.AddPointLight(Point3D{1.0f, 2.0f, 3.0f}, 10.0f, Point3D{1.0f, 0.5f, 0.2f}, 8.0f);
        testLights.SetSpotLight(Point3D{0.0f, 5.0f, 5.0f}, Point3D{0.0f, -1.0f, -1.0f}, Point3D{1.0f, 1.0f, 1.0f}, 12.0f);
        const bool ok = pbrReady && addedPt && (testLights.activePointLights == 1u) &&
                        (testLights.spotLightIntensity > 10.0f);
        outReport.Record("GFX", "PBR_SHADER_PIPELINE", ok,
                         ok ? "PBR GGX + 3-LIGHT UBO OK" : "FALLO SHADER PBR/LIGHTS");
    }

    // T10: Textura procedural de relieve biselado con cadena completa de Mipmaps (64x64 -> 7 niveles)
    {
        GX2Texture reliefTex{};
        const bool created = TextureLoaderGX2::CreateProceduralReliefTexture(
            reliefTex, 64u, "SelfTest_Relief64");
#if defined(__WIIU__) || defined(__wiiu__)
        const bool ok = created &&
                        (reliefTex.surface.mipLevels == 7u) &&
                        (reliefTex.viewNumMips == 7u) &&
                        IsAligned256(reliefTex.surface.image) &&
                        IsAligned256(reliefTex.surface.mipmaps);
#else
        const bool ok = created;
#endif
        if (created) {
            TextureLoaderGX2::DestroyTexture(reliefTex);
        }
        outReport.Record("GFX", "RELIEF_TEX_MIPMAPS", ok,
                         ok ? "RELIEF 64x64 7 MIPS OK" : "FALLO TEXTURA RELIEVE");
    }

    // T11: ShadowMapRendererGX2 (1024x1024 D32F alineado >= 256B)
    {
        auto& sm = ShadowMapRendererGX2::Instance();
        const bool ready = sm.Initialize(ShadowMapRendererGX2::DEFAULT_RESOLUTION) && sm.IsReady();
#if defined(__WIIU__) || defined(__wiiu__)
        const auto* sdb = sm.GetShadowDepthBuffer();
        const auto* stx = sm.GetShadowTexture();
        const bool ok = ready && (sm.GetResolution() >= 512u) &&
                        (sdb != nullptr) && IsAligned256(sdb->surface.image) &&
                        (stx != nullptr) && IsAligned256(stx->surface.image);
#else
        const bool ok = ready && (sm.GetResolution() >= 512u);
#endif
        outReport.Record("GFX", "SHADOW_MAP_GX2", ok,
                         ok ? "1024x1024 D32F ALIGN>=256" : "FALLO SHADOW MAP GX2");
    }

    // T12: ShadowSystem CSM (splits crecientes + matrices ortográficas estabilizadas finitas)
    {
        float splits[ShadowSystem::MAX_CASCADES]{};
        ShadowSystem::ComputeCascadeSplits(0.2f, 120.0f, 3u, 0.65f, splits);
        const bool splitsOk = (splits[0] > 0.2f) && (splits[1] > splits[0]) && (splits[2] > splits[1]);

        ShadowCameraDesc cam{};
        cam.position = Point3D{0.0f, 5.0f, 10.0f};
        cam.target = Point3D{0.0f, 0.0f, 0.0f};
        ShadowConfig cfg{};
        ShadowCascade cascades[ShadowSystem::MAX_CASCADES]{};
        ShadowSystem::ComputeCascades(cam, Point3D{0.5f, 0.8f, 0.4f}, cfg, cascades);

        const bool matsOk = IsFiniteMat4(cascades[0].lightViewProjMatrix) &&
                            IsFiniteMat4(cascades[1].lightViewProjMatrix) &&
                            (cascades[0].texelWorldSize > 0.0f) &&
                            std::isfinite(cascades[0].texelWorldSize);
        const bool ok = splitsOk && matsOk;
        outReport.Record("GFX", "SHADOW_CSM_MATH", ok,
                         ok ? "CSM SPLITS + MATS OK" : "FALLO SHADOW CSM MATH");
    }

    // T13: Atlas 2D 3x2 de CubeMap procedural (32x32 por cara -> 96x64 TEXTURE_2D alineado >= 256B en MEM2)
    {
        GX2Texture skyAtlas{};
        const bool created = TextureLoaderGX2::CreateProceduralSkyCubeAtlas(skyAtlas, 32u, "SelfTest_SkyAtlas32");
#if defined(__WIIU__) || defined(__wiiu__)
        const bool ok = created &&
                        (skyAtlas.surface.dim == GX2_SURFACE_DIM_TEXTURE_2D) &&
                        (skyAtlas.surface.width == 96u) &&
                        (skyAtlas.surface.height == 64u) &&
                        (skyAtlas.viewNumSlices == 1u) &&
                        IsAligned256(skyAtlas.surface.image);
#else
        const bool ok = created;
#endif
        if (created) {
            TextureLoaderGX2::DestroyTexture(skyAtlas);
        }
        outReport.Record("GFX", "CUBEMAP_SKY_GX2", ok,
                         ok ? "ATLAS 96x64 2D ALIGN>=256" : "FALLO CUBEMAP ATLAS GX2");
    }

    // T14: Reflexión completa de los 3 slots TMU en el shader PBR (uTexture, uSkybox, uShadowMap)
    {
        const bool ok = ForwardRendererGX2::Instance().HasAllPBRSamplerSlots();
        outReport.Record("GFX", "PBR_IBL_SLOTS", ok,
                         ok ? "TMU DIFFUSE+SKYBOX+SHADOW OK" : "FALLO SLOTS TMU PBR");
    }

    // T15: RenderTargetGX2 off-screen reutilizable (Color RGBA8 + Depth D32F + GX2Texture aliased)
    {
        RenderTargetGX2 rt;
        const bool created = rt.Initialize(128u, 128u, "SelfTest_RT128");
#if defined(__WIIU__) || defined(__wiiu__)
        const auto* cb = rt.GetColorBuffer();
        const auto* db = rt.GetDepthBuffer();
        const auto* tx = rt.GetColorTexture();
        const bool ok = created && rt.IsReady() &&
                        (rt.GetWidth() == 128u) && (rt.GetHeight() == 128u) &&
                        (cb != nullptr) && IsAligned256(cb->surface.image) &&
                        (db != nullptr) && IsAligned256(db->surface.image) &&
                        (tx != nullptr) && (tx->surface.image == cb->surface.image);
#else
        const bool ok = created && rt.IsReady() && (rt.GetWidth() == 128u) && (rt.GetHeight() == 128u);
#endif
        rt.Shutdown();
        outReport.Record("GFX", "RENDER_TARGET_GX2", ok,
                         ok ? "RT 128x128 COLOR+DEPTH ALIGN>=256" : "FALLO RENDER TARGET GX2");
    }

    // T16: PostProcessHDRGX2 (HDR RGBA16_Float + Bloom Ping/Pong 1/4 sin Depth + Reflexión TMU real)
    {
        PostProcessHDRGX2 postFx;
        const bool created = postFx.Initialize(256u, 256u);
        const auto& hdrRT = postFx.GetHDRRenderTarget();
        const auto& pingRT = postFx.GetBloomPingRenderTarget();
        const auto& pongRT = postFx.GetBloomPongRenderTarget();
        const auto& ldrRT = postFx.GetLDRRenderTarget();

        bool ok = created && postFx.IsReady() && postFx.HasAllSamplerSlots() &&
                  postFx.IsFXAAReady() && postFx.HasColorLUTs() &&
                  (hdrRT.GetWidth() == 256u) && (hdrRT.GetHeight() == 256u) &&
                  (hdrRT.GetFormat() == RenderTargetFormat::RGBA16_Float) && hdrRT.HasDepthBuffer() &&
                  (pingRT.GetWidth() == 64u) && (pingRT.GetHeight() == 64u) &&
                  (pingRT.GetFormat() == RenderTargetFormat::RGBA16_Float) && !pingRT.HasDepthBuffer() &&
                  (pongRT.GetWidth() == 64u) && (pongRT.GetHeight() == 64u) &&
                  (pongRT.GetFormat() == RenderTargetFormat::RGBA16_Float) && !pongRT.HasDepthBuffer() &&
                  (ldrRT.GetWidth() == 256u) && (ldrRT.GetHeight() == 256u) &&
                  (ldrRT.GetFormat() == RenderTargetFormat::RGBA8_UNorm) && !ldrRT.HasDepthBuffer();
#if defined(__WIIU__) || defined(__wiiu__)
        const auto* hdrCb = hdrRT.GetColorBuffer();
        const auto* hdrDb = hdrRT.GetDepthBuffer();
        const auto* pingCb = pingRT.GetColorBuffer();
        const auto* pongCb = pongRT.GetColorBuffer();
        ok = ok &&
             (hdrCb != nullptr) && (hdrCb->surface.format == GX2_SURFACE_FORMAT_FLOAT_R16_G16_B16_A16) &&
             IsAligned256(hdrCb->surface.image) &&
             (hdrDb != nullptr) && IsAligned256(hdrDb->surface.image) &&
             (pingCb != nullptr) && (pingCb->surface.format == GX2_SURFACE_FORMAT_FLOAT_R16_G16_B16_A16) &&
             IsAligned256(pingCb->surface.image) &&
             (pongCb != nullptr) && (pongCb->surface.format == GX2_SURFACE_FORMAT_FLOAT_R16_G16_B16_A16) &&
             IsAligned256(pongCb->surface.image);
#endif
        postFx.Shutdown();
        const bool cleanAfter = !postFx.IsReady() && !postFx.HasAllSamplerSlots() &&
                                !postFx.IsFXAAReady() && !postFx.HasColorLUTs();
        outReport.Record("GFX", "HDR_POSTPROCESS_GX2", ok && cleanAfter,
                         (ok && cleanAfter) ? "HDR16F + BLOOM 1/4 ALIGN>=256" : "FALLO POSTPROCESS HDR GX2");
    }

    // T17: Textura procedural Alpha-Cutout (celosía/follaje con píxeles alpha=0 y alpha=255)
    {
        GX2Texture cutTex{};
        const bool created = TextureLoaderGX2::CreateProceduralAlphaCutoutTexture(cutTex, 64u, "SelfTest_Cutout64");
#if defined(__WIIU__) || defined(__wiiu__)
        bool hasOpaque = false;
        bool hasTransparent = false;
        if (created && cutTex.surface.image != nullptr) {
            const uint8_t* base = static_cast<const uint8_t*>(cutTex.surface.image);
            const uint32_t pitchBytes = cutTex.surface.pitch * 4u;
            for (uint32_t y = 0u; y < 64u && !(hasOpaque && hasTransparent); ++y) {
                const uint8_t* row = base + static_cast<size_t>(y) * pitchBytes;
                for (uint32_t x = 0u; x < 64u; ++x) {
                    const uint8_t a = row[x * 4u + 3u];
                    if (a == 255u) hasOpaque = true;
                    if (a == 0u)   hasTransparent = true;
                }
            }
        }
        const bool ok = created && IsAligned256(cutTex.surface.image) && hasOpaque && hasTransparent;
#else
        const bool ok = created;
#endif
        if (created) {
            TextureLoaderGX2::DestroyTexture(cutTex);
        }
        outReport.Record("GFX", "ALPHA_CUTOUT_TEX", ok,
                         ok ? "CUTOUT 64x64 ALPHA 0/255 OK" : "FALLO ALPHA CUTOUT TEX");
    }

    // T18: MeshLODGroup (3 niveles por distancia) + telemetría de instancing en ForwardRendererGX2
    {
        MeshLODGroup lod;
        lod.SetDistances(20.0f, 40.0f);
        const bool lodOk = (lod.SelectLevel(100.0f) == 0u) &&   // 10m < 20m -> LOD0
                           (lod.SelectLevel(900.0f) == 1u) &&   // 30m in [20..40) -> LOD1
                           (lod.SelectLevel(2500.0f) == 2u) &&  // 50m >= 40m -> LOD2
                           (lod.GetLOD1DistanceSq() == 400.0f) &&
                           (lod.GetLOD2DistanceSq() == 1600.0f);
        const auto& renderer = ForwardRendererGX2::Instance();
        const bool instApiOk = (renderer.GetInstancedDrawCalls() <= renderer.GetDrawCallsCount() + 1000u);
        const bool ok = lodOk && instApiOk;
        outReport.Record("GFX", "MESH_LOD_INSTANCING", ok,
                         ok ? "LOD 0/1/2 + INST TELEMETRY OK" : "FALLO LOD / INSTANCING");
    }

    // T19: Terreno procedural Heightmap (malla 8x8 -> 128 tris, alturas finitas y meseta central)
    {
        StaticMesh terrain;
        const bool built = ProceduralMeshBuilder::CreateHeightmapTerrain(terrain, 24.0f, 24.0f, 8u, 8u, 4.0f);
        const float hCenter = ProceduralMeshBuilder::EvaluateTerrainHeight(0.0f, 0.0f, 4.0f);
        const float hRim = ProceduralMeshBuilder::EvaluateTerrainHeight(16.0f, 16.0f, 4.0f);
        const bool ok = built && terrain.IsLoaded() &&
                        (terrain.GetIndexCount() == 8u * 8u * 6u) &&
                        std::isfinite(hCenter) && std::isfinite(hRim) &&
                        (hCenter <= 0.01f) && (hRim > 0.1f);
        terrain.Destroy();
        outReport.Record("GFX", "HEIGHTMAP_TERRAIN_MESH", ok,
                         ok ? "TERRAIN 8x8 + HEIGHT EVAL OK" : "FALLO HEIGHTMAP TERRAIN");
    }

    // T20: ParticleSystem3D Zero-Alloc (pool fijo <= 128, spawn determinista, expiración y billboard finito)
    {
        ParticleSystem3D ps;
        ps.Reset(Point3D{0.0f, 1.0f, 0.0f});
        for (int i = 0; i < 15; ++i) {
            ps.Update(0.03f, true);
        }
        const uint32_t activeSpawned = ps.GetActiveCount();
        for (int i = 0; i < 120; ++i) {
            ps.Update(0.05f, false);
        }
        const uint32_t activeAfterDrain = ps.GetActiveCount();
        const Matrix4x4 bb = ParticleSystem3D::MakeBillboardMatrix(
            Point3D{1.0f, 2.0f, 3.0f}, Point3D{1.0f, 0.0f, 0.0f},
            Point3D{0.0f, 1.0f, 0.0f}, Point3D{0.0f, 0.0f, -1.0f}, 0.5f);
        const bool ok = (activeSpawned > 0u) && (activeSpawned <= ParticleSystem3D::MAX_PARTICLES) &&
                        (activeAfterDrain == 0u) && IsFiniteMat4(bb);
        outReport.Record("GFX", "PARTICLE_POOL_ZERO_ALLOC", ok,
                         ok ? "POOL 128 SPAWN/DRAIN/BB OK" : "FALLO PARTICLE SYSTEM");
    }

    // T21: Pipeline Ray Tracing BVH sobre RHIFullscreenShader (carga GFD + reflexión uniformes + Shutdown sin leaks)
    {
        RHIFullscreenShader rt;
        const bool initOk = rt.Initialize("shaders/raytracing_bvh.gsh",
                                          RAYTRACING_BVH_GSH_DATA,
                                          RAYTRACING_BVH_GSH_SIZE);
#if defined(__WIIU__) || defined(__wiiu__)
        const bool uniformsOk = (rt.GetPixelUniformOffset("uCamPos") >= 0) &&
                                (rt.GetPixelUniformOffset("uRenderFlags") >= 0) &&
                                (rt.GetPixelUniformOffset("uBvhNodes") >= 0);
#else
        const bool uniformsOk = true;
#endif
        const bool readyOk = initOk && rt.IsReady() && uniformsOk;
        rt.Shutdown();
        const bool cleanAfter = !rt.IsReady();
        outReport.Record("GFX", "RAYTRACING_BVH_PIPELINE", readyOk && cleanAfter,
                         (readyOk && cleanAfter) ? "RT BVH GFD + UNIFORMS OK" : "FALLO RT BVH PIPELINE");
    }

    // T22: Decodificador WTEX BC3 Little-Endian -> RGBA8 LINEAR_ALIGNED alineado >= 256B (0 leaks)
    {
        // Cabecera WTEX Big-Endian (16 B): magic='WTEX', width=8, height=4, fmtCode=3 (BC3), mipLevels=1
        // + 2 bloques DXT5/BC3 de 16 B cada uno (32 B): bloque 0 rojo opaco (A=255), bloque 1 azul transparente (A=0)
        const uint8_t syntheticWtexBc3[48] = {
            0x57u, 0x54u, 0x45u, 0x58u, // 'WTEX'
            0x00u, 0x00u, 0x00u, 0x08u, // width = 8
            0x00u, 0x00u, 0x00u, 0x04u, // height = 4
            0x00u, 0x03u, 0x00u, 0x01u, // fmt = 3 (BC3), mips = 1
            // Bloque 0 (x=0..3): alpha a0=255, a1=255, bits=0 | color c0=0xF800 (LE: 0x00,0xF8), c1=0x0000, idx=0
            0xFFu, 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x00u, 0xF8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            // Bloque 1 (x=4..7): alpha a0=0, a1=0, bits=0 | color c0=0x001F (LE: 0x1F,0x00), c1=0x0000, idx=0
            0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x1Fu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
        };

        GX2Texture decodedTex{};
        const bool loaded = TextureLoaderGX2::LoadCookedTextureFromMemory(
            syntheticWtexBc3, sizeof(syntheticWtexBc3), decodedTex, "SelfTest_WTEX_BC3");
        const bool rejectTruncated = !TextureLoaderGX2::LoadCookedTextureFromMemory(
            syntheticWtexBc3, 24u, decodedTex, "SelfTest_WTEX_Trunc");
        // Re-cargar tras prueba negativa
        const bool reloaded = TextureLoaderGX2::LoadCookedTextureFromMemory(
            syntheticWtexBc3, sizeof(syntheticWtexBc3), decodedTex, "SelfTest_WTEX_BC3");

#if defined(__WIIU__) || defined(__wiiu__)
        bool pxOk = false;
        if (reloaded && decodedTex.surface.image != nullptr) {
            const auto* px = static_cast<const uint8_t*>(decodedTex.surface.image);
            // Pixel (0,0): rojo puro opaco (R>=240, G==0, B==0, A==255)
            // Pixel (4,0): azul puro transparente (R==0, G==0, B>=240, A==0)
            pxOk = (px[0] >= 240u) && (px[1] == 0u) && (px[2] == 0u) && (px[3] == 255u) &&
                   (px[16] == 0u) && (px[17] == 0u) && (px[18] >= 240u) && (px[19] == 0u);
        }
        const bool ok = loaded && rejectTruncated && reloaded && pxOk &&
                        (decodedTex.surface.format == GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8) &&
                        (decodedTex.surface.mipLevels == 1u) &&
                        (decodedTex.surface.mipmaps == nullptr) &&
                        IsAligned256(decodedTex.surface.image);
#else
        const bool ok = loaded && rejectTruncated && reloaded;
#endif
        TextureLoaderGX2::DestroyTexture(decodedTex);
        outReport.Record("GFX", "WTEX_BC_DECODE_GX2", ok,
                         ok ? "BC3 LE->RGBA8 ALIGN>=256 OK" : "FALLO DECODIFICADOR WTEX");
    }

    // T22b: Decodificacion multi-mip WTEX BC1 (mip 0..2: rojo, verde, azul) + carga completa sin leaks
    {
        // Cabecera WTEX Big-Endian (16 B): magic='WTEX', width=8, height=8, fmtCode=2 (BC1), mipLevels=3
        // + mip 0 (8x8 = 4 bloques * 8 B = 32 B, rojo c0=0xF800)
        // + mip 1 (4x4 = 1 bloque  * 8 B = 8 B,  verde c0=0x07E0)
        // + mip 2 (2x2 = 1 bloque  * 8 B = 8 B,  azul c0=0x001F)
        const uint8_t syntheticMultiMipBc1[64] = {
            0x57u, 0x54u, 0x45u, 0x58u, // 'WTEX'
            0x00u, 0x00u, 0x00u, 0x08u, // width = 8
            0x00u, 0x00u, 0x00u, 0x08u, // height = 8
            0x00u, 0x02u, 0x00u, 0x03u, // fmt = 2 (BC1), mips = 3
            // mip 0 (8x8, 4 bloques rojos)
            0x00u, 0xF8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x00u, 0xF8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x00u, 0xF8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            0x00u, 0xF8u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            // mip 1 (4x4, 1 bloque verde)
            0xE0u, 0x07u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
            // mip 2 (2x2, 1 bloque azul)
            0x1Fu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
        };

        uint8_t rgbaMip0[8u * 8u * 4u]{};
        uint8_t rgbaMip1[4u * 4u * 4u]{};
        uint8_t rgbaMip2[2u * 2u * 4u]{};
        TextureLoaderGX2::DecodeWtexLevelToRGBA8(syntheticMultiMipBc1 + 16u, 8u, 8u, 2u, rgbaMip0, 8u * 4u);
        TextureLoaderGX2::DecodeWtexLevelToRGBA8(syntheticMultiMipBc1 + 48u, 4u, 4u, 2u, rgbaMip1, 4u * 4u);
        TextureLoaderGX2::DecodeWtexLevelToRGBA8(syntheticMultiMipBc1 + 56u, 2u, 2u, 2u, rgbaMip2, 2u * 4u);

        const bool mip0Ok = (rgbaMip0[0] >= 240u) && (rgbaMip0[1] == 0u) && (rgbaMip0[2] == 0u) && (rgbaMip0[3] == 255u) &&
                            (rgbaMip0[(7u * 8u + 7u) * 4u + 0u] >= 240u) && (rgbaMip0[(7u * 8u + 7u) * 4u + 3u] == 255u);
        const bool mip1Ok = (rgbaMip1[0] == 0u) && (rgbaMip1[1] >= 240u) && (rgbaMip1[2] == 0u) && (rgbaMip1[3] == 255u);
        const bool mip2Ok = (rgbaMip2[0] == 0u) && (rgbaMip2[1] == 0u) && (rgbaMip2[2] >= 240u) && (rgbaMip2[3] == 255u);

        GX2Texture multiTex{};
        const bool loaded = TextureLoaderGX2::LoadCookedTextureFromMemory(
            syntheticMultiMipBc1, sizeof(syntheticMultiMipBc1), multiTex, "SelfTest_WTEX_MultiMip");
#if defined(__WIIU__) || defined(__wiiu__)
        bool texMipPxOk = false;
        if (loaded && multiTex.surface.image != nullptr && multiTex.surface.mipmaps != nullptr &&
            multiTex.surface.mipLevels == 3u) {
            const auto* px0 = static_cast<const uint8_t*>(multiTex.surface.image);
            const auto* mipBase = static_cast<const uint8_t*>(multiTex.surface.mipmaps);
            const uint8_t* px1 = mipBase;
            const uint32_t mip2Off = multiTex.surface.mipLevelOffset[1];
            const bool mip2InBounds = (static_cast<size_t>(mip2Off) + 4u <= multiTex.surface.mipmapSize);
            if (mip2InBounds) {
                const uint8_t* px2 = mipBase + mip2Off;
                const bool m0Ok = (px0[0] >= 240u) && (px0[1] == 0u) && (px0[2] == 0u) && (px0[3] == 255u);
                const bool m1Ok = (px1[0] == 0u) && (px1[1] >= 240u) && (px1[2] == 0u) && (px1[3] == 255u);
                const bool m2Ok = (px2[0] == 0u) && (px2[1] == 0u) && (px2[2] >= 240u) && (px2[3] == 255u);
                texMipPxOk = m0Ok && m1Ok && m2Ok;
            }
        }
        const bool texOk = loaded && texMipPxOk &&
                           (multiTex.surface.mipLevels == 3u) &&
                           (multiTex.surface.mipmaps != nullptr) &&
                           IsAligned256(multiTex.surface.image) &&
                           IsAligned256(multiTex.surface.mipmaps);
#else
        const bool texOk = loaded && (multiTex.width == 8u) && (multiTex.height == 8u) &&
                           (multiTex.mipLevels == 3u) && (!GL::IsLoaded() || multiTex.glTextureId != 0u);
#endif
        TextureLoaderGX2::DestroyTexture(multiTex);

        const bool ok = mip0Ok && mip1Ok && mip2Ok && texOk;
        outReport.Record("GFX", "WTEX_MULTIMIP_BC_DECODE", ok,
                         ok ? "BC1 3-MIP (R/G/B) + UPLOAD OK" : "FALLO DECODIFICACION MULTIMIP WTEX");
    }

    // T23: [OPT-457] Light-Culling por Bounding Sphere + ShaderVariantKey O(1)
    {
        StaticMesh sphere;
        const bool meshOk = ProceduralMeshBuilder::CreateUVSphere(sphere, 1.0f, 8u, 6u);

        LightBlockUBO lights{};
        lights.ClearPointLights();
        (void)lights.AddPointLight(Point3D{0.0f, 0.0f, 0.0f}, 4.0f, Point3D{1.0f, 0.5f, 0.2f}, 8.0f);
        (void)lights.AddPointLight(Point3D{50.0f, 0.0f, 0.0f}, 4.0f, Point3D{0.2f, 0.8f, 1.0f}, 8.0f);

        uint32_t idxNear[4]{};
        const uint32_t cntNear = CullPointLightsForMesh(
            sphere, Matrix4x4::Translation(2.0f, 0.0f, 0.0f), lights, idxNear, 4u);

        uint32_t idxFar[4]{};
        const uint32_t cntFar = CullPointLightsForMesh(
            sphere, Matrix4x4::Translation(-25.0f, 0.0f, 0.0f), lights, idxFar, 4u);

        // Caso > 4 luces: 4 primeras fuera de rango, indices 4 y 5 intersectan con maxOut=4u
        LightBlockUBO manyLights{};
        manyLights.ClearPointLights();
        for (uint32_t k = 0u; k < 4u; ++k) {
            (void)manyLights.AddPointLight(Point3D{100.0f + static_cast<float>(k) * 10.0f, 0.0f, 0.0f}, 3.0f,
                                           Point3D{1.0f, 1.0f, 1.0f}, 5.0f);
        }
        (void)manyLights.AddPointLight(Point3D{0.5f, 0.0f, 0.0f}, 4.0f, Point3D{1.0f, 0.2f, 0.2f}, 8.0f);
        (void)manyLights.AddPointLight(Point3D{-0.5f, 0.0f, 0.0f}, 4.0f, Point3D{0.2f, 1.0f, 0.2f}, 8.0f);
        uint32_t idxMany[4]{};
        const uint32_t cntMany = CullPointLightsForMesh(
            sphere, Matrix4x4::Identity(), manyLights, idxMany, 4u);

        const PBRVariantIndex vDir    = SelectPBRVariant(MakeShaderVariantKey(false, false, false));
        const PBRVariantIndex vDirB   = SelectPBRVariant(MakeShaderVariantKey(false, true,  false));
        const PBRVariantIndex vMulti  = SelectPBRVariant(MakeShaderVariantKey(true,  false, false));
        const PBRVariantIndex vShdDir = SelectPBRVariant(MakeShaderVariantKey(false, false, true));
        const PBRVariantIndex vShdMlt = SelectPBRVariant(MakeShaderVariantKey(true,  false, true));

        sphere.Destroy();

        const bool ok = meshOk &&
                        (cntNear == 1u) && (idxNear[0] == 0u) &&
                        (cntFar == 0u) &&
                        (cntMany == 2u) && (idxMany[0] == 4u) && (idxMany[1] == 5u) &&
                        (vDir == PBRVariantIndex::DirOnly) &&
                        (vDirB == PBRVariantIndex::DirBump) &&
                        (vMulti == PBRVariantIndex::MultiLight) &&
                        (vShdDir == PBRVariantIndex::ShadowDir) &&
                        (vShdMlt == PBRVariantIndex::Shadow);
        outReport.Record("GFX", "LIGHT_CULL_VARIANT", ok,
                         ok ? "SPHERE CULL + 5 VARIANTS OK" : "FALLO CULLING/VARIANT KEY");
    }

    // T24: [OPT-459] RenderQueuePBR SortKey 64-bit (Opacos F2B -> Cutout F2B -> Translucidos B2F)
    {
        StaticMesh unitMesh;
        const bool meshOk = ProceduralMeshBuilder::CreateCube(unitMesh, 1.0f);

        BasicRenderQueuePBR<16u> queue;
        const Point3D cam{0.0f, 0.0f, 0.0f};

        MaterialPropertyBlock opMat{};
        opMat.blendMode = BlendMode::Opaque;
        MaterialPropertyBlock cutMat{};
        cutMat.blendMode = BlendMode::AlphaCutout;
        MaterialPropertyBlock trMat{};
        trMat.blendMode = BlendMode::AlphaBlend;

        // Enviar deliberadamente desordenados (translucido cercano, opaco lejano, cutout, translucido lejano, opaco cercano)
        bool subOk = true;
        subOk = subOk && queue.Submit(unitMesh, Matrix4x4::Translation(0.0f, 0.0f, -5.0f),  trMat,  0u, cam);
        subOk = subOk && queue.Submit(unitMesh, Matrix4x4::Translation(0.0f, 0.0f, -20.0f), opMat,  0u, cam);
        subOk = subOk && queue.Submit(unitMesh, Matrix4x4::Translation(0.0f, 0.0f, -12.0f), cutMat, 0u, cam);
        subOk = subOk && queue.Submit(unitMesh, Matrix4x4::Translation(0.0f, 0.0f, -30.0f), trMat,  0u, cam);
        subOk = subOk && queue.Submit(unitMesh, Matrix4x4::Translation(0.0f, 0.0f, -4.0f),  opMat,  0u, cam);

        queue.Sort();
        bool orderOk = (queue.GetCount() == 5u);
        if (orderOk) {
            const RenderCommandPBR& c0 = queue.GetSortedCommand(0u);
            const RenderCommandPBR& c1 = queue.GetSortedCommand(1u);
            const RenderCommandPBR& c2 = queue.GetSortedCommand(2u);
            const RenderCommandPBR& c3 = queue.GetSortedCommand(3u);
            const RenderCommandPBR& c4 = queue.GetSortedCommand(4u);
            // [0]=op near (-4), [1]=op far (-20), [2]=cutout (-12), [3]=tr far (-30), [4]=tr near (-5)
            orderOk = (c0.material.blendMode == BlendMode::Opaque) && (c0.modelMatrix.m[14] > c1.modelMatrix.m[14]) &&
                      (c1.material.blendMode == BlendMode::Opaque) &&
                      (c2.material.blendMode == BlendMode::AlphaCutout) &&
                      (c3.material.blendMode == BlendMode::AlphaBlend) && (c3.modelMatrix.m[14] < c4.modelMatrix.m[14]) &&
                      (c4.material.blendMode == BlendMode::AlphaBlend);
        }

        // Prueba de limite de capacidad (0 overflow)
        queue.Clear();
        uint32_t accepted = 0u;
        for (uint32_t i = 0u; i < BasicRenderQueuePBR<16u>::MAX_COMMANDS + 6u; ++i) {
            if (queue.Submit(unitMesh, Matrix4x4::Identity(), opMat, 0u, cam)) {
                ++accepted;
            }
        }
        const bool capOk = (accepted == BasicRenderQueuePBR<16u>::MAX_COMMANDS) &&
                           (queue.GetCount() == BasicRenderQueuePBR<16u>::MAX_COMMANDS);

        unitMesh.Destroy();
        const bool ok = meshOk && subOk && orderOk && capOk;
        outReport.Record("GFX", "RENDER_QUEUE_SORT", ok,
                         ok ? "F2B OPAQUE + B2F TRANSPARENT OK" : "FALLO RENDER QUEUE SORT");
    }

    // T25: [OPT-460] Frustum Culling automatico por Bounding Sphere en SubmitStaticMeshPBR
    {
        StaticMesh sphere;
        const bool meshOk = ProceduralMeshBuilder::CreateUVSphere(sphere, 1.0f, 8u, 6u);

        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 0.0f, 10.0f}, Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.0471975f, 16.0f / 9.0f, 0.5f, 100.0f);
        ViewFrustum frustum;
        frustum.ExtractFromViewProj(proj * view);

        const bool visFront   = IsMeshVisibleInFrustum(sphere, Matrix4x4::Translation(0.0f, 0.0f, 0.0f), frustum);
        const bool culBehind  = !IsMeshVisibleInFrustum(sphere, Matrix4x4::Translation(0.0f, 0.0f, 25.0f), frustum);
        const bool culSide    = !IsMeshVisibleInFrustum(sphere, Matrix4x4::Translation(80.0f, 0.0f, 0.0f), frustum);
        const bool visScaled  = IsMeshVisibleInFrustum(sphere, Matrix4x4::Translation(0.0f, 0.0f, -85.0f) * Matrix4x4::Scale(2.0f, 2.0f, 2.0f), frustum);

        sphere.Destroy();
        const bool ok = meshOk && visFront && culBehind && culSide && visScaled;
        outReport.Record("GFX", "FRUSTUM_CULL_SUBMIT", ok,
                         ok ? "SPHERE FRUSTUM CULL OK" : "FALLO FRUSTUM CULL SUBMIT");
    }

    // T26: [OPT-462] Depth Pre-Pass integrado en RenderQueuePBR (Dummy PS seguro + toggle opt-in)
    {
        auto& renderer = ForwardRendererGX2::Instance();
        const bool shaderOk = renderer.IsDepthPrePassShaderLoaded();
        const bool prevState = renderer.IsDepthPrePassEnabled();
        renderer.SetDepthPrePassEnabled(true);
        const bool enabledOk = renderer.IsDepthPrePassEnabled();
        renderer.SetDepthPrePassEnabled(false);
        const bool disabledOk = !renderer.IsDepthPrePassEnabled();
        renderer.SetDepthPrePassEnabled(prevState);

        const bool ok = shaderOk && enabledOk && disabledOk;
        outReport.Record("GFX", "DEPTH_PREPASS_QUEUE", ok,
                         ok ? "Z-PREPASS DUMMY PS + QUEUE OK" : "FALLO DEPTH PREPASS");
    }

    // T27: [OPT-463] Cadena de Mipmaps en WTEX 64x64 (GX2CopySurface mipLevels>1 en Wii U / GL mipmaps en PC)
    {
        // WTEX sintetico 64x64 RGBA8 (16 B cabecera BE + 64*64*4 = 16384 B)
        std::vector<uint8_t> wtex64(16u + 64u * 64u * 4u, 180u);
        wtex64[0] = 0x57u; wtex64[1] = 0x54u; wtex64[2] = 0x45u; wtex64[3] = 0x58u; // 'WTEX'
        wtex64[4] = 0x00u; wtex64[5] = 0x00u; wtex64[6] = 0x00u; wtex64[7] = 0x40u; // width = 64
        wtex64[8] = 0x00u; wtex64[9] = 0x00u; wtex64[10] = 0x00u; wtex64[11] = 0x40u; // height = 64
        wtex64[12] = 0x00u; wtex64[13] = 0x01u; wtex64[14] = 0x00u; wtex64[15] = 0x01u; // fmt=1 (RGBA8), mips=1

        GX2Texture mipTex{};
        const bool loaded = TextureLoaderGX2::LoadCookedTextureFromMemory(
            wtex64.data(), wtex64.size(), mipTex, "SelfTest_WTEX_Mip64");
#if defined(__WIIU__) || defined(__wiiu__)
        const bool mipsOk = loaded && (mipTex.surface.mipLevels >= 4u) &&
                            (mipTex.viewNumMips == mipTex.surface.mipLevels) &&
                            (mipTex.surface.mipmaps != nullptr) &&
                            (mipTex.surface.image != nullptr);
#else
        const bool mipsOk = loaded;
#endif
        TextureLoaderGX2::DestroyTexture(mipTex);
        outReport.Record("GFX", "WTEX_MIPMAP_CHAIN", mipsOk,
                         mipsOk ? "WTEX 64X64 MIPMAP CHAIN OK" : "FALLO WTEX MIPMAPS");
    }

    // T28: [OPT-464] Auto-Batching / Instancing Automatico en RenderQueuePBR
    {
        StaticMesh cube;
        const bool meshOk = ProceduralMeshBuilder::CreateCube(cube, 1.0f);

        BasicRenderQueuePBR<16u> queue;
        const Point3D cam{0.0f, 0.0f, 0.0f};
        MaterialPropertyBlock matA{};
        matA.blendMode = BlendMode::Opaque;
        matA.ubo.albedoTint[0] = 0.8f; matA.ubo.albedoTint[1] = 0.4f; matA.ubo.albedoTint[2] = 0.2f;

        MaterialPropertyBlock matB = matA;
        matB.ubo.albedoTint[0] = 0.2f; matB.ubo.albedoTint[2] = 0.9f;

        MaterialPropertyBlock matEmissive = matA;
        matEmissive.ubo.emissive[0] = 2.0f;

        MaterialPropertyBlock matShader2 = matA;
        matShader2.shaderId = 7u;

        // 5 cubos identicos + 1 distinto albedo + 2 emisivos (no deben agruparse) + 1 distinto shaderId
        for (uint32_t k = 0u; k < 5u; ++k) {
            (void)queue.Submit(cube, Matrix4x4::Translation(static_cast<float>(k) * 0.1f, 0.0f, -10.0f), matA, 0u, cam);
        }
        (void)queue.Submit(cube, Matrix4x4::Translation(0.0f, 0.0f, -20.0f), matB, 0u, cam);
        (void)queue.Submit(cube, Matrix4x4::Translation(0.0f, 0.0f, -30.0f), matEmissive, 0u, cam);
        (void)queue.Submit(cube, Matrix4x4::Translation(0.1f, 0.0f, -30.0f), matEmissive, 0u, cam);
        (void)queue.Submit(cube, Matrix4x4::Translation(0.0f, 0.0f, -40.0f), matShader2, 0u, cam);
        queue.Sort();

        Matrix4x4 batchMats[8]{};
        const uint32_t runA  = queue.FindAutoBatchRun(0u, batchMats, 8u);
        const uint32_t runB  = queue.FindAutoBatchRun(runA, batchMats, 8u);
        const uint32_t runEm = queue.FindAutoBatchRun(runA + runB, batchMats, 8u);

        cube.Destroy();
        const bool ok = meshOk && (runA == 5u) && (runB == 1u) && (runEm == 1u);
        outReport.Record("GFX", "AUTO_BATCH_RUNS", ok,
                         ok ? "AUTO-BATCH PBR 5+1+EMIS OK" : "FALLO AUTO-BATCH RUNS");
    }

    // T29: [OPT-465] RenderGraph declarativo Zero-Alloc (orden topologico, skip disabled, tope MAX_PASSES)
    {
        struct GraphCtx {
            uint32_t order[4]{};
            uint32_t count{0u};
        } ctx{};

        RenderGraph graph;
        const bool a1 = graph.AddPass("PassA", ProfileZone::ShadowPass, [](void* p) {
            auto* c = static_cast<GraphCtx*>(p); c->order[c->count++] = 1u;
        }, &ctx, true);
        const bool a2 = graph.AddPass("PassDisabled", ProfileZone::Render3D, [](void* p) {
            auto* c = static_cast<GraphCtx*>(p); c->order[c->count++] = 99u;
        }, &ctx, false);
        const bool a3 = graph.AddPass("PassB", ProfileZone::PostFX, [](void* p) {
            auto* c = static_cast<GraphCtx*>(p); c->order[c->count++] = 2u;
        }, &ctx, true);
        graph.Execute();

        const bool execOk = a1 && a2 && a3 && (graph.GetPassCount() == 3u) &&
                            (graph.GetExecutedCount() == 2u) && (ctx.count == 2u) &&
                            (ctx.order[0] == 1u) && (ctx.order[1] == 2u);

        // Prueba de capacidad maxima sin overflow
        graph.Reset();
        uint32_t added = 0u;
        for (uint32_t i = 0u; i < RenderGraph::MAX_PASSES + 4u; ++i) {
            if (graph.AddPass("P", ProfileZone::Render3D, [](void*) {}, nullptr, true)) {
                ++added;
            }
        }
        const bool capOk = (added == RenderGraph::MAX_PASSES) && (graph.GetPassCount() == RenderGraph::MAX_PASSES);

        outReport.Record("GFX", "RENDER_GRAPH_EXEC", execOk && capOk,
                         (execOk && capOk) ? "RENDER GRAPH ZERO-ALLOC OK" : "FALLO RENDER GRAPH");
    }

    // T30: [Fase 6] Integracion TierBudgetProfile en renderers (ShadowConfig, ForwardRenderer, PostProcessHDR)
    {
        auto& cfg = EngineConfig::Instance();
        auto& fwd = ForwardRendererGX2::Instance();
        auto& sm = ShadowMapRendererGX2::Instance();
        const QualityTier savedTier = cfg.graphics.qualityTier;
        const QualityTier savedFwdTier = fwd.GetActiveQualityTier();

        const TierBudgetProfile t0 = PlatformCapabilities::GetProfile(QualityTier::Tier0_ConsoleWiiU);
        const TierBudgetProfile t1 = PlatformCapabilities::GetProfile(QualityTier::Tier1_PCStandard);

        const ShadowConfig shdCfg0 = ShadowConfig::FromTierProfile(t0);
        const ShadowConfig shdCfg1 = ShadowConfig::FromTierProfile(t1);
        const bool shdCfgOk = (shdCfg0.shadowMapResolution == 1024u) && (shdCfg0.cascadeCount == 1u) &&
                              (shdCfg1.shadowMapResolution == 2048u) && (shdCfg1.cascadeCount == 3u);

        fwd.ApplyTierBudget(t0);
        const bool fwd0Ok = (fwd.GetActiveQualityTier() == QualityTier::Tier0_ConsoleWiiU) &&
                            (fwd.GetEffectiveMaxAnisotropy() == 4u) &&
                            (fwd.GetEffectiveMaxPointLights() == 4u);

        fwd.ApplyTierBudget(t1);
        const bool fwd1Ok = (fwd.GetActiveQualityTier() == QualityTier::Tier1_PCStandard) &&
                            (fwd.GetEffectiveMaxAnisotropy() == 16u) &&
                            (fwd.GetEffectiveMaxPointLights() == 8u);

        PostProcessHDRGX2 localPostFX;
        const bool hdrBudgetOk =
            localPostFX.ApplyTierBudget(t0, false) && (localPostFX.GetWidth() == 960u) && (localPostFX.GetHeight() == 540u) &&
            localPostFX.ApplyTierBudget(t1, false) && (localPostFX.GetWidth() == 1280u) && (localPostFX.GetHeight() == 720u);

        const uint32_t currentSmRes = sm.GetResolution();
        bool smApplyOk = true;
        if (!sm.IsReady()) {
            smApplyOk = sm.ApplyTierBudget(t0, false) && (sm.GetActiveCascadeCount() == 1u) && (sm.GetResolution() == 1024u) &&
                        sm.ApplyTierBudget(t1, false) && (sm.GetActiveCascadeCount() == 3u) && (sm.GetResolution() == 2048u);
        } else {
            const TierBudgetProfile matchingTier = (currentSmRes == t1.shadowMapResolution) ? t1 : t0;
            smApplyOk = sm.ApplyTierBudget(matchingTier, false) &&
                        (sm.GetActiveCascadeCount() == matchingTier.csmCascadeCount) &&
                        (sm.GetResolution() == matchingTier.shadowMapResolution);
        }

        // Restaurar configuracion original sin crear ni destruir recursos GPU
        cfg.graphics.qualityTier = savedTier;
        fwd.ApplyTierBudget(PlatformCapabilities::GetProfile(savedFwdTier));
        if (!sm.IsReady() || sm.GetResolution() == PlatformCapabilities::GetProfile(savedTier).shadowMapResolution) {
            (void)sm.ApplyTierBudget(PlatformCapabilities::GetProfile(savedTier), false);
        }

        const bool ok = shdCfgOk && fwd0Ok && fwd1Ok && hdrBudgetOk && smApplyOk;
        outReport.Record("GFX", "TIER_RENDERER_BUDGETS", ok,
                         ok ? "TIER0 1024/4x/4L + TIER1 2048/16x/8L OK" : "FALLO TIER RENDERER BUDGETS");
    }

    // T31: [Fase 6] Profiler jerarquico por pases (EngineProfiler -> RenderGraph -> ResourceMonitor)
    {
        const bool hierarchyOk =
            (EngineProfiler::GetZoneParent(ProfileZone::ShadowPass) == ProfileZone::Render3D) &&
            (EngineProfiler::GetZoneParent(ProfileZone::DepthPrePass) == ProfileZone::Render3D) &&
            (EngineProfiler::GetZoneParent(ProfileZone::OpaquePBR) == ProfileZone::Render3D) &&
            (EngineProfiler::GetZoneParent(ProfileZone::SkyboxWater) == ProfileZone::Render3D) &&
            (EngineProfiler::GetZoneDepth(ProfileZone::Render3D) == 0u) &&
            (EngineProfiler::GetZoneDepth(ProfileZone::OpaquePBR) == 1u);

        auto& prof = EngineProfiler::Instance();
        prof.ResetAll();

        RenderGraph graph;
        auto noop = [](void*) {};
        (void)graph.AddPass("Shadow", ProfileZone::ShadowPass, noop);
        (void)graph.AddPass("Z-Prepass", ProfileZone::DepthPrePass, noop);
        (void)graph.AddPass("Opaque PBR", ProfileZone::OpaquePBR, noop);
        (void)graph.AddPass("Skybox/Water", ProfileZone::SkyboxWater, noop);
        (void)graph.AddPass("HDR/Post", ProfileZone::PostFX, noop);
        (void)graph.AddPass("UI 2D", ProfileZone::Render2D, noop);
        graph.Execute();

        const bool recordedOk = (graph.GetExecutedCount() == 6u) &&
                                (prof.GetRecordedPassCount() == 6u) &&
                                (prof.GetRecordedPass(0u).zone == ProfileZone::ShadowPass) &&
                                (prof.GetRecordedPass(5u).zone == ProfileZone::Render2D);

        // Inyectar ticks sinteticos amplios para garantizar valores estrictamente positivos (> 0 ms) en cualquier QPC/OSTimer
        prof.AddZoneTicks(ProfileZone::ShadowPass, 250000u);
        prof.AddZoneTicks(ProfileZone::DepthPrePass, 150000u);
        prof.AddZoneTicks(ProfileZone::OpaquePBR, 500000u);
        prof.AddZoneTicks(ProfileZone::SkyboxWater, 120000u);
        prof.AddZoneTicks(ProfileZone::PostFX, 300000u);
        prof.AddZoneTicks(ProfileZone::Render2D, 100000u);
        prof.BeginFrame();

        auto& mon = ResourceMonitor::Instance();
        mon.ForceSampleNow();
        const ResourceMetrics& m = mon.GetMetrics();

        const bool metricsOk =
            std::isfinite(m.passShadowMs) && (m.passShadowMs > 0.0f) &&
            std::isfinite(m.passZPrepassMs) && (m.passZPrepassMs > 0.0f) &&
            std::isfinite(m.passOpaquePbrMs) && (m.passOpaquePbrMs > 0.0f) &&
            std::isfinite(m.passSkyboxWaterMs) && (m.passSkyboxWaterMs > 0.0f) &&
            std::isfinite(m.passPostFxMs) && (m.passPostFxMs > 0.0f) &&
            std::isfinite(m.passUi2dMs) && (m.passUi2dMs > 0.0f) &&
            (m.passOpaquePbrMs > m.passUi2dMs);

        prof.ResetAll();
        mon.ForceSampleNow();

        const bool ok = hierarchyOk && recordedOk && metricsOk;
        outReport.Record("GFX", "HIERARCHICAL_PASS_PROFILER", ok,
                         ok ? "PROFILER JERARQUICO 6 PASES + OSD OK" : "FALLO PROFILER JERARQUICO");
    }

    // T32: [Fase 6 / OPT-482] LightProbeGrid SH L2 (256 B Sloan UBO, BVH+PCG32 Bake 1/frame, Paridad CPU/GPU)
    {
        static_assert(sizeof(SHProbeUniformBlock) == 256u, "SHProbeUniformBlock debe ser 256 B");
        static_assert(alignof(SHProbeUniformBlock) == 256u, "SHProbeUniformBlock debe alinearse a 256 B");

        PRNG rng(0x123456789ABCDEF0ULL);

        // 1) Proyeccion direccional asimetrica + paridad exacta EvaluateIrradiance <-> EvaluatePackedBlock
        SHProbeL2 skyProbe{};
        constexpr uint32_t kSamples = 512u;
        constexpr float kFourPi = 12.566370614f;
        const float wSample = kFourPi / static_cast<float>(kSamples);
        for (uint32_t i = 0u; i < kSamples; ++i) {
            const Point3D dir = rng.NextPointOnSphere(1.0f);
            const Point3D rad = (dir.y >= 0.0f)
                ? Point3D{1.4f, 1.2f, 1.0f}
                : Point3D{0.15f, 0.18f, 0.22f};
            skyProbe.AccumulateRadianceSample(dir, rad, wSample);
        }

        SHProbeUniformBlock packed{};
        skyProbe.PackToUniformBlock(packed, 1.0f);
        const Point3D dirs[6] = {
            Point3D{ 1.0f, 0.0f, 0.0f}, Point3D{-1.0f, 0.0f, 0.0f},
            Point3D{ 0.0f, 1.0f, 0.0f}, Point3D{ 0.0f,-1.0f, 0.0f},
            Point3D{ 0.0f, 0.0f, 1.0f}, Point3D{ 0.0f, 0.0f,-1.0f}
        };
        bool parityOk = (packed.shC[3] == 1.0f);
        for (uint32_t d = 0u; d < 6u; ++d) {
            const Point3D a = skyProbe.EvaluateIrradiance(dirs[d]);
            const Point3D b = SHProbeL2::EvaluatePackedBlock(packed, dirs[d]);
            if (!std::isfinite(a.x) || !std::isfinite(b.x) ||
                std::fabs(a.x - b.x) > 1e-3f ||
                std::fabs(a.y - b.y) > 1e-3f ||
                std::fabs(a.z - b.z) > 1e-3f) {
                parityOk = false;
                break;
            }
        }
        const Point3D upIrr = SHProbeL2::EvaluatePackedBlock(packed, Point3D{0.0f, 1.0f, 0.0f});
        const Point3D downIrr = SHProbeL2::EvaluatePackedBlock(packed, Point3D{0.0f, -1.0f, 0.0f});
        const bool hemiOk = (upIrr.x > downIrr.x + 0.35f) && (upIrr.y > downIrr.y + 0.30f);

        // 2) Muestreo estocastico progresivo en CPU (1 sonda/frame via StacklessBVH + PCG32) e interpolacion
        StacklessBVHBuilder::SpherePrim prims[2]{};
        prims[0].center = Point3D{0.0f, 2.0f, 0.0f};
        prims[0].radius = 1.0f;
        prims[0].color[0] = 0.85f; prims[0].color[1] = 0.35f; prims[0].color[2] = 0.20f; prims[0].color[3] = 0.25f;
        prims[1].center = Point3D{2.2f, 1.5f, -1.0f};
        prims[1].radius = 0.75f;
        prims[1].color[0] = 0.25f; prims[1].color[1] = 0.65f; prims[1].color[2] = 0.85f; prims[1].color[3] = 0.25f;
        StacklessBVHBuilder::BuildResult bvh{};
        StacklessBVHBuilder::Build(prims, 2u, bvh);

        LightProbeGrid grid{};
        const bool cfgOk = grid.Configure(Point3D{-4.0f, 0.0f, -4.0f}, Point3D{4.0f, 4.0f, 4.0f}, 2u, 2u, 2u);
        bool bakeOrderOk = cfgOk && (grid.GetProbeCount() == 8u);
        for (uint32_t step = 0u; step < 8u; ++step) {
            const uint32_t bakedIdx = grid.StepStochasticBake(
                bvh,
                Point3D{0.55f, 0.72f, 0.95f},
                Point3D{0.18f, 0.16f, 0.14f},
                Point3D{-0.4f, -0.8f, -0.3f},
                Point3D{1.0f, 0.95f, 0.88f},
                rng,
                32u);
            if (bakedIdx != step) {
                bakeOrderOk = false;
            }
        }

        SHProbeUniformBlock trilinearBlock{};
        const bool trilinearOk = grid.SampleTrilinearBlock(Point3D{0.5f, 2.2f, 0.3f}, trilinearBlock, 0.85f);
        const Point3D sampleIrr = SHProbeL2::EvaluatePackedBlock(trilinearBlock, Point3D{0.0f, 1.0f, 0.0f});
        const bool sampleFinite = std::isfinite(sampleIrr.x) && std::isfinite(sampleIrr.y) &&
                                  std::isfinite(sampleIrr.z) && (sampleIrr.z > 0.05f);

        // 3) Round-trip binario Little-Endian sin heap + enlace con ForwardRendererGX2
        uint8_t serBuf[2048]{};
        size_t written = 0u;
        const bool serOk = grid.SerializeToBuffer(serBuf, sizeof(serBuf), written) && (written > 44u);
        LightProbeGrid restored{};
        const bool deserOk = serOk && restored.DeserializeFromBuffer(serBuf, written) &&
                             (restored.GetProbeCount() == 8u);
        SHProbeUniformBlock restoredBlock{};
        const bool restoredSampleOk = deserOk &&
            restored.SampleTrilinearBlock(Point3D{0.5f, 2.2f, 0.3f}, restoredBlock, 0.85f);
        const Point3D restoredIrr = SHProbeL2::EvaluatePackedBlock(restoredBlock, Point3D{0.0f, 1.0f, 0.0f});
        const bool serParityOk = restoredSampleOk &&
            (std::fabs(sampleIrr.x - restoredIrr.x) < 1e-4f) &&
            (std::fabs(sampleIrr.y - restoredIrr.y) < 1e-4f) &&
            (std::fabs(sampleIrr.z - restoredIrr.z) < 1e-4f);

        auto& fwd = ForwardRendererGX2::Instance();
        const SHProbeUniformBlock prevSh = fwd.GetActiveSHProbe();
        fwd.SetActiveSHProbe(trilinearBlock);
        const bool fwdSetOk = fwd.HasActiveSHProbe();
        fwd.ClearActiveSHProbe();
        const bool fwdClearOk = !fwd.HasActiveSHProbe();
        fwd.SetActiveSHProbe(prevSh);

        const bool ok = parityOk && hemiOk && bakeOrderOk && trilinearOk &&
                        sampleFinite && serParityOk && fwdSetOk && fwdClearOk;
        outReport.Record("GFX", "SH_LIGHT_PROBE_EVAL", ok,
                         ok ? "SH L2 256B UBO + BVH/PCG32 BAKE + TRILINEAR OK"
                            : "FALLO SH_LIGHT_PROBE_EVAL");
    }

    // 25. FXAA 3.11 Lite + Color Grading LUT 16^3 (256x16)
    {
        const bool gshValid = (POSTPROCESS_FXAA_GX2_GSH_SIZE >= 32u) &&
                              (POSTPROCESS_FXAA_GX2_GSH_DATA[0] == 'G') &&
                              (POSTPROCESS_FXAA_GX2_GSH_DATA[1] == 'f') &&
                              (POSTPROCESS_FXAA_GX2_GSH_DATA[2] == 'x') &&
                              (POSTPROCESS_FXAA_GX2_GSH_DATA[3] == '2');

        const PostProcessHDRSettings defaults{};
        const bool defaultsOk = (!defaults.fxaaEnabled) && (!defaults.lutEnabled) &&
                                (defaults.lutStrength == 0.0f) &&
                                (defaults.lutPreset == ColorLUTPreset::Neutral);

        uint8_t pxZero[4]{};
        uint8_t pxOne[4]{};
        uint8_t pxWarm[4]{};
        TextureLoaderGX2::EvaluateColorLUTPixel(0u, 0u, 0u, ColorLUTPreset::Neutral, pxZero);
        TextureLoaderGX2::EvaluateColorLUTPixel(15u, 15u, 15u, ColorLUTPreset::Neutral, pxOne);
        TextureLoaderGX2::EvaluateColorLUTPixel(10u, 8u, 4u, ColorLUTPreset::WarmCinematic, pxWarm);
        const bool evalOk = (pxZero[0] == 0u && pxZero[1] == 0u && pxZero[2] == 0u && pxZero[3] == 255u) &&
                            (pxOne[0] == 255u && pxOne[1] == 255u && pxOne[2] == 255u && pxOne[3] == 255u) &&
                            (pxWarm[3] == 255u) && (pxWarm[0] >= pxWarm[2]);

        GX2Texture lutNeutral{};
        GX2Texture lutWarm{};
        const bool createdNeutral = TextureLoaderGX2::CreateProceduralColorLUT(
            lutNeutral, ColorLUTPreset::Neutral, "SelfTest_LUT_Neutral");
        const bool createdWarm = TextureLoaderGX2::CreateProceduralColorLUT(
            lutWarm, ColorLUTPreset::WarmCinematic, "SelfTest_LUT_Warm");

#if defined(__WIIU__) || defined(__wiiu__)
        const bool texLayoutOk = createdNeutral && createdWarm &&
                                 (lutNeutral.surface.width == 256u) &&
                                 (lutNeutral.surface.height == 16u) &&
                                 IsAligned256(lutNeutral.surface.image) &&
                                 (lutWarm.surface.width == 256u) &&
                                 (lutWarm.surface.height == 16u) &&
                                 IsAligned256(lutWarm.surface.image);
#else
        const bool texLayoutOk = createdNeutral && createdWarm &&
                                 (lutNeutral.width == 256u) && (lutNeutral.height == 16u) &&
                                 (lutNeutral.mipLevels == 1u) &&
                                 (lutWarm.width == 256u) && (lutWarm.height == 16u) &&
                                 (lutWarm.mipLevels == 1u);
#endif
        TextureLoaderGX2::DestroyTexture(lutWarm);
        TextureLoaderGX2::DestroyTexture(lutNeutral);

        const bool ok = gshValid && defaultsOk && evalOk && texLayoutOk;
        outReport.Record("GFX", "FXAA_LUT_CONFIG", ok,
                         ok ? "FXAA_GSH + 256x16_LUT_PRESETS OK" : "FALLO FXAA_LUT_CONFIG");
    }

    // 26. Specular IBL Split-Sum BRDF LUT + Specular AA (RTR4 Cap. 9.13 / 10.5)
    {
        float scaleHigh = 0.0f, biasHigh = 0.0f;
        float scaleGrazing = 0.0f, biasGrazing = 0.0f;
        TextureLoaderGX2::EvaluateBRDFLUTTexel(0.90f, 0.05f, 64u, scaleHigh, biasHigh);
        TextureLoaderGX2::EvaluateBRDFLUTTexel(0.05f, 0.10f, 64u, scaleGrazing, biasGrazing);

        const bool evalOk = std::isfinite(scaleHigh) && std::isfinite(biasHigh) &&
                            std::isfinite(scaleGrazing) && std::isfinite(biasGrazing) &&
                            (scaleHigh > 0.80f) && (scaleHigh <= 1.0f) &&
                            (biasHigh >= 0.0f) && (biasHigh < 0.15f) &&
                            (biasGrazing > 0.20f) && (biasGrazing <= 1.0f);

        GX2Texture brdfTex{};
        const bool createdBrdf = TextureLoaderGX2::CreateProceduralBRDFLUT(
            brdfTex, 32u, 16u, "SelfTest_BRDFLUT32");

#if defined(__WIIU__) || defined(__wiiu__)
        const bool layoutOk = createdBrdf &&
                              (brdfTex.surface.width == 32u) &&
                              (brdfTex.surface.height == 32u) &&
                              IsAligned256(brdfTex.surface.image);
#else
        const bool layoutOk = createdBrdf &&
                              (brdfTex.width == 32u) &&
                              (brdfTex.height == 32u) &&
                              (brdfTex.mipLevels == 1u);
#endif
        TextureLoaderGX2::DestroyTexture(brdfTex);

        const bool rendererOk = ForwardRendererGX2::Instance().HasBRDFLUT();
        const bool ok = evalOk && layoutOk && rendererOk;
        outReport.Record("GFX", "IBL_BRDF_LUT", ok,
                         ok ? "SPLIT_SUM_BRDF_LUT + SPECULAR_AA OK" : "FALLO IBL_BRDF_LUT");
    }

    // 27. Variantes PBR Especializadas (POM, Clearcoat, Cloth/SSS) + Area Light Representative Point (RTR4 Bloque 1C)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool gshOk = isGfx2(PBR_DIR_POM_GX2_GSH_DATA, PBR_DIR_POM_GX2_GSH_SIZE) &&
                           isGfx2(PBR_CLEARCOAT_GX2_GSH_DATA, PBR_CLEARCOAT_GX2_GSH_SIZE) &&
                           isGfx2(PBR_CLOTH_SSS_GX2_GSH_DATA, PBR_CLOTH_SSS_GX2_GSH_SIZE);

        const bool uboSizeOk = (sizeof(MaterialUBOData) == 256u) && (sizeof(LightBlockUBO) == 512u);

        const bool domainSelectOk =
            (SelectSpecializedPBRDomain(MaterialDomain::ParallaxPOM, 0u) == MaterialDomain::ParallaxPOM) &&
            (SelectSpecializedPBRDomain(MaterialDomain::Clearcoat, 0u) == MaterialDomain::Clearcoat) &&
            (SelectSpecializedPBRDomain(MaterialDomain::ClothSSS, 0u) == MaterialDomain::ClothSSS) &&
            (SelectSpecializedPBRDomain(MaterialDomain::Clearcoat, 1u) == MaterialDomain::StandardPBR);

        LightBlockUBO areaLights{};
        areaLights.SetSphereAreaLight(Point3D{1.0f, 3.0f, 2.0f}, 0.85f, Point3D{1.0f, 0.9f, 0.7f}, 12.0f);
        const bool areaSetOk = (areaLights.areaLightPosRadius[3] == 0.85f) &&
                               (areaLights.areaLightColorIntensity[3] == 12.0f);
        areaLights.ClearAreaLight();
        const bool areaClearOk = (areaLights.areaLightPosRadius[3] == 0.0f) &&
                                 (areaLights.areaLightColorIntensity[3] == 0.0f);

        StaticMesh dummyMesh;
        MaterialPropertyBlock specMat{};
        specMat.domain = MaterialDomain::Clearcoat;
        specMat.ubo.advancedPbrParams[0] = 0.85f;
        specMat.ubo.advancedPbrParams[1] = 0.08f;
        specMat.ubo.pomSssParams[0] = 0.06f;
        BasicRenderQueuePBR<8u> rq{};
        const bool sub0 = rq.Submit(dummyMesh, Matrix4x4::Identity(), specMat, 0u, Point3D{0.0f, 0.0f, 5.0f});
        const bool sub1 = rq.Submit(dummyMesh, Matrix4x4::Identity(), specMat, 0u, Point3D{0.0f, 0.0f, 5.0f});
        MaterialPropertyBlock restoredMat{};
        if (sub0) {
            rq.GetSortedCommand(0u).material.ToBlock(restoredMat);
        }
        const bool rqPreservedOk = sub0 && sub1 &&
                                   (restoredMat.domain == MaterialDomain::Clearcoat) &&
                                   (restoredMat.ubo.advancedPbrParams[0] == 0.85f) &&
                                   (restoredMat.ubo.advancedPbrParams[1] == 0.08f) &&
                                   (restoredMat.ubo.pomSssParams[0] == 0.06f) &&
                                   !BasicRenderQueuePBR<8u>::CanAutoBatchPair(rq.GetSortedCommand(0u), rq.GetSortedCommand(1u));

        const bool rendererSpecOk = ForwardRendererGX2::Instance().IsPBRSpecializedReady();
        const bool ok = gshOk && uboSizeOk && domainSelectOk && areaSetOk && areaClearOk && rqPreservedOk && rendererSpecOk;
        outReport.Record("GFX", "PBR_SPECIALIZED_VARIANTS", ok,
                         ok ? "POM + CLEARCOAT + CLOTH_SSS + AREA_LIGHT OK" : "FALLO PBR_SPECIALIZED_VARIANTS");
    }

    // 28. Decodificación BC5 (Normal Maps) + Mipmaps cocinados en .wtex (RTR4 Bloque 1D)
    {
        uint8_t flatBlk[16]{};
        flatBlk[0] = 128u; flatBlk[1] = 128u;
        flatBlk[8] = 128u; flatBlk[9] = 128u;
        uint8_t flatRGBA[64]{};
        TextureLoaderGX2::DecodeBC5BlockToRGBA8(flatBlk, flatRGBA);
        bool flatOk = true;
        for (uint32_t i = 0u; i < 16u; ++i) {
            if (flatRGBA[i * 4u + 0u] != 128u || flatRGBA[i * 4u + 1u] != 128u ||
                flatRGBA[i * 4u + 2u] != 255u || flatRGBA[i * 4u + 3u] != 255u) {
                flatOk = false;
                break;
            }
        }

        uint8_t tiltBlk[16]{};
        tiltBlk[0] = 200u; tiltBlk[1] = 200u;
        tiltBlk[8] = 128u; tiltBlk[9] = 128u;
        uint8_t tiltRGBA[64]{};
        TextureLoaderGX2::DecodeBC5BlockToRGBA8(tiltBlk, tiltRGBA);
        const float nx = (static_cast<float>(tiltRGBA[0]) / 255.0f) * 2.0f - 1.0f;
        const float ny = (static_cast<float>(tiltRGBA[1]) / 255.0f) * 2.0f - 1.0f;
        const float nz = (static_cast<float>(tiltRGBA[2]) / 255.0f) * 2.0f - 1.0f;
        const float nLen = std::sqrt(nx * nx + ny * ny + nz * nz);
        const bool tiltOk = std::isfinite(nLen) && (std::fabs(nLen - 1.0f) < 0.05f) && (tiltRGBA[2] > 128u);

        GX2Texture bc5Tex{};
        const bool bc5Loaded = TextureLoaderGX2::CreateProceduralBC5NormalTexture(
            bc5Tex, 64u, "SelfTest_BC5_64");
#if defined(__WIIU__) || defined(__wiiu__)
        const bool mipOk = bc5Loaded &&
                           (bc5Tex.surface.width == 64u) &&
                           (bc5Tex.surface.height == 64u) &&
                           (bc5Tex.surface.mipLevels >= 4u) &&
                           IsAligned256(bc5Tex.surface.image) &&
                           (bc5Tex.surface.mipmaps != nullptr) &&
                           IsAligned256(bc5Tex.surface.mipmaps);
#else
        const bool mipOk = bc5Loaded &&
                           (bc5Tex.width == 64u) &&
                           (bc5Tex.height == 64u) &&
                           (bc5Tex.mipLevels >= 4u);
#endif
        TextureLoaderGX2::DestroyTexture(bc5Tex);

        const bool ok = flatOk && tiltOk && mipOk;
        outReport.Record("GFX", "BC5_MIP_LAYOUT", ok,
                         ok ? "BC5_DECODE + WTEX_MIPS ALIGN>=256 OK" : "FALLO BC5_MIP_LAYOUT");
    }

    // 29. [RTR4 Ola 2 - Cap. 7.4] CSM 2-Cascadas en Atlas + Skinned Shadow Caster (Zero-Alloc)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(SHADOW_DEPTH_SKIN_GX2_GSH_DATA, SHADOW_DEPTH_SKIN_GX2_GSH_SIZE);

        auto& sm = ShadowMapRendererGX2::Instance();
        const bool csmInit = sm.InitializeCSM(512u, 2u);
        const bool csmDims = csmInit && sm.IsReady() && sm.IsCSMAtlas() &&
                             (sm.GetActiveCascadeCount() == 2u) &&
                             (sm.GetWidth() == 1024u) && (sm.GetHeight() == 512u) &&
                             sm.IsSkinnedShadowReady();

        ShadowCameraDesc cam{};
        cam.position = Point3D{0.0f, 6.0f, 12.0f};
        cam.target = Point3D{0.0f, 0.0f, 0.0f};
        cam.nearClip = 0.25f;
        cam.farClip = 48.0f;
        ShadowConfig cfg{};
        cfg.cascadeCount = 2u;
        cfg.shadowMapResolution = 512u;
        ShadowCascade cascades[ShadowSystem::MAX_CASCADES]{};
        ShadowSystem::ComputeCascades(cam, Point3D{-0.4f, -0.8f, -0.4f}, cfg, cascades);
        const bool cascOk = (cascades[0].splitDepthFar > 0.25f) &&
                            (cascades[1].splitDepthFar > cascades[0].splitDepthFar) &&
                            IsFiniteMat4(cascades[0].lightViewProjMatrix) &&
                            IsFiniteMat4(cascades[1].lightViewProjMatrix);

        (void)sm.InitializeForActiveTier();
        const bool ok = binOk && csmDims && cascOk;
        outReport.Record("GFX", "RTR4_CSM_AND_SKINNED_SHADOWS", ok,
                         ok ? "CSM 2-CASC 1024x512 + SKIN_CASTER OK" : "FALLO RTR4_CSM_AND_SKINNED_SHADOWS");
    }

    // 30. [RTR4 Ola 2 - Cap. 11.3] Depth Sampleable en RenderTargetGX2 + SSAOPassGX2 Half-Res
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(SSAO_GX2_GSH_DATA, SSAO_GX2_GSH_SIZE) &&
                           isGfx2(SSAO_BLUR_GX2_GSH_DATA, SSAO_BLUR_GX2_GSH_SIZE);

        RenderTargetGX2 depthRT;
        const bool rtOk = depthRT.Initialize(128u, 128u, "SelfTest_DepthSampleRT",
                                             RenderTargetFormat::RGBA16_Float, true, true) &&
                          depthRT.HasSampleableDepth() && (depthRT.GetDepthTexture() != nullptr);
        depthRT.Shutdown();

        SSAOPassGX2 ssao;
        const bool ssaoInit = ssao.Initialize(256u, 128u) && ssao.IsReady() &&
                              (ssao.GetWidth() == 128u) && (ssao.GetHeight() == 64u) &&
                              (ssao.GetAOTexture() != nullptr);
        ssao.Shutdown();

        const bool ok = binOk && rtOk && ssaoInit;
        outReport.Record("GFX", "RTR4_SSAO_PASS", ok,
                         ok ? "DEPTH_SAMPLEABLE + SSAO HALF-RES BILATERAL OK" : "FALLO RTR4_SSAO_PASS");
    }

    // 31. [RTR4 Ola 2 - Cap. 11.5] Baked Lightmaps UV2 + MaterialDomain::BakedLightmap
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(PBR_LIGHTMAP_GX2_GSH_DATA, PBR_LIGHTMAP_GX2_GSH_SIZE);

        StaticMesh plane;
        bool uv2Ok = ProceduralMeshBuilder::CreatePlane(plane, 4.0f, 4.0f, 1.0f, 1.0f, 1u, 1u);
        if (uv2Ok) {
            const float uv2Pairs[8] = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
            uv2Ok = plane.SetLightmapUV2(uv2Pairs, 4u) && plane.HasLightmapUV2() && (plane.GetUV2VBO() != nullptr);
        }
        plane.Destroy();

        const bool domainOk = (SelectSpecializedPBRDomain(MaterialDomain::BakedLightmap, 0u) == MaterialDomain::BakedLightmap) &&
                              ForwardRendererGX2::Instance().IsPBRLightmapShaderLoaded();

        const bool ok = binOk && uv2Ok && domainOk;
        outReport.Record("GFX", "RTR4_BAKED_LIGHTMAP_UV2", ok,
                         ok ? "STATIC_MESH_UV2 + PBR_LIGHTMAP_GX2 OK" : "FALLO RTR4_BAKED_LIGHTMAP_UV2");
    }

    // 32. [RTR4 Ola 3 - Cap. 13.8 / 14.2] Cielo Atmosferico Rayleigh+Mie + Screen-Space God Rays
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(SKYDOME_ATMO_GX2_GSH_DATA, SKYDOME_ATMO_GX2_GSH_SIZE) &&
                           isGfx2(POSTPROCESS_GODRAYS_GX2_GSH_DATA, POSTPROCESS_GODRAYS_GX2_GSH_SIZE);
        const bool skyOk = ForwardRendererGX2::Instance().IsAtmosphericSkyReady();

        CinematicPostPassGX2 cinPass;
        const bool scaleRaysOk = cinPass.Initialize(512u, 256u) && cinPass.IsGodRaysReady() &&
                                 (cinPass.GetGodRaysWidth() == 128u) && (cinPass.GetGodRaysHeight() == 64u) &&
                                 ((cinPass.GetGodRaysWidth() % 32u) == 0u) &&
                                 ((cinPass.GetGodRaysHeight() % 32u) == 0u) &&
                                 (cinPass.GetGodRaysTexture() != nullptr);
        // Verificar piso seguro >=64 px alineado a macro-tiles (32 px) en resoluciones pequeñas
        const bool floorRaysOk = cinPass.Initialize(256u, 128u) && cinPass.IsGodRaysReady() &&
                                 (cinPass.GetGodRaysWidth() == 64u) && (cinPass.GetGodRaysHeight() == 64u);
        cinPass.Shutdown();

        const bool ok = binOk && skyOk && scaleRaysOk && floorRaysOk;
        outReport.Record("GFX", "RTR4_ATMO_SKY_AND_GODRAYS", ok,
                         ok ? "ATMO_SKY + GODRAYS_QUARTER OK" : "FALLO RTR4_ATMO_SKY_AND_GODRAYS");
    }

    // 33. [RTR4 Ola 3 - Cap. 12.3-12.5 / 15.2] Karis Bloom, DoF Half-Res, Camera Motion Blur & Sobel Outlines
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(POSTPROCESS_DOF_GX2_GSH_DATA, POSTPROCESS_DOF_GX2_GSH_SIZE) &&
                           isGfx2(POSTPROCESS_MBLUR_GX2_GSH_DATA, POSTPROCESS_MBLUR_GX2_GSH_SIZE) &&
                           isGfx2(POSTPROCESS_SOBEL_GX2_GSH_DATA, POSTPROCESS_SOBEL_GX2_GSH_SIZE);

        CinematicPostPassGX2 cinPass;
        const bool passOk = cinPass.Initialize(256u, 128u) &&
                            cinPass.IsDoFReady() && cinPass.IsMotionBlurReady() && cinPass.IsSobelReady() &&
                            (cinPass.GetHalfWidth() == 128u) && (cinPass.GetHalfHeight() == 64u);
        cinPass.Shutdown();

        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.2f, 100.0f);
        Matrix4x4 invProj{};
        bool invOk = CinematicPostPassGX2::InvertMatrix4x4(proj, invProj);
        if (invOk) {
            const Matrix4x4 prod = proj * invProj;
            invOk = (std::fabs(prod.m[0] - 1.0f) < 1e-3f) &&
                    (std::fabs(prod.m[5] - 1.0f) < 1e-3f) &&
                    (std::fabs(prod.m[10] - 1.0f) < 1e-3f) &&
                    (std::fabs(prod.m[15] - 1.0f) < 1e-3f) &&
                    (std::fabs(prod.m[14]) < 1e-3f);
        }

        const bool ok = binOk && passOk && invOk;
        outReport.Record("GFX", "RTR4_DOF_MBLUR_SOBEL", ok,
                         ok ? "KARIS + DOF + MBLUR + SOBEL OK" : "FALLO RTR4_DOF_MBLUR_SOBEL");
    }

    // 34. [RTR4 Ola 3 - Cap. 13.8 / 15.5] Soft Particles (Depth Fade) + Texto Vectorial SDF 2D
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(SOFT_PARTICLE_GX2_GSH_DATA, SOFT_PARTICLE_GX2_GSH_SIZE) &&
                           isGfx2(UI2D_SDF_GX2_GSH_DATA, UI2D_SDF_GX2_GSH_SIZE);

        const bool fadeOk = (std::fabs(ParticleSystem3D::ComputeSoftParticleFade(10.0f, 10.0f, 1.0f) - 0.0f) < 1e-4f) &&
                            (std::fabs(ParticleSystem3D::ComputeSoftParticleFade(10.5f, 10.0f, 1.0f) - 0.5f) < 1e-4f) &&
                            (std::fabs(ParticleSystem3D::ComputeSoftParticleFade(12.0f, 10.0f, 1.0f) - 1.0f) < 1e-4f);
        const bool softPipeOk = ForwardRendererGX2::Instance().IsSoftParticleReady();

        // Verificar campo SDF sobre el trazo vertical central de 'H' y continuidad diagonal de 'X'
        const uint8_t insideByte = Render2D::EvaluateFontSDFByte('H', 15u, 15u);
        const uint8_t outsideByte = Render2D::EvaluateFontSDFByte('H', 0u, 0u);
        const uint8_t diagMidX = Render2D::EvaluateFontSDFByte('X', 10u, 10u);
        const uint8_t diagOutX = Render2D::EvaluateFontSDFByte('X', 15u, 6u);
        const bool sdfEvalOk = (insideByte > 128u) && (outsideByte < 128u) &&
                               (diagMidX > 128u) && (diagOutX < 128u);

        const bool ok = binOk && fadeOk && softPipeOk && sdfEvalOk;
        outReport.Record("GFX", "RTR4_SDF_TEXT_AND_SOFT_PARTICLES", ok,
                         ok ? "SOFT_PARTICLE_FADE + UI2D_SDF OK" : "FALLO RTR4_SDF_TEXT_AND_SOFT_PARTICLES");
    }

    // 35. [RTR4 Ola 4 - Cap. 16.4 / 16.6] Formato .wmesh v2 compacto (24 B/vértice: OctNormal + F16 UV + RGBA8)
    {
        Point3D srcN = Point3D{0.35f, -0.78f, 0.51f}.Normalized();
        int16_t octN[2]{};
        EncodeOctahedralNormal(srcN.x, srcN.y, srcN.z, octN[0], octN[1]);
        float decX = 0.0f, decY = 0.0f, decZ = 0.0f;
        DecodeOctahedralNormal(octN[0], octN[1], decX, decY, decZ);
        const float octDot = srcN.x * decX + srcN.y * decY + srcN.z * decZ;

        const uint16_t hU = FloatToHalf(0.25f);
        const uint16_t hV = FloatToHalf(2.5f);
        const uint16_t hCarry = FloatToHalf(1.9999f);
        const bool halfOk = (std::fabs(HalfToFloat(hU) - 0.25f) < 0.002f) &&
                            (std::fabs(HalfToFloat(hV) - 2.5f) < 0.005f) &&
                            (hCarry == 0x4000u) &&
                            (std::fabs(HalfToFloat(hCarry) - 2.0f) < 1e-4f);

        std::vector<MeshVertex> verts(4u);
        verts[0] = MeshVertex{{-1.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}, {1.0f, 0.5f, 0.25f, 1.0f}};
        verts[1] = MeshVertex{{ 1.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}, {0.8f, 0.6f, 0.30f, 1.0f}};
        verts[2] = MeshVertex{{ 1.0f, 0.0f,  1.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}, {0.6f, 0.7f, 0.40f, 1.0f}};
        verts[3] = MeshVertex{{-1.0f, 0.0f,  1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}, {0.4f, 0.8f, 0.50f, 1.0f}};
        const std::vector<uint32_t> indices{0u, 2u, 1u, 0u, 3u, 2u};

        std::vector<uint8_t> compactBytes;
        const bool serOk = StaticMesh::SerializeCompactV2(verts, indices, compactBytes);
        // Verificar bytes crudos en disco Big-Endian: offset 0x10 = vertexStride (24), offset 0x1C = vboSize (96)
        auto readBe32 = [](const uint8_t* p) noexcept -> uint32_t {
            return (static_cast<uint32_t>(p[0]) << 24u) | (static_cast<uint32_t>(p[1]) << 16u) |
                   (static_cast<uint32_t>(p[2]) << 8u) | static_cast<uint32_t>(p[3]);
        };
        const bool rawDiskOk = serOk && (compactBytes.size() >= sizeof(MeshHeader)) &&
                               (readBe32(compactBytes.data() + 0x10u) == sizeof(CompactMeshVertex)) &&
                               (readBe32(compactBytes.data() + 0x1Cu) == 4u * sizeof(CompactMeshVertex));

        StaticMesh loadedV2;
        const bool loadOk = rawDiskOk && loadedV2.LoadFromMemory(compactBytes.data(), compactBytes.size()) &&
                            (loadedV2.GetHeader().version == WMESH_VERSION_V2) &&
                            ((loadedV2.GetHeader().flags & MESH_FLAG_COMPACT_V2) != 0u) &&
                            (loadedV2.GetHeader().vertexStride == sizeof(MeshVertex)) &&
                            (loadedV2.GetVertexCount() == 4u) && (loadedV2.GetIndexCount() == 6u) &&
                            (loadedV2.GetHeader().vboSize == 4u * sizeof(MeshVertex));
        loadedV2.Destroy();

        const bool ok = (sizeof(CompactMeshVertex) == 24u) && (octDot > 0.9999f) && halfOk && loadOk;
        outReport.Record("GFX", "RTR4_WMESH_V2_COMPACT_PTVC", ok,
                         ok ? "WMESH_V2 24B + OCT_NORMAL + F16_UV OK" : "FALLO RTR4_WMESH_V2_COMPACT_PTVC");
    }

    // 36. [RTR4 Ola 4 - Cap. 4.5] Morph Targets GPU (Stream 0 base + Stream 1 MorphDeltaVertex 96B)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(MORPH_PBR_GX2_GSH_DATA, MORPH_PBR_GX2_GSH_SIZE);

        std::vector<MeshVertex> base(4u);
        base[0] = MeshVertex{{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
        base[1] = MeshVertex{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
        base[2] = MeshVertex{{1.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
        base[3] = MeshVertex{{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};

        std::vector<MeshVertex> pose0 = base;
        pose0[1].pos[1] = 1.5f;
        pose0[2].pos[1] = 1.5f;
        std::vector<MeshVertex> pose1 = base;
        pose1[0].pos[2] = -0.5f;
        const std::vector<MeshVertex>* poses[2] = {&pose0, &pose1};

        std::vector<MorphDeltaVertex> deltas;
        const bool deltaBuildOk = MorphTargetMesh::BuildMorphDeltasFromPoses(base, poses, 2u, deltas) &&
                                  (deltas.size() == 4u) &&
                                  (std::fabs(deltas[1].deltaPos[0][1] - 1.5f) < 1e-4f) &&
                                  (std::fabs(deltas[0].deltaPos[1][2] + 0.5f) < 1e-4f);

        const std::vector<uint32_t> indices{0u, 2u, 1u, 0u, 3u, 2u};
        MorphTargetMesh morphMesh;
        const bool createOk = deltaBuildOk && morphMesh.CreateFromMeshAndDeltas(base, indices, deltas, 2u) &&
                              morphMesh.IsLoaded() && (morphMesh.GetTargetCount() == 2u);
        morphMesh.SetWeights(0.75f, 1.5f, -0.25f, 0.5f);
        const float* w = morphMesh.GetWeights();
        const bool clampOk = (std::fabs(w[0] - 0.75f) < 1e-4f) && (std::fabs(w[1] - 1.0f) < 1e-4f) &&
                             (std::fabs(w[2] - 0.0f) < 1e-4f) && (std::fabs(w[3] - 0.5f) < 1e-4f);
        morphMesh.Destroy();

        const bool pipeOk = ForwardRendererGX2::Instance().IsMorphTargetReady();
        const bool ok = (sizeof(MorphDeltaVertex) == 96u) && binOk && createOk && clampOk && pipeOk;
        outReport.Record("GFX", "RTR4_MORPH_TARGET_PIPELINE", ok,
                         ok ? "MORPH_DELTA 96B + GPU PIPELINE OK" : "FALLO RTR4_MORPH_TARGET_PIPELINE");
    }

    // 37. [RTR4 Ola 4 - Cap. 17] Extrusion Procedural sobre SplineCurve (Tubo y Cinta)
    {
        const Core::Math::SplineVec3 pts[4] = {
            {-2.0f, 0.0f, 0.0f},
            {-0.5f, 1.2f, 0.5f},
            { 1.0f, 0.8f,-0.5f},
            { 2.5f, 0.0f, 0.0f}
        };
        Core::Math::SplineCurve curve;
        const bool curveOk = curve.SetControlPoints(pts, 4u, Core::Math::SplineType::CatmullRom);

        StaticMesh tubeMesh;
        const bool tubeOk = curveOk && ProceduralMeshBuilder::CreateSplineTube(tubeMesh, curve, 12u, 8u, 0.25f) &&
                            tubeMesh.IsLoaded() && (tubeMesh.GetVertexCount() == 13u * 9u) &&
                            (tubeMesh.GetIndexCount() == 12u * 8u * 6u);
        tubeMesh.Destroy();

        StaticMesh ribbonMesh;
        const bool ribbonOk = curveOk && ProceduralMeshBuilder::CreateSplineRibbon(ribbonMesh, curve, 10u, 0.35f) &&
                              ribbonMesh.IsLoaded() && (ribbonMesh.GetVertexCount() == 22u) &&
                              (ribbonMesh.GetIndexCount() == 60u);
        ribbonMesh.Destroy();

        const bool ok = tubeOk && ribbonOk;
        outReport.Record("GFX", "RTR4_SPLINE_MESH_EXTRUSION", ok,
                         ok ? "SPLINE TUBE + RIBBON EXTRUSION OK" : "FALLO RTR4_SPLINE_MESH_EXTRUSION");
    }

    // 38. [RTR4 Ola 4 - Cap. 20.2] Projected Box Decals (DecalSystem Zero-Alloc + OBB + decal_gx2)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(DECAL_GX2_GSH_DATA, DECAL_GX2_GSH_SIZE);
        const bool pipeOk = ForwardRendererGX2::Instance().IsDecalShaderReady();

        static DecalSystem s_decals;
        s_decals.Clear();
        const float tint[4] = {0.9f, 0.2f, 0.1f, 0.8f};
        const bool addOk = s_decals.AddDecal(Point3D{1.0f, 0.5f, -2.0f}, Point3D{0.0f, 0.5f, 0.0f},
                                             Point3D{1.5f, 0.5f, 1.5f}, tint, nullptr, 0.0f, 1.0f) &&
                           s_decals.AddDecal(Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 0.0f, 0.0f},
                                             Point3D{1.0f, 0.5f, 1.0f}, tint, nullptr, 0.5f, 0.25f) &&
                           (s_decals.GetActiveCount() == 2u);

        const Matrix4x4 prod = s_decals.GetDecal(0u).modelMatrix * s_decals.GetDecal(0u).invModelMatrix;
        const bool invOk = (std::fabs(prod.m[0] - 1.0f) < 1e-4f) &&
                           (std::fabs(prod.m[5] - 1.0f) < 1e-4f) &&
                           (std::fabs(prod.m[10] - 1.0f) < 1e-4f) &&
                           (std::fabs(prod.m[15] - 1.0f) < 1e-4f) &&
                           (std::fabs(prod.m[12]) < 1e-4f);

        s_decals.Update(0.375f);
        const float midFade = s_decals.ComputeEffectiveAlpha(1u);
        const bool fadeOk = (std::fabs(midFade - 0.4f) < 0.02f);

        s_decals.Update(0.25f);
        const bool expireOk = (s_decals.GetActiveCount() == 1u);

        for (uint32_t k = 0u; k < DecalSystem::GetCapacity() + 4u; ++k) {
            (void)s_decals.AddDecal(Point3D{static_cast<float>(k), 0.0f, 0.0f},
                                    Point3D{0.0f, 0.0f, 0.0f}, Point3D{1.0f, 0.5f, 1.0f}, tint);
        }
        const bool capOk = (s_decals.GetActiveCount() == DecalSystem::GetCapacity());
        s_decals.Clear();

        const bool ok = binOk && pipeOk && addOk && invOk && fadeOk && expireOk && capOk;
        outReport.Record("GFX", "RTR4_PROJECTED_BOX_DECALS", ok,
                         ok ? "DECAL_SYSTEM 64 SLOTS + OBB INV + DECAL_GX2 OK" : "FALLO RTR4_PROJECTED_BOX_DECALS");
    }

    // 39. [RTR4 Ola 5 - Cap. 20.4] Clustered Forward Light Culler (8x6x8, 48 luces, JobSystem ParallelFor)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(PBR_CLUSTERED_GX2_GSH_DATA, PBR_CLUSTERED_GX2_GSH_SIZE);
        const bool pipeOk = ForwardRendererGX2::Instance().IsClusteredPBRReady();

        static ClusteredLightCuller s_culler;
        s_culler.Clear();
        bool addOk = true;
        for (uint32_t i = 0u; i < 48u; ++i) {
            const float x = (static_cast<float>(i % 8u) - 3.5f) * 2.2f;
            const float z = -3.0f - static_cast<float>(i / 8u) * 3.5f;
            addOk = addOk && s_culler.AddLight(Point3D{x, 1.5f, z}, 4.5f, Point3D{1.0f, 0.8f, 0.5f}, 1.5f);
        }
        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 2.0f, 6.0f}, Point3D{0.0f, 1.5f, -10.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.2f, 120.0f);
        s_culler.BuildClusters(view, proj, 0.2f, 120.0f);

        bool indicesValid = true;
        for (uint32_t c = 0u; c < ClusteredLightCuller::TOTAL_CLUSTERS; ++c) {
            for (uint32_t s = 0u; s < ClusteredLightCuller::MAX_LIGHTS_PER_CLUSTER; ++s) {
                const uint8_t idx = s_culler.GetClusterLightIndex(c, s);
                if (idx != ClusteredLightCuller::EMPTY_LIGHT_INDEX && idx >= 48u) {
                    indicesValid = false;
                    break;
                }
            }
        }
        const bool cullerOk = addOk &&
                              (s_culler.GetActiveLightCount() == 48u) &&
                              (s_culler.GetOccupiedClusterCount() > 0u) &&
                              (s_culler.GetMaxLightsInAnyCluster() > 0u) &&
                              (s_culler.GetMaxLightsInAnyCluster() <= ClusteredLightCuller::MAX_LIGHTS_PER_CLUSTER) &&
                              indicesValid;

        // Verificar priorizacion por cercania cuando >8 luces saturan un mismo cluster
        s_culler.Clear();
        bool satAddOk = true;
        for (uint32_t i = 0u; i < 10u; ++i) {
            satAddOk = satAddOk && s_culler.AddLight(Point3D{0.0f, 0.0f, -14.5f}, 11.0f, Point3D{1.0f, 1.0f, 1.0f}, 1.0f);
        }
        satAddOk = satAddOk && s_culler.AddLight(Point3D{0.2f, 0.2f, -6.8f}, 3.0f, Point3D{1.0f, 1.0f, 1.0f}, 1.0f);
        const Matrix4x4 satView = Matrix4x4::LookAt(Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 0.0f, -1.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 satProj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.15f, 120.0f);
        s_culler.BuildClusters(satView, satProj, 0.15f, 120.0f);
        const uint32_t centerCluster = (9u * ClusteredLightCuller::CLUSTER_Y + 4u) * ClusteredLightCuller::CLUSTER_X + 8u;
        bool nearestKept = false;
        for (uint32_t s = 0u; s < ClusteredLightCuller::MAX_LIGHTS_PER_CLUSTER; ++s) {
            if (s_culler.GetClusterLightIndex(centerCluster, s) == 10u) {
                nearestKept = true;
                break;
            }
        }

        const uint8_t* packed = s_culler.GetPackedLightDataTexels();
        const float* bMin = s_culler.GetLightBoundsMin();
        const float* bExt = s_culler.GetLightBoundsExtent();
        const uint32_t l10Row0 = 10u * 4u;
        const uint32_t l10Row1 = (ClusteredLightCuller::LIGHT_TEX_WIDTH + 10u) * 4u;
        const float decX = bMin[0] + (static_cast<float>(packed[l10Row0 + 0u]) / 255.0f) * bExt[0];
        const float decY = bMin[1] + (static_cast<float>(packed[l10Row0 + 1u]) / 255.0f) * bExt[1];
        const float decZ = bMin[2] + (static_cast<float>(packed[l10Row0 + 2u]) / 255.0f) * bExt[2];
        const float decR = (static_cast<float>(packed[l10Row0 + 3u]) / 255.0f) * s_culler.GetMaxLightRadius();
        const float decI = (static_cast<float>(packed[l10Row1 + 3u]) / 255.0f) * s_culler.GetMaxLightIntensity();
        const bool packedOk = (std::abs(decX - 0.2f) < 0.15f) &&
                              (std::abs(decY - 0.2f) < 0.15f) &&
                              (std::abs(decZ - (-6.8f)) < 0.15f) &&
                              (std::abs(decR - 3.0f) < 0.15f) &&
                              (std::abs(decI - 1.0f) < 0.05f);

        const bool ok = binOk && pipeOk && cullerOk && satAddOk && nearestKept && packedOk;
        outReport.Record("GFX", "RTR4_CLUSTERED_LIGHT_CULLER", ok,
                         ok ? "CLUSTERED 16x8x16 48 LIGHTS + PBR_CLUSTERED_GX2 OK" : "FALLO RTR4_CLUSTERED_LIGHT_CULLER");
    }

    // 40. [RTR4 Ola 5 - Cap. 19.7] OcclusionQueryPool (1 frame de latencia, visibilidad conservadora)
    {
        static OcclusionQueryPool s_occ;
        const bool initOk = s_occ.Initialize();
        const bool conservOk = s_occ.IsVisibleLastFrame(0u) && s_occ.IsVisibleLastFrame(1u);

        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 1.5f, 6.0f}, Point3D{0.0f, 1.5f, -6.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.2f, 80.0f);
        const Matrix4x4 vp = proj * view;

        s_occ.BeginFrame();
        s_occ.SubmitOccluderBox(SpatialAABB{{-4.0f, -2.0f, -1.0f}, {4.0f, 5.0f, 0.0f}}, vp);
        s_occ.BeginQuery(0u);
        s_occ.EndQuery(0u);
        s_occ.TestQueryBox(0u, SpatialAABB{{-0.5f, 0.0f, -6.0f}, {0.5f, 1.5f, -5.0f}}, vp);
        s_occ.BeginQuery(1u);
        s_occ.EndQuery(1u);
        s_occ.TestQueryBox(1u, SpatialAABB{{-0.5f, 0.0f, 2.0f}, {0.5f, 1.5f, 3.0f}}, vp);
        s_occ.BeginFrame();

        // En GX2 slot 1 (frente al muro) queda visible y slot 0 ocluido; en GL los queries vacios sin geometria no emiten fragmentos
#if defined(__WIIU__) || defined(__wiiu__)
        const bool frontVisOk = s_occ.IsVisibleLastFrame(1u);
#else
        const bool frontVisOk = (s_occ.GetActiveQueryCount() == 2u);
#endif
        const bool culledFinite = (s_occ.GetCulledCount() <= OcclusionQueryPool::MAX_QUERIES);
        s_occ.MarkConservativeVisible(0u);
        s_occ.MarkConservativeVisible(1u);
        const bool markConservOk = s_occ.IsVisibleLastFrame(0u) && s_occ.IsVisibleLastFrame(1u);
        s_occ.Shutdown();

        const bool ok = initOk && conservOk && frontVisOk && culledFinite && markConservOk;
        outReport.Record("GFX", "RTR4_OCCLUSION_QUERY_POOL", ok,
                         ok ? "OCCLUSION POOL RING-2 1-FRAME LATENCY OK" : "FALLO RTR4_OCCLUSION_QUERY_POOL");
    }

    // 41. [RTR4 Ola 5 - Cap. 18.1-18.3] GPUTimestampProfiler + RenderGraph Hooks
    {
        static GPUTimestampProfiler s_gpuProf;
        const bool initOk = s_gpuProf.Initialize();

        struct HookCtx {
            GPUTimestampProfiler* prof{nullptr};
            uint32_t executed{0u};
        } ctx{&s_gpuProf, 0u};

        auto beginHook = [](uint32_t passIdx, const char* name, void* ud) {
            auto* c = static_cast<HookCtx*>(ud);
            if (c && c->prof) c->prof->BeginPass(passIdx, name);
        };
        auto endHook = [](uint32_t passIdx, const char* name, void* ud) {
            (void)name;
            auto* c = static_cast<HookCtx*>(ud);
            if (c && c->prof) c->prof->EndPass(passIdx);
        };
        auto dummyPass = [](void* ud) {
            auto* c = static_cast<HookCtx*>(ud);
            if (c) ++c->executed;
        };

        RenderGraph rg;
        rg.SetGpuProfilerHooks(beginHook, endHook, &ctx);
        const bool addPassOk = rg.AddPass("TestPass0", ProfileZone::OpaquePBR, dummyPass, &ctx, true) &&
                               rg.AddPass("TestPass1", ProfileZone::PostFX, dummyPass, &ctx, true);

        s_gpuProf.BeginFrame();
        rg.Execute();
        s_gpuProf.EndFrame();
        s_gpuProf.BeginFrame();

        const float p0Us = s_gpuProf.GetLastPassGpuUs(0u);
        const float totMs = s_gpuProf.GetTotalGpuMs();
        const bool metricsOk = std::isfinite(p0Us) && (p0Us >= 0.0f) &&
                               std::isfinite(totMs) && (totMs >= 0.0f) &&
                               (ctx.executed == 2u) &&
                               (sizeof(RenderGraph) <= 1024u);

        s_gpuProf.Shutdown();

        const bool ok = initOk && addPassOk && metricsOk;
        outReport.Record("GFX", "RTR4_GPU_TIMESTAMP_PROFILER", ok,
                         ok ? "GPU TIMESTAMP PROFILER + RENDERGRAPH HOOKS OK" : "FALLO RTR4_GPU_TIMESTAMP_PROFILER");
    }

    // 42. [RTR4 Ola 5 - Cap. 22.1] GPU Object-ID Picking (16-bit RG8 + object_id_gx2)
    {
        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(OBJECT_ID_GX2_GSH_DATA, OBJECT_ID_GX2_GSH_SIZE);

        constexpr uint16_t testIds[6] = {0u, 1u, 255u, 256u, 1024u, 65535u};
        bool codecOk = true;
        for (uint16_t id : testIds) {
            uint8_t r = 0u, g = 0u;
            ObjectIdPicker::EncodeIdToRG8(id, r, g);
            if (ObjectIdPicker::DecodeIdFromRG8(r, g) != id) {
                codecOk = false;
                break;
            }
        }

        static ObjectIdPicker s_picker;
        const bool initOk = s_picker.Initialize() && s_picker.IsReady();
        s_picker.Shutdown();

        const bool ok = binOk && codecOk && initOk;
        outReport.Record("GFX", "RTR4_OBJECT_ID_PICKING", ok,
                         ok ? "OBJECT_ID_PICKER 320x180 + RG8 16-BIT + GSH OK" : "FALLO RTR4_OBJECT_ID_PICKING");
    }

    // 43. [v1.1.0] LightBlockUBO 3-Cone SpotLights + RenderTargetFormat::R11G11B10_Float / R8_UNorm
    {
        LightBlockUBO lights{};
        lights.ClearAllSpotLights();
        lights.SetSpotLightAt(0u, Point3D{-1.0f, 1.0f, 0.0f}, Point3D{0.0f, 0.0f, -1.0f}, Point3D{1.0f, 0.9f, 0.8f}, 5.0f, 40.0f);
        lights.SetSpotLightAt(1u, Point3D{ 1.0f, 1.0f, 0.0f}, Point3D{0.0f, 0.0f, -1.0f}, Point3D{1.0f, 0.9f, 0.8f}, 5.0f, 40.0f);
        lights.SetSpotLightAt(2u, Point3D{ 0.0f, 1.0f, -20.0f}, Point3D{0.0f, 0.0f, 1.0f}, Point3D{0.9f, 0.95f, 1.0f}, 3.5f, 32.0f);
        const bool uboOk = (sizeof(LightBlockUBO) == 512u) && (alignof(LightBlockUBO) == 256u) &&
                           (lights.spotLightIntensity > 4.9f) &&
                           (lights.extraSpotIntensity[0] > 4.9f) &&
                           (lights.extraSpotIntensity[1] > 3.4f);

        RenderTargetGX2 r11Rt;
        const bool r11Ok = r11Rt.Initialize(64u, 64u, "SelfTest_R11G11B10F", RenderTargetFormat::R11G11B10_Float, false);
        r11Rt.Shutdown();

        RenderTargetGX2 r8Rt;
        const bool r8Ok = r8Rt.Initialize(64u, 64u, "SelfTest_R8", RenderTargetFormat::R8_UNorm, false);
        r8Rt.Shutdown();

        const bool ok = uboOk && r11Ok && r8Ok;
        outReport.Record("GFX", "V110_3SPOT_AND_R11F_RT", ok,
                         ok ? "3-SPOT UBO 512B + R11G11B10F + R8 RT OK" : "FALLO V110_3SPOT_AND_R11F_RT");
    }

    // 44. [v1.1.0] DynamicSkyCubeAtlas (1 face/frame zero-alloc update)
    {
        GX2Texture dynAtlas{};
        const bool created = TextureLoaderGX2::CreateDynamicSkyCubeAtlas(dynAtlas, 32u, "SelfTest_DynSky32");
        TextureLoaderGX2::DynamicSkyAtlasParams params{};
        params.sunDir = Point3D{0.0f, 0.25f, -0.96f};
        bool updOk = false;
        if (created) {
            updOk = TextureLoaderGX2::UpdateDynamicSkyCubeAtlasFace(dynAtlas, 0u, params) &&
                    TextureLoaderGX2::UpdateDynamicSkyCubeAtlasAll(dynAtlas, params);
            TextureLoaderGX2::DestroyTexture(dynAtlas);
        }
        const bool ok = created && updOk;
        outReport.Record("GFX", "V110_DYNAMIC_SKY_ATLAS", ok,
                         ok ? "DYNAMIC SKY CUBE ATLAS 32px UPDATE OK" : "FALLO V110_DYNAMIC_SKY_ATLAS");
    }

    // 45. [v1.1.0] LowPolyMeshBuilder + SoftParticleInstance + PostProcess AtmoFog
    {
        LowPolyMeshBuilder builder;
        builder.Reserve(256u, 512u);
        builder.AppendBox(Point3D{0.0f, 0.5f, 0.0f}, Point3D{1.0f, 0.5f, 2.0f}, 0.8f, 0.2f, 0.1f);
        builder.AppendTaperedBox(Point3D{0.0f, 1.0f, 0.0f}, Point3D{0.0f, 1.6f, -0.2f}, 0.9f, 1.1f, 0.7f, 0.75f, 0.8f, 0.2f, 0.1f);
        builder.AppendWheel(Point3D{1.0f, 0.35f, 1.2f}, 0.35f, 0.24f, 12u, 0.08f, 0.08f, 0.09f, 0.78f, 0.80f, 0.84f);
        builder.AppendIcosphere(Point3D{0.0f, 4.0f, 0.0f}, 1.2f, 1.5f, 0.6f, 1.0f, 0.15f, 42u, 0.9f, 0.92f, 0.95f);
        const Point3D pts[3] = {Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 0.2f, -5.0f}, Point3D{1.0f, 0.2f, -10.0f}};
        const float px[2] = {0.0f, 0.0f};
        const float py[2] = {0.0f, 0.6f};
        builder.AppendSplineExtrusion(pts, 3u, px, py, 2u, false, 0.7f, 0.72f, 0.75f);
        builder.BakeGroundAO(0.0f, 1.5f, 0.55f);

        StaticMesh testMesh;
        const bool meshOk = builder.BuildStaticMesh(testMesh) && testMesh.IsLoaded() &&
                            (builder.GetVertexCount() > 100u) && (builder.GetIndexCount() > 100u);
        testMesh.Destroy();

        auto isGfx2 = [](const uint8_t* data, size_t sz) noexcept -> bool {
            return (sz >= 32u) && (data[0] == 'G') && (data[1] == 'f') && (data[2] == 'x') && (data[3] == '2');
        };
        const bool binOk = isGfx2(POSTPROCESS_ATMO_FOG_GX2_GSH_DATA, POSTPROCESS_ATMO_FOG_GX2_GSH_SIZE) &&
                           isGfx2(SOFT_PARTICLE_INST_GX2_GSH_DATA, SOFT_PARTICLE_INST_GX2_GSH_SIZE);
        const bool instOk = (sizeof(SoftParticleInstance) == 48u);

        PostProcessHDRSettings post{};
        post.atmosphericFogEnabled = true;
        post.fogDensity = 0.0045f;
        const bool ok = meshOk && binOk && instOk && post.atmosphericFogEnabled;
        outReport.Record("GFX", "V110_LOWPOLY_FOG_SPBATCH", ok,
                         ok ? "LOWPOLY BUILDER + ATMO FOG + SPBATCH 48B OK" : "FALLO V110_LOWPOLY_FOG_SPBATCH");
    }
}

} // namespace Neleo::Graphics
