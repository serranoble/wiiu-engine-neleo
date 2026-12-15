#include "Scene/SceneQA_RTR4_AtmoPostNPR.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/Window.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/RenderGraph.hpp"
#include "Graphics/Mesh/ProceduralMeshBuilder.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/Color.hpp"
#include "Input/InputManager.hpp"
#include "Audio/AudioManager.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/surface.h>
#endif

namespace Neleo {

namespace {

struct SunPreset {
    const char* label;
    float elevDeg;
    float azimuthDeg;
    float turbidity;
    float lightR;
    float lightG;
    float lightB;
};

constexpr SunPreset kSunPresets[3] = {
    {"SUNSET (6 DEG)",  5.8f,  -4.0f, 3.2f, 1.00f, 0.54f, 0.24f},
    {"GOLDEN (10 DEG)", 10.0f, -6.0f, 2.2f, 1.00f, 0.82f, 0.54f},
    {"NOON (38 DEG)",   38.0f, 14.0f, 1.6f, 1.00f, 0.96f, 0.92f}
};

struct ArchPillar {
    float x;
    float y;
    float z;
    float sx;
    float sy;
    float sz;
};

// Columnata orientada hacia -Z para recortar el disco solar y generar God Rays radiales
constexpr ArchPillar kTempleArch[10] = {
    {-7.5f, 3.6f, -12.0f, 1.3f, 7.2f, 1.3f},
    {-2.8f, 3.6f, -12.0f, 1.3f, 7.2f, 1.3f},
    { 2.8f, 3.6f, -12.0f, 1.3f, 7.2f, 1.3f},
    { 7.5f, 3.6f, -12.0f, 1.3f, 7.2f, 1.3f},
    { 0.0f, 7.55f,-12.0f, 17.0f, 1.1f, 1.6f},
    {-4.2f, 2.2f,  -4.0f, 1.1f, 4.4f, 1.1f},
    { 4.2f, 2.2f,  -4.0f, 1.1f, 4.4f, 1.1f},
    {-3.6f, 1.1f,   3.5f, 1.2f, 2.2f, 1.2f},
    { 3.6f, 1.1f,   3.5f, 1.2f, 2.2f, 1.2f},
    { 2.4f, 0.55f,  4.2f, 2.2f, 1.1f, 1.4f} // Muro/pedestal junto al emisor de Soft Particles
};

} // namespace

void SceneQA_RTR4_AtmoPostNPR::SyncSettingsFromModes() noexcept {
    m_settings.toneMap = Graphics::ToneMapOperator::ACES;
    m_settings.exposure = 0.95f;
    m_settings.bloomThreshold = 1.65f;
    m_settings.bloomIntensity = 0.32f;
    m_settings.vignetteStrength = 0.25f;
    m_settings.bloomEnabled = true;
    m_settings.gammaEnabled = true;
    m_settings.fxaaEnabled = true;
    m_settings.karisBloom = (m_postModeIdx != 4u);

    m_settings.godRaysEnabled = (m_postModeIdx == 0u || m_postModeIdx == 1u);
    m_settings.godRaysDensity = 0.92f;
    m_settings.godRaysIntensity = 0.42f;

    m_settings.dofEnabled = (m_postModeIdx == 0u || m_postModeIdx == 2u);
    m_settings.dofFocusDist = 14.0f;
    m_settings.dofFocusRange = 11.5f;
    m_settings.dofMaxBlur = (m_postModeIdx == 2u) ? 2.0f : 0.75f;

    m_settings.motionBlurEnabled = (m_postModeIdx == 0u || m_postModeIdx == 3u);
    m_settings.motionBlurStrength = (m_postModeIdx == 3u) ? 0.55f : 0.30f;

    m_settings.sobelOutlineEnabled = m_sobelEnabled;
    m_settings.sobelStrength = 0.85f;
    m_settings.sobelDepthThreshold = 0.16f;

    m_settings.cameraNear = 0.15f;
    m_settings.cameraFar = 300.0f;
    m_settings.cameraFovYRad = 1.04719755f;
}

void SceneQA_RTR4_AtmoPostNPR::OnQAEnter() {
    m_qaActive = true;
    SetDefaultCamera(Point3D{0.0f, 3.2f, 11.5f}, 0.0f, -0.05f);

    m_sunPresetIdx = 1u;
    m_postModeIdx = 0u;
    m_sobelEnabled = false;
    m_softParticles = true;
    m_animTime = 0.0f;

    m_settings = Graphics::PostProcessHDRSettings{};
    m_settings.hasPrevViewProj = false;
    SyncSettingsFromModes();

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)m_postFX.InitializeForActiveTier();

    (void)Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 42.0f, 42.0f, 12.0f, 12.0f, 2u, 2u, 0.88f, 0.88f, 0.90f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 0.92f, 0.90f, 0.88f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_sphereMesh, 0.65f, 20u, 14u, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_skyboxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateQuadXY(m_quadMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);

    m_brickTexLoaded = Graphics::TextureLoaderGX2::CreateProceduralReliefTexture(
        m_brickTex, 256u, "QA_G14_Brick");

    m_particles.Reset(Point3D{2.4f, 1.12f, 4.2f});
}

void SceneQA_RTR4_AtmoPostNPR::OnQAExit() {
    if (!m_qaActive) {
        return;
    }
    m_qaActive = false;
    WaitForGpuIdleSafe();
    m_postFX.Shutdown();

    if (m_brickTexLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_brickTex);
        m_brickTexLoaded = false;
    }

    m_floorMesh.Destroy();
    m_boxMesh.Destroy();
    m_sphereMesh.Destroy();
    m_skyboxMesh.Destroy();
    m_quadMesh.Destroy();

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

const char* SceneQA_RTR4_AtmoPostNPR::GetSunPresetLabel() const noexcept {
    return kSunPresets[m_sunPresetIdx % 3u].label;
}

const char* SceneQA_RTR4_AtmoPostNPR::GetPostModeLabel() const noexcept {
    switch (m_postModeIdx) {
        case 0u: return "ALL CINEMATIC (RAYS+DOF+MB)";
        case 1u: return "GOD RAYS + KARIS BLOOM";
        case 2u: return "DOF HALF-RES (640x384)";
        case 3u: return "CAMERA MOTION BLUR";
        case 4u: return "CLEAN HDR (OFF)";
        default: return "ALL CINEMATIC";
    }
}

void SceneQA_RTR4_AtmoPostNPR::OnQAUpdate(float dt) {
    m_animTime += dt;
    m_particles.Update(dt, true);

    bool sunPrev = false;
    bool sunNext = false;
    bool postPrev = false;
    bool postNext = false;
    bool toggleSobel = false;
    bool toggleSoft = false;

    for (size_t p = 0; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::DPadLeft))  sunPrev = true;
        if (pad.WasJustPressed(VirtualButton::DPadRight)) sunNext = true;
        if (pad.WasJustPressed(VirtualButton::DPadUp))    postPrev = true;
        if (pad.WasJustPressed(VirtualButton::DPadDown))  postNext = true;
        if (pad.WasJustPressed(VirtualButton::A))         toggleSobel = true;
        if (pad.WasJustPressed(VirtualButton::X))         toggleSoft = true;
    }

    if (sunPrev || sunNext) {
        AudioManager::Instance().PlayClick();
        m_sunPresetIdx = sunPrev ? ((m_sunPresetIdx + 2u) % 3u) : ((m_sunPresetIdx + 1u) % 3u);
    }
    if (postPrev || postNext) {
        AudioManager::Instance().PlayClick();
        m_postModeIdx = postPrev ? ((m_postModeIdx + 4u) % 5u) : ((m_postModeIdx + 1u) % 5u);
        SyncSettingsFromModes();
    }
    if (toggleSobel) {
        AudioManager::Instance().PlayClick();
        m_sobelEnabled = !m_sobelEnabled;
        SyncSettingsFromModes();
    }
    if (toggleSoft) {
        AudioManager::Instance().PlayClick();
        m_softParticles = !m_softParticles;
    }
}

void SceneQA_RTR4_AtmoPostNPR::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    auto& renderer = ForwardRendererGX2::Instance();
    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();

    const SunPreset& sp = kSunPresets[m_sunPresetIdx % 3u];
    constexpr float kDegToRad = 3.14159265f / 180.0f;
    const float elev = sp.elevDeg * kDegToRad;
    const float azim = (sp.azimuthDeg + std::sin(m_animTime * 0.45f) * 6.0f) * kDegToRad;
    const Point3D sunDir = Point3D{
        std::sin(azim) * std::cos(elev),
        std::sin(elev),
        -std::cos(azim) * std::cos(elev)
    }.Normalized();

    lights.SetDirectionalLight(sunDir, Point3D{sp.lightR, sp.lightG, sp.lightB}, 40.0f);
    lights.ClearPointLights();
    lights.AddPointLight(Point3D{2.4f, 1.5f, 4.2f}, 12.0f, Point3D{1.0f, 0.48f, 0.12f}, 1.85f);
    lights.ClearSpotLight();
    lights.ClearAreaLight();

    const bool hdrPassActive = m_postFX.BeginHDRScenePass(0.02f, 0.03f, 0.05f, 1.0f);

    // 1. Suelo de piedra
    {
        MaterialPropertyBlock floorMat{};
        floorMat.diffuseTexture = m_brickTexLoaded ? &m_brickTex : nullptr;
        floorMat.ubo.albedoTint[0] = 0.62f;
        floorMat.ubo.albedoTint[1] = 0.64f;
        floorMat.ubo.albedoTint[2] = 0.68f;
        floorMat.ubo.materialParams[0] = 0.08f;
        floorMat.ubo.materialParams[1] = m_brickTexLoaded ? 1.0f : 0.0f;
        floorMat.ubo.materialParams[2] = 1.6f;
        floorMat.ubo.materialParams[3] = 0.25f;
        floorMat.ubo.pbrParams[0] = 0.72f;
        floorMat.ubo.pbrParams[1] = 0.04f;
        renderer.SubmitStaticMeshPBR(m_floorMesh, Matrix4x4::Identity(), floorMat, 0u);
    }

    // 2. Columnata y arcos (generan siluetas para God Rays, DoF multi-plano y Sobel)
    {
        MaterialPropertyBlock pillarMat{};
        pillarMat.diffuseTexture = m_brickTexLoaded ? &m_brickTex : nullptr;
        pillarMat.ubo.albedoTint[0] = 0.85f;
        pillarMat.ubo.albedoTint[1] = 0.80f;
        pillarMat.ubo.albedoTint[2] = 0.74f;
        pillarMat.ubo.materialParams[0] = 0.12f;
        pillarMat.ubo.materialParams[1] = m_brickTexLoaded ? 1.0f : 0.0f;
        pillarMat.ubo.materialParams[2] = 1.8f;
        pillarMat.ubo.materialParams[3] = 0.26f;
        pillarMat.ubo.pbrParams[0] = 0.58f;
        pillarMat.ubo.pbrParams[1] = 0.06f;
        for (const auto& p : kTempleArch) {
            const Matrix4x4 m = Matrix4x4::Translation(p.x, p.y, p.z) * Matrix4x4::Scale(p.sx, p.sy, p.sz);
            renderer.SubmitStaticMeshPBR(m_boxMesh, m, pillarMat, 0u);
        }
    }

    // 3. Esferas emisivas HDR de alto contraste (validan Karis Bloom Anti-Firefly)
    {
        for (int i = 0; i < 3; ++i) {
            MaterialPropertyBlock hdrOrb{};
            const float fx = -3.6f + static_cast<float>(i) * 3.6f;
            const float fy = (i == 1) ? 2.4f : 2.65f;
            const float fz = (i == 1) ? -8.5f : 3.5f;
            hdrOrb.ubo.albedoTint[0] = (i == 0) ? 1.0f : ((i == 1) ? 0.35f : 1.0f);
            hdrOrb.ubo.albedoTint[1] = (i == 0) ? 0.45f : ((i == 1) ? 0.85f : 0.92f);
            hdrOrb.ubo.albedoTint[2] = (i == 0) ? 0.15f : ((i == 1) ? 1.0f : 0.45f);
            hdrOrb.ubo.pbrParams[3] = 3.8f; // Emissive boost HDR en shadingMode=7
            renderer.SubmitStaticMeshPBR(
                m_sphereMesh,
                Matrix4x4::Translation(fx, fy + std::sin(m_animTime * 1.5f + static_cast<float>(i)) * 0.2f, fz),
                hdrOrb, 7u);
        }
    }

    renderer.FlushRenderQueue();

    // 4. Cielo Atmosferico Rayleigh + Mie (Early-Z LEQUAL, depthWrite=false, depth=1.0 para God Rays)
    {
        ForwardRendererGX2::AtmosphericSkyParams skyParams{};
        skyParams.sunDir = sunDir;
        skyParams.turbidity = sp.turbidity;
        skyParams.rayleighStrength = 1.0f;
        skyParams.mieStrength = 1.0f;
        skyParams.sunIntensity = 7.5f;
        skyParams.exposure = 1.0f;
        renderer.RenderAtmosphericSky(m_skyboxMesh, skyParams);
    }

    // 5. Soft Particles con Depth D32F (fuego + humo junto al pedestal derecho)
    {
        GX2Texture* safeDepth = (hdrPassActive && m_postFX.GetHDRRenderTarget().HasSampleableDepth())
            ? renderer.PrepareSoftParticleDepth(m_postFX.GetHDRRenderTarget().GetDepthTexture(),
                                                m_postFX.GetWidth(), m_postFX.GetHeight())
            : nullptr;

        const Point3D camPos = GetCameraPos();
        const Point3D toCamBase{camPos.x - 2.4f, 0.0f, camPos.z - 4.2f};
        const Point3D camFwd = Point3D{-toCamBase.x, 0.0f, -toCamBase.z}.Normalized();
        const Point3D camUp{0.0f, 1.0f, 0.0f};
        const Point3D camRight = Point3D::Cross(camFwd, camUp).Normalized();

        for (const auto& pt : m_particles.GetParticles()) {
            if (!pt.active) continue;
            const float lifeT = std::clamp(pt.age / std::max(pt.life, 0.01f), 0.0f, 1.0f);
            ForwardRendererGX2::SoftParticleRenderParams spParams{};
            spParams.isSmoke = pt.isSmoke;
            spParams.additiveBlend = !pt.isSmoke;
            spParams.useSoftFade = m_softParticles && (safeDepth != nullptr);
            spParams.softRange = 1.15f;
            spParams.nearPlane = m_settings.cameraNear;
            spParams.farPlane = m_settings.cameraFar;
            spParams.viewportWidth = m_postFX.GetWidth();
            spParams.viewportHeight = m_postFX.GetHeight();
            spParams.alpha = (1.0f - lifeT) * (pt.isSmoke ? 0.72f : 0.92f);
            spParams.tint = pt.isSmoke
                ? Point3D{0.26f, 0.28f, 0.34f}
                : Point3D{1.00f, 0.42f + 0.28f * (1.0f - lifeT), 0.08f};

            const Matrix4x4 bb = Graphics::ParticleSystem3D::MakeBillboardMatrix(
                pt.pos, camRight, camUp, camFwd, pt.size * 1.4f);
            renderer.RenderSoftParticleQuad(
                m_quadMesh, bb, spParams, m_softParticles ? safeDepth : nullptr, nullptr);
        }
    }

    // 6. Calcular matrices para Camera Motion Blur y proyeccion UV del Sol para God Rays
    const Matrix4x4 currVP = projMatrix * viewMatrix;
    (void)Graphics::CinematicPostPassGX2::InvertMatrix4x4(currVP, m_settings.invViewProj);

    const Point3D camPos = GetCameraPos();
    const Point3D sunFar = camPos + sunDir * 80.0f;
    const float* vp = currVP.m;
    const float clipX = vp[0] * sunFar.x + vp[4] * sunFar.y + vp[8]  * sunFar.z + vp[12];
    const float clipY = vp[1] * sunFar.x + vp[5] * sunFar.y + vp[9]  * sunFar.z + vp[13];
    const float clipW = vp[3] * sunFar.x + vp[7] * sunFar.y + vp[11] * sunFar.z + vp[15];
    m_settings.sunInFront = (clipW > 0.05f);
    if (m_settings.sunInFront) {
        const float ndcX = clipX / clipW;
        const float ndcY = clipY / clipW;
        m_settings.sunScreenX = ndcX * 0.5f + 0.5f;
        m_settings.sunScreenY = 0.5f - ndcY * 0.5f; // Top-down [0..1]
    }

    // 7. PostProcessHDR + Karis Bloom + DoF + Motion Blur + God Rays + Sobel
    if (hdrPassActive) {
        struct PostCtx {
            Graphics::PostProcessHDRGX2* postFX;
            const Graphics::PostProcessHDRSettings* settings;
        };
        PostCtx ctx{&m_postFX, &m_settings};
        RenderGraph postGraph;
        (void)postGraph.AddPass(
            "G14_AtmoPostNPR_FX",
            ProfileZone::PostFX,
            [](void* rawCtx) {
                auto* c = static_cast<PostCtx*>(rawCtx);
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
            &ctx, true);
        postGraph.Execute();
    }

    m_settings.prevViewProj = currVP;
    m_settings.hasPrevViewProj = true;
}

void SceneQA_RTR4_AtmoPostNPR::OnQARenderHUD() {
    Render2D::DrawBox(18, 92, 1140, 126, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    char line1[160];
    char line2[160];
    std::snprintf(line1, sizeof(line1), NELEO_LOC_CSTR("qag14.line1"),
                  GetSunPresetLabel(),
                  GetPostModeLabel());
    std::snprintf(line2, sizeof(line2), NELEO_LOC_CSTR("qag14.line2"),
                  m_sobelEnabled ? "ON" : "OFF",
                  m_softParticles ? "SOFT (DEPTH)" : "HARD",
                  m_particles.GetActiveCount());

    Render2D::DrawPixelString(line1, 30, 104, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2, 30, 130, 2, ColorRGBA::White());
    Render2D::DrawPixelString(NELEO_LOC("qag14.line3"), 30, 156, 2, ColorRGBA{150, 255, 175, 255});
    Render2D::DrawPixelString(NELEO_LOC("qag14.tip"), 30, 184, 2, ColorRGBA::Yellow());

    // Tarjeta comparativa en vivo: Texto Vectorial SDF (Cap. 15.5) vs Bitmap 5x7
    Render2D::DrawBox(18, 514, 720, 128, ColorRGBA{8, 16, 30, 215}, ColorRGBA::Cyan());
    Render2D::DrawTextSDF("TEXTO SDF + OUTLINE", 36.0f, 532.0f, 4.0f,
                          ColorRGBA::White(), ColorRGBA{20, 95, 190, 255}, 0.14f);
    Render2D::DrawPixelString("BITMAP 5X7 (PIXEL)", 36, 592, 4, ColorRGBA::Yellow());
}

} // namespace Neleo
