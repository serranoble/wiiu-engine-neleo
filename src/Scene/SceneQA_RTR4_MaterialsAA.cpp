#include "Scene/SceneQA_RTR4_MaterialsAA.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/Window.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/RenderGraph.hpp"
#include "Graphics/Mesh/ProceduralMeshBuilder.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/Color.hpp"
#include "Input/InputManager.hpp"
#include "Audio/AudioManager.hpp"
#include <cmath>
#include <cstdio>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/surface.h>
#endif

namespace Neleo {

namespace {
constexpr uint32_t kLutModeCount = 5u;
} // namespace

void SceneQA_RTR4_MaterialsAA::OnQAEnter() {
    SetDefaultCamera(Point3D{0.0f, 3.0f, 10.6f}, 0.0f, -0.14f);

    m_lutMode = 2u; // WarmCinematic activo por defecto para visibilidad inmediata
    m_areaLightEnabled = true;
    m_animTime = 0.0f;

    m_settings = Graphics::PostProcessHDRSettings{};
    m_settings.toneMap = Graphics::ToneMapOperator::NoneClamp;
    m_settings.exposure = 1.0f;
    m_settings.bloomThreshold = 1.05f;
    m_settings.bloomIntensity = 0.72f;
    m_settings.vignetteStrength = 0.25f;
    m_settings.bloomEnabled = true;
    m_settings.gammaEnabled = false;
    m_settings.fxaaEnabled = true;
    m_settings.lutEnabled = true;
    m_settings.lutStrength = 1.0f;
    m_settings.lutPreset = Graphics::ColorLUTPreset::WarmCinematic;

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 42.0f, 28.0f, 10.0f, 7.0f, 4u, 4u, 0.30f, 0.32f, 0.36f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_wallMesh, 1.0f, 1.0f, 0.85f, 0.82f, 0.78f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_sphereMesh, 1.05f, 32u, 22u, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_skyboxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_orbMesh, 0.36f, 20u, 14u, 1.0f, 0.95f, 0.85f);

    m_skyAtlasLoaded = Graphics::TextureLoaderGX2::CreateProceduralSkyCubeAtlas(
        m_skyAtlasTex, 128u, "QA_G12_SkyAtlas");
    m_reliefLoaded = Graphics::TextureLoaderGX2::CreateProceduralReliefTexture(
        m_reliefTex, 256u, "QA_G12_Relief");
    m_bc5Loaded = Graphics::TextureLoaderGX2::CreateProceduralBC5NormalTexture(
        m_bc5NormTex, 128u, "QA_G12_BC5Norm");

    (void)m_postFX.InitializeForActiveTier();
}

void SceneQA_RTR4_MaterialsAA::OnQAExit() {
    WaitForGpuIdleSafe();
    m_postFX.Shutdown();

    if (m_skyAtlasLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_skyAtlasTex);
        m_skyAtlasLoaded = false;
    }
    if (m_reliefLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_reliefTex);
        m_reliefLoaded = false;
    }
    if (m_bc5Loaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_bc5NormTex);
        m_bc5Loaded = false;
    }

    m_floorMesh.Destroy();
    m_wallMesh.Destroy();
    m_sphereMesh.Destroy();
    m_skyboxMesh.Destroy();
    m_orbMesh.Destroy();

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

const char* SceneQA_RTR4_MaterialsAA::GetLUTLabel() const noexcept {
    switch (m_lutMode) {
        case 0u: return "OFF";
        case 1u: return "NEUTRAL";
        case 2u: return "WARM CINEMA";
        case 3u: return "COOL NOIR";
        case 4u: return "VIVID";
        default: return "OFF";
    }
}

void SceneQA_RTR4_MaterialsAA::OnQAUpdate(float dt) {
    m_animTime += dt;

    bool lutPrev = false;
    bool lutNext = false;
    bool toggleFxaa = false;
    bool toggleArea = false;
    bool toggleBloom = false;

    for (size_t p = 0; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::DPadLeft))  lutPrev = true;
        if (pad.WasJustPressed(VirtualButton::DPadRight)) lutNext = true;
        if (pad.WasJustPressed(VirtualButton::DPadUp) ||
            pad.WasJustPressed(VirtualButton::DPadDown))  toggleFxaa = true;
        if (pad.WasJustPressed(VirtualButton::X))         toggleArea = true;
        if (pad.WasJustPressed(VirtualButton::A))         toggleBloom = true;
    }

    if (lutPrev || lutNext) {
        AudioManager::Instance().PlayClick();
        m_lutMode = lutPrev ? ((m_lutMode + kLutModeCount - 1u) % kLutModeCount)
                            : ((m_lutMode + 1u) % kLutModeCount);
        m_settings.lutEnabled = (m_lutMode > 0u);
        m_settings.lutStrength = m_settings.lutEnabled ? 1.0f : 0.0f;
        if (m_lutMode > 0u) {
            m_settings.lutPreset = static_cast<Graphics::ColorLUTPreset>(m_lutMode - 1u);
        }
    }
    if (toggleFxaa) {
        AudioManager::Instance().PlayClick();
        m_settings.fxaaEnabled = !m_settings.fxaaEnabled;
    }
    if (toggleArea) {
        AudioManager::Instance().PlayClick();
        m_areaLightEnabled = !m_areaLightEnabled;
    }
    if (toggleBloom) {
        AudioManager::Instance().PlayClick();
        m_settings.bloomEnabled = !m_settings.bloomEnabled;
    }
}

void SceneQA_RTR4_MaterialsAA::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    auto& renderer = ForwardRendererGX2::Instance();
    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();

    const Point3D& cam = GetCameraPos();

    lights.SetDirectionalLight(Point3D{0.42f, 0.72f, 0.55f}, Point3D{0.92f, 0.90f, 0.85f}, 48.0f);
    lights.ClearPointLights();
    lights.ClearSpotLight();

    const Point3D areaPos{
        std::sin(m_animTime * 0.85f) * 6.4f,
        3.25f + std::cos(m_animTime * 1.15f) * 0.45f,
        1.15f
    };
    if (m_areaLightEnabled) {
        lights.SetSphereAreaLight(areaPos, 1.35f, Point3D{1.0f, 0.90f, 0.72f}, 5.5f);
    } else {
        lights.ClearAreaLight();
    }

    bool hdrPassActive = false;
    if (m_postFX.IsReady() && m_postFX.BeginHDRScenePass(0.03f, 0.04f, 0.07f, 1.0f)) {
        renderer.SetDepthPrePassEnabled(true);
        hdrPassActive = true;
    }

    GX2Texture* activeCube = m_skyAtlasLoaded ? &m_skyAtlasTex : nullptr;

    // 1. Suelo PBR base con albedo mate para contrastar reflejos y area light
    {
        MaterialPropertyBlock floorMat{};
        floorMat.diffuseTexture = m_reliefLoaded ? &m_reliefTex : nullptr;
        floorMat.envCubeMap = activeCube;
        floorMat.ubo.albedoTint[0] = 0.34f;
        floorMat.ubo.albedoTint[1] = 0.36f;
        floorMat.ubo.albedoTint[2] = 0.42f;
        floorMat.ubo.materialParams[0] = 0.25f; // IBL sutil en suelo
        floorMat.ubo.materialParams[1] = m_reliefLoaded ? 1.0f : 0.0f;
        floorMat.ubo.materialParams[2] = 1.4f;
        floorMat.ubo.materialParams[3] = 0.24f;
        floorMat.ubo.pbrParams[0] = 0.62f;
        floorMat.ubo.pbrParams[1] = 0.04f;
        floorMat.ubo.pbrParams[2] = 1.0f;
        renderer.SubmitStaticMeshPBR(m_floorMesh, Matrix4x4::Translation(0.0f, 0.0f, -1.5f), floorMat, 0u);
    }

    const Quaternion slowSpin = Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, m_animTime * 0.35f);

    // Estacion 1 (Izq): Parallax Occlusion Mapping (POM 6-tap) con relieve procedural
    {
        MaterialPropertyBlock pomMat{};
        pomMat.domain = MaterialDomain::ParallaxPOM;
        pomMat.diffuseTexture = m_reliefLoaded ? &m_reliefTex : nullptr;
        pomMat.envCubeMap = activeCube;
        pomMat.ubo.albedoTint[0] = 0.90f;
        pomMat.ubo.albedoTint[1] = 0.84f;
        pomMat.ubo.albedoTint[2] = 0.76f;
        pomMat.ubo.materialParams[0] = 0.35f;
        pomMat.ubo.materialParams[1] = m_reliefLoaded ? 1.0f : 0.0f;
        pomMat.ubo.materialParams[2] = 2.6f;
        pomMat.ubo.materialParams[3] = 0.28f;
        pomMat.ubo.pbrParams[0] = 0.44f;
        pomMat.ubo.pbrParams[1] = 0.08f;
        pomMat.ubo.pbrParams[2] = 2.0f;
        pomMat.ubo.pomSssParams[0] = 0.045f; // heightScale
        pomMat.ubo.pomSssParams[1] = 6.0f;   // steps
        const Matrix4x4 m = Matrix4x4::FromTRS(Point3D{-5.4f, 1.9f, -1.6f}, slowSpin, Point3D{2.2f, 2.5f, 2.2f});
        renderer.SubmitStaticMeshPBR(m_wallMesh, m, pomMat, 0u);
    }

    // Estacion 2 (Centro-Izq): Clearcoat Dual-Lobe (barniz IOR 1.5 sobre carmesí metálico)
    {
        MaterialPropertyBlock ccMat{};
        ccMat.domain = MaterialDomain::Clearcoat;
        ccMat.envCubeMap = activeCube;
        ccMat.ubo.albedoTint[0] = 0.88f;
        ccMat.ubo.albedoTint[1] = 0.12f;
        ccMat.ubo.albedoTint[2] = 0.16f;
        ccMat.ubo.materialParams[0] = 1.0f;
        ccMat.ubo.materialParams[1] = 0.0f;
        ccMat.ubo.materialParams[3] = 0.25f;
        ccMat.ubo.pbrParams[0] = 0.52f;
        ccMat.ubo.pbrParams[1] = 0.85f;
        ccMat.ubo.advancedPbrParams[0] = 1.0f;  // clearcoatIntensity
        ccMat.ubo.advancedPbrParams[1] = 0.09f; // clearcoatRoughness
        renderer.SubmitStaticMeshPBR(
            m_sphereMesh,
            Matrix4x4::Translation(-1.8f, 1.9f, -1.6f),
            ccMat,
            0u);
    }

    // Estacion 3 (Centro-Der): Cloth / Tela + Subsurface Wrap (Charlie Sheen + Wrap SSS)
    {
        MaterialPropertyBlock clothMat{};
        clothMat.domain = MaterialDomain::ClothSSS;
        clothMat.envCubeMap = activeCube;
        clothMat.ubo.albedoTint[0] = 0.18f;
        clothMat.ubo.albedoTint[1] = 0.26f;
        clothMat.ubo.albedoTint[2] = 0.68f;
        clothMat.ubo.materialParams[0] = 0.45f;
        clothMat.ubo.materialParams[1] = 0.0f;
        clothMat.ubo.materialParams[3] = 0.30f;
        clothMat.ubo.pbrParams[0] = 0.82f;
        clothMat.ubo.pbrParams[1] = 0.0f;
        clothMat.ubo.advancedPbrParams[2] = 0.95f; // sheenIntensity
        clothMat.ubo.advancedPbrParams[3] = 0.88f; // subsurfaceStrength
        clothMat.ubo.pomSssParams[2] = 0.92f;      // sssTintR
        clothMat.ubo.pomSssParams[3] = 0.36f;      // sssTintG
        renderer.SubmitStaticMeshPBR(
            m_sphereMesh,
            Matrix4x4::Translation(1.8f, 1.9f, -1.6f),
            clothMat,
            0u);
    }

    // Estacion 4 (Der): StandardPBR con Mapa Normal BC5 (.wtex mipmaps) + Split-Sum BRDF LUT + Specular AA
    {
        MaterialPropertyBlock bc5Mat{};
        bc5Mat.domain = MaterialDomain::StandardPBR;
        bc5Mat.diffuseTexture = m_bc5Loaded ? &m_bc5NormTex : nullptr;
        bc5Mat.envCubeMap = activeCube;
        bc5Mat.ubo.albedoTint[0] = 0.90f;
        bc5Mat.ubo.albedoTint[1] = 0.70f;
        bc5Mat.ubo.albedoTint[2] = 0.40f;
        bc5Mat.ubo.materialParams[0] = 1.0f;
        bc5Mat.ubo.materialParams[1] = m_bc5Loaded ? 2.0f : 0.0f; // 2.0 = tangent-space normal map (BC5)
        bc5Mat.ubo.materialParams[2] = 1.0f;
        bc5Mat.ubo.materialParams[3] = 0.26f;
        bc5Mat.ubo.pbrParams[0] = 0.26f;
        bc5Mat.ubo.pbrParams[1] = 0.88f;
        bc5Mat.ubo.pbrParams[2] = 1.0f;
        renderer.SubmitStaticMeshPBR(
            m_sphereMesh,
            Matrix4x4::FromTRS(Point3D{5.4f, 1.9f, -1.6f}, slowSpin.Conjugate(), Point3D{1.0f, 1.0f, 1.0f}),
            bc5Mat,
            0u);
    }

    // Estacion 5: Orbe guía HDR para la luz de área esférica
    if (m_areaLightEnabled) {
        MaterialPropertyBlock orbMat{};
        orbMat.ubo.albedoTint[0] = 1.0f;
        orbMat.ubo.albedoTint[1] = 0.90f;
        orbMat.ubo.albedoTint[2] = 0.72f;
        orbMat.ubo.materialParams[1] = 0.0f;
        orbMat.ubo.materialParams[3] = 1.0f;
        orbMat.ubo.pbrParams[3] = 3.8f; // Emisivo HDR para Bloom
        renderer.SubmitStaticMeshPBR(
            m_orbMesh,
            Matrix4x4::Translation(areaPos.x, areaPos.y, areaPos.z),
            orbMat,
            7u);
    }

    // Skybox infinito centrado en la cámara para contexto IBL
    if (activeCube) {
        MaterialPropertyBlock skyMat{};
        skyMat.envCubeMap = activeCube;
        skyMat.depthTest = true;
        skyMat.depthWrite = false;
        skyMat.backfaceCull = false;
        const Matrix4x4 skyModel = Matrix4x4::Translation(cam.x, cam.y, cam.z) *
                                   Matrix4x4::Scale(120.0f, 120.0f, 120.0f);
        renderer.SubmitStaticMeshPBR(m_skyboxMesh, skyModel, skyMat, 6u);
    }

    renderer.FlushRenderQueue();

    if (hdrPassActive) {
        struct PostFXPassCtx {
            Graphics::PostProcessHDRGX2* postFX;
            const Graphics::PostProcessHDRSettings* settings;
        };
        PostFXPassCtx ctx{&m_postFX, &m_settings};

        RenderGraph postGraph;
        (void)postGraph.AddPass(
            "G12_HDR_FXAA_LUT",
            ProfileZone::PostFX,
            [](void* rawCtx) {
                auto* c = static_cast<PostFXPassCtx*>(rawCtx);
#if defined(__WIIU__) || defined(__wiiu__)
                c->postFX->EndHDRScenePassAndCompose(
                    *c->settings,
                    static_cast<GX2ContextState*>(Window::GetActiveNativeContextState()),
                    static_cast<GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer()),
                    static_cast<GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer()),
                    1280u, 720u);
#else
                c->postFX->EndHDRScenePassAndCompose(*c->settings, nullptr, nullptr, nullptr, 1280u, 720u);
#endif
            },
            &ctx,
            true);
        postGraph.Execute();
    }
}

void SceneQA_RTR4_MaterialsAA::OnQARenderHUD() {
    Render2D::DrawBox(18, 92, 1244, 126, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    unsigned bc5Mips = 0u;
    if (m_bc5Loaded) {
#if defined(__WIIU__) || defined(__wiiu__)
        bc5Mips = static_cast<unsigned>(m_bc5NormTex.surface.mipLevels);
#else
        bc5Mips = static_cast<unsigned>(m_bc5NormTex.mipLevels);
#endif
    }

    char line1[128];
    char line2[128];
    std::snprintf(line1, sizeof(line1), NELEO_LOC_CSTR("qag12.line1"),
                  m_settings.fxaaEnabled ? "ON" : "OFF",
                  GetLUTLabel(),
                  m_settings.bloomEnabled ? "ON" : "OFF");
    std::snprintf(line2, sizeof(line2), NELEO_LOC_CSTR("qag12.line2"),
                  m_areaLightEnabled ? "ON (R=1.35m)" : "OFF",
                  bc5Mips);

    Render2D::DrawPixelString(line1, 30, 104, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2, 30, 130, 2, ColorRGBA::White());
    Render2D::DrawPixelString(NELEO_LOC("qag12.line3"), 30, 156, 2, ColorRGBA{150, 255, 175, 255});
    Render2D::DrawPixelString(NELEO_LOC("qag12.tip"), 30, 184, 2, ColorRGBA::Yellow());
}

} // namespace Neleo
