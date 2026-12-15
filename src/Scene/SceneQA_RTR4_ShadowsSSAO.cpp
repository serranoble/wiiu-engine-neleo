#include "Scene/SceneQA_RTR4_ShadowsSSAO.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/Math/PRNG.hpp"
#include "Core/Window.hpp"
#include "Graphics/Animation/AnimationLoader.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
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

constexpr uint32_t kShadowModes[4] = {1u, 2u, 5u, 6u};

struct PillarTransform {
    float x;
    float y;
    float z;
    float sx;
    float sy;
    float sz;
};

constexpr PillarTransform kCourtyardPillars[8] = {
    {-6.5f, 2.2f, -6.5f, 1.1f, 4.4f, 1.1f},
    {-6.5f, 2.2f,  0.0f, 1.1f, 4.4f, 1.1f},
    {-6.5f, 2.2f,  6.5f, 1.1f, 4.4f, 1.1f},
    { 6.5f, 2.2f, -6.5f, 1.1f, 4.4f, 1.1f},
    { 6.5f, 2.2f,  0.0f, 1.1f, 4.4f, 1.1f},
    { 6.5f, 2.2f,  6.5f, 1.1f, 4.4f, 1.1f},
    {-6.5f, 4.7f,  0.0f, 1.2f, 0.7f, 14.4f},
    { 6.5f, 4.7f,  0.0f, 1.2f, 0.7f, 14.4f}
};

constexpr float kPropCoords[4][3] = {
    {-3.2f, 1.35f, -2.5f},
    { 3.2f, 1.35f, -2.5f},
    {-3.2f, 1.35f,  3.0f},
    { 3.2f, 1.35f,  3.0f}
};

} // namespace

void SceneQA_RTR4_ShadowsSSAO::BuildBakedLightmapTexture() {
    constexpr uint32_t kSize = 64u;
    std::vector<uint8_t> wtex(16u + kSize * kSize * 4u, 0u);
    auto writeBE32 = [](uint8_t* p, uint32_t v) noexcept {
        p[0] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
        p[1] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
        p[2] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
        p[3] = static_cast<uint8_t>(v & 0xFFu);
    };
    writeBE32(wtex.data() + 0u, 0x57544558u); // 'WTEX'
    writeBE32(wtex.data() + 4u, kSize);
    writeBE32(wtex.data() + 8u, kSize);
    writeBE32(wtex.data() + 12u, (1u << 16u) | 1u); // fmtCode=1 (RGBA8), mip=1

    uint8_t* px = wtex.data() + 16u;
    for (uint32_t y = 0u; y < kSize; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kSize);
        const float zWorld = (v - 0.5f) * 34.0f;
        for (uint32_t x = 0u; x < kSize; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kSize);
            const float xWorld = (u - 0.5f) * 34.0f;

            // Irradiancia horneada: rebote calido al centro/derecha, azulado bajo columnata izquierda
            const float centerGlow = std::exp(-(xWorld * xWorld + zWorld * zWorld) * 0.015f);
            float pillarAO = 1.0f;
            for (int p = 0; p < 6; ++p) {
                const float dx = xWorld - kCourtyardPillars[p].x;
                const float dz = zWorld - kCourtyardPillars[p].z;
                const float d2 = dx * dx + dz * dz;
                pillarAO *= (1.0f - 0.52f * std::exp(-d2 * 0.65f));
            }
            const float sideWarm = std::clamp((xWorld + 8.0f) / 16.0f, 0.0f, 1.0f);
            const float r = std::clamp((0.26f + 0.42f * centerGlow + 0.22f * sideWarm) * pillarAO, 0.05f, 1.0f);
            const float g = std::clamp((0.30f + 0.36f * centerGlow + 0.06f * sideWarm) * pillarAO, 0.05f, 1.0f);
            const float b = std::clamp((0.38f + 0.28f * centerGlow + 0.22f * (1.0f - sideWarm)) * pillarAO, 0.05f, 1.0f);

            const size_t idx = (static_cast<size_t>(y) * kSize + x) * 4u;
            px[idx + 0u] = static_cast<uint8_t>(r * 255.0f + 0.5f);
            px[idx + 1u] = static_cast<uint8_t>(g * 255.0f + 0.5f);
            px[idx + 2u] = static_cast<uint8_t>(b * 255.0f + 0.5f);
            px[idx + 3u] = 255u;
        }
    }
    m_lightmapTexLoaded = Graphics::TextureLoaderGX2::LoadCookedTextureFromMemory(
        wtex.data(), wtex.size(), m_lightmapTex, "QA_G13_LightmapUV2");
}

void SceneQA_RTR4_ShadowsSSAO::BuildLightProbeGrid() {
    const StacklessBVHBuilder::SpherePrim prims[6] = {
        {Point3D{-7.0f, 2.2f, -3.0f}, 2.4f, {0.20f, 0.52f, 0.92f, 0.15f}},
        {Point3D{-7.0f, 2.2f,  3.0f}, 2.4f, {0.24f, 0.58f, 0.95f, 0.15f}},
        {Point3D{ 7.0f, 2.2f, -3.0f}, 2.4f, {0.95f, 0.45f, 0.18f, 0.15f}},
        {Point3D{ 7.0f, 2.2f,  3.0f}, 2.4f, {0.92f, 0.52f, 0.22f, 0.15f}},
        {Point3D{-3.2f, 1.3f, -2.5f}, 1.0f, {0.88f, 0.76f, 0.48f, 0.35f}},
        {Point3D{ 3.2f, 1.3f,  3.0f}, 1.0f, {0.82f, 0.85f, 0.92f, 0.35f}}
    };
    StacklessBVHBuilder::Build(prims, 6u, m_probeBvh);

    (void)m_probeGrid.Configure(Point3D{-7.5f, 0.6f, -7.5f}, Point3D{7.5f, 4.5f, 7.5f}, 4u, 2u, 4u);
    PRNG rng(0x13572468ULL);
    for (uint32_t i = 0u; i < m_probeGrid.GetProbeCount() * 2u; ++i) {
        (void)m_probeGrid.StepStochasticBake(
            m_probeBvh,
            Point3D{0.34f, 0.56f, 0.92f},
            Point3D{0.32f, 0.24f, 0.16f},
            Point3D{0.48f, 0.78f, 0.40f}.Normalized(),
            Point3D{1.0f, 0.94f, 0.82f},
            rng, 32u);
    }

    for (size_t i = 0u; i < 4u; ++i) {
        const Point3D pos{kPropCoords[i][0], kPropCoords[i][1], kPropCoords[i][2]};
        if (!m_probeGrid.SampleTrilinearBlock(pos, m_propProbeBlocks[i], 0.90f)) {
            m_propProbeBlocks[i] = SHProbeUniformBlock{};
        }
    }
}

void SceneQA_RTR4_ShadowsSSAO::EvaluateBirdPose(float time) noexcept {
    if (!m_birdLoaded || m_birdSkeleton.jointCount == 0u || m_birdClips.empty()) {
        return;
    }
    const uint32_t jointCount = std::min<uint32_t>(m_birdSkeleton.jointCount, MAX_SKIN_BONES);
    Matrix4x4 localPoses[MAX_SKIN_BONES]{};
    Matrix4x4 globalPoses[MAX_SKIN_BONES]{};
    for (uint32_t j = 0u; j < jointCount; ++j) {
        localPoses[j] = m_birdSkeleton.joints[j].localBindPose;
        globalPoses[j] = Matrix4x4::Identity();
    }
    m_birdClips[0].SamplePose(time, localPoses, jointCount);
    for (uint32_t j = 0u; j < jointCount; ++j) {
        const int16_t parent = m_birdSkeleton.joints[j].parentIndex;
        if (parent >= 0 && static_cast<uint32_t>(parent) < j) {
            globalPoses[j] = globalPoses[parent] * localPoses[j];
        } else {
            globalPoses[j] = localPoses[j];
        }
        m_birdBonePalette[j] = globalPoses[j] * m_birdSkeleton.joints[j].invBindPose;
    }
}

void SceneQA_RTR4_ShadowsSSAO::OnQAEnter() {
    m_qaActive = true;
    SetDefaultCamera(Point3D{0.0f, 6.2f, 15.2f}, 0.0f, -0.30f);

    m_shadowFilterIdx = 2u; // PCF Poisson Disk IGN por defecto
    m_ssaoMode = 1u;        // SSAO ON por defecto
    m_indirectMode = 2u;    // UV2 Lightmap + SH L2 Probes
    m_useTwoCascades = true;
    m_castSkinnedShadow = true;
    m_animTime = 0.0f;

    for (uint32_t j = 0u; j < MAX_SKIN_BONES; ++j) {
        m_birdBonePalette[j] = Matrix4x4::Identity();
    }

    m_settings = Graphics::PostProcessHDRSettings{};
    m_settings.toneMap = Graphics::ToneMapOperator::NoneClamp;
    m_settings.exposure = 1.0f;
    m_settings.bloomEnabled = false;
    m_settings.gammaEnabled = false;
    m_settings.vignetteStrength = 0.22f;
    m_settings.ssaoEnabled = true;
    m_settings.ssaoDebugView = false;
    m_settings.ssaoIntensity = 1.0f;
    m_settings.ssaoRadius = 0.65f;
    m_settings.cameraNear = 0.15f;
    m_settings.cameraFar = 300.0f;
    m_settings.cameraFovYRad = 1.04719755f;

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)ShadowMapRendererGX2::Instance().InitializeCSM(512u, 2u);
    (void)m_postFX.InitializeForActiveTier();

    // Suelo con stream UV2 explicito [0..1] para Baked Lightmap
    if (Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 34.0f, 34.0f, 10.0f, 10.0f, 4u, 4u, 0.90f, 0.90f, 0.92f)) {
        const uint32_t vCount = m_floorMesh.GetVertexCount();
        std::vector<float> uv2(static_cast<size_t>(vCount) * 2u, 0.5f);
        const uint32_t gridN = 5u; // segX + 1 = 5
        if (vCount == gridN * gridN) {
            for (uint32_t z = 0u; z < gridN; ++z) {
                for (uint32_t x = 0u; x < gridN; ++x) {
                    const size_t idx = (static_cast<size_t>(z) * gridN + x) * 2u;
                    uv2[idx + 0u] = static_cast<float>(x) / static_cast<float>(gridN - 1u);
                    uv2[idx + 1u] = static_cast<float>(z) / static_cast<float>(gridN - 1u);
                }
            }
        }
        (void)m_floorMesh.SetLightmapUV2(uv2.data(), vCount);
    }

    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 0.92f, 0.90f, 0.88f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_sphereMesh, 0.88f, 24u, 16u, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_skyboxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);

    m_skyAtlasLoaded = Graphics::TextureLoaderGX2::CreateProceduralSkyCubeAtlas(
        m_skyAtlasTex, 128u, "QA_G13_SkyAtlas");
    m_brickTexLoaded = Graphics::TextureLoaderGX2::CreateProceduralReliefTexture(
        m_brickTex, 256u, "QA_G13_Brick");
    BuildBakedLightmapTexture();
    BuildLightProbeGrid();

    const bool hasBirdMesh = m_birdMesh.LoadFromFile("models/bird_orange.wmesh");
    const bool hasBirdSkel = AnimationLoader::LoadSkeleton("models/bird_orange.wskel", m_birdSkeleton) &&
                             (m_birdSkeleton.jointCount > 0u);
    const bool hasBirdClips = AnimationLoader::LoadClips("models/bird_orange.wanim", m_birdClips) &&
                              !m_birdClips.empty();
    m_birdLoaded = hasBirdMesh && hasBirdSkel && hasBirdClips;
    if (m_birdLoaded) {
        m_birdTexLoaded = Graphics::TextureLoaderGX2::LoadCookedTextureFromFile(
            "models/bird_orange.wtex", m_birdTex, "QA_G13_BirdTex");
        EvaluateBirdPose(0.0f);
    }
}

void SceneQA_RTR4_ShadowsSSAO::OnQAExit() {
    if (!m_qaActive) {
        return;
    }
    m_qaActive = false;
    WaitForGpuIdleSafe();
    m_postFX.Shutdown();
    (void)ShadowMapRendererGX2::Instance().InitializeForActiveTier();

    if (m_skyAtlasLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_skyAtlasTex);
        m_skyAtlasLoaded = false;
    }
    if (m_brickTexLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_brickTex);
        m_brickTexLoaded = false;
    }
    if (m_lightmapTexLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_lightmapTex);
        m_lightmapTexLoaded = false;
    }
    if (m_birdTexLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_birdTex);
        m_birdTexLoaded = false;
    }

    m_floorMesh.Destroy();
    m_boxMesh.Destroy();
    m_sphereMesh.Destroy();
    m_skyboxMesh.Destroy();
    m_birdMesh.Destroy();
    std::vector<AnimationClip>{}.swap(m_birdClips);
    m_birdLoaded = false;
    m_birdSkeleton.jointCount = 0u;
    m_probeBvh = StacklessBVHBuilder::BuildResult{};

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

const char* SceneQA_RTR4_ShadowsSSAO::GetShadowFilterLabel() const noexcept {
    switch (m_shadowFilterIdx) {
        case 0u: return "HARD (1-TAP)";
        case 1u: return "PCF 4-TAP";
        case 2u: return "POISSON IGN (8-TAP)";
        case 3u: return "CSM CASCADES (G=C0 B=C1)";
        default: return "POISSON IGN";
    }
}

const char* SceneQA_RTR4_ShadowsSSAO::GetSSAOLabel() const noexcept {
    switch (m_ssaoMode) {
        case 0u: return "OFF";
        case 1u: return "ON (HALF-RES BILATERAL)";
        case 2u: return "DEBUG AO BUFFER";
        default: return "ON";
    }
}

const char* SceneQA_RTR4_ShadowsSSAO::GetIndirectLabel() const noexcept {
    switch (m_indirectMode) {
        case 0u: return "UV2 LIGHTMAP";
        case 1u: return "SH L2 TRILINEAR";
        case 2u: return "UV2 + SH L2";
        default: return "UV2 + SH L2";
    }
}

void SceneQA_RTR4_ShadowsSSAO::OnQAUpdate(float dt) {
    m_animTime += dt;
    if (m_birdLoaded) {
        EvaluateBirdPose(m_animTime * 1.15f);
    }

    bool filterPrev = false;
    bool filterNext = false;
    bool ssaoStep = false;
    bool toggleSkinCsm = false;
    bool cycleIndirect = false;

    for (size_t p = 0; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::DPadLeft))  filterPrev = true;
        if (pad.WasJustPressed(VirtualButton::DPadRight)) filterNext = true;
        if (pad.WasJustPressed(VirtualButton::DPadUp) ||
            pad.WasJustPressed(VirtualButton::DPadDown))  ssaoStep = true;
        if (pad.WasJustPressed(VirtualButton::X))         toggleSkinCsm = true;
        if (pad.WasJustPressed(VirtualButton::A))         cycleIndirect = true;
    }

    if (filterPrev || filterNext) {
        AudioManager::Instance().PlayClick();
        m_shadowFilterIdx = filterPrev ? ((m_shadowFilterIdx + 3u) % 4u)
                                       : ((m_shadowFilterIdx + 1u) % 4u);
    }
    if (ssaoStep) {
        AudioManager::Instance().PlayClick();
        m_ssaoMode = (m_ssaoMode + 1u) % 3u;
        m_settings.ssaoEnabled = (m_ssaoMode == 1u);
        m_settings.ssaoDebugView = (m_ssaoMode == 2u);
    }
    if (toggleSkinCsm) {
        AudioManager::Instance().PlayClick();
        if (m_castSkinnedShadow && m_useTwoCascades) {
            m_useTwoCascades = false;
        } else if (m_castSkinnedShadow && !m_useTwoCascades) {
            m_castSkinnedShadow = false;
            m_useTwoCascades = true;
        } else {
            m_castSkinnedShadow = true;
            m_useTwoCascades = true;
        }
    }
    if (cycleIndirect) {
        AudioManager::Instance().PlayClick();
        m_indirectMode = (m_indirectMode + 1u) % 3u;
    }
}

void SceneQA_RTR4_ShadowsSSAO::OnQARender3D(const Matrix4x4& /*viewMatrix*/, const Matrix4x4& /*projMatrix*/) {
    auto& renderer = ForwardRendererGX2::Instance();
    auto& shadowMap = ShadowMapRendererGX2::Instance();
    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();

    const Point3D sunDir = Point3D{
        std::cos(m_animTime * 0.28f) * 0.52f,
        0.82f,
        std::sin(m_animTime * 0.28f) * 0.45f
    }.Normalized();
    lights.SetDirectionalLight(sunDir, Point3D{1.0f, 0.96f, 0.88f}, 48.0f);
    lights.ClearPointLights();
    lights.ClearSpotLight();
    lights.ClearAreaLight();

    // Posicion de vuelo circular del SkinnedMesh (bird_orange) sobre el patio
    const float birdAngle = m_animTime * 0.95f;
    const Point3D birdPos{
        std::cos(birdAngle) * 3.2f,
        2.4f + std::sin(birdAngle * 2.0f) * 0.45f,
        std::sin(birdAngle) * 2.6f
    };
    const Matrix4x4 birdModel =
        Matrix4x4::Translation(birdPos.x, birdPos.y, birdPos.z) *
        Matrix4x4::RotationY(-birdAngle + 1.570796f) *
        Matrix4x4::Scale(0.95f, 0.95f, 0.95f);

    // 1. Calculo de Cascadas CSM (2 cascadas con Texel Snapping)
    const Point3D camPos = GetCameraPos();
    const float cosP = std::cos(GetCameraPitch());
    const float sinP = std::sin(GetCameraPitch());
    const float sinY = std::sin(GetCameraYaw());
    const float cosY = std::cos(GetCameraYaw());
    const Point3D camLookDir{sinY * cosP, sinP, -cosY * cosP};

    ShadowCameraDesc camDesc{};
    camDesc.position = camPos;
    camDesc.target = camPos + camLookDir;
    camDesc.up = Point3D{0.0f, 1.0f, 0.0f};
    camDesc.fovDeg = 60.0f;
    camDesc.aspectRatio = 16.0f / 9.0f;
    camDesc.nearClip = 0.50f;
    camDesc.farClip = 44.0f;

    ShadowConfig csmCfg{};
    csmCfg.cascadeCount = m_useTwoCascades ? 2u : 1u;
    csmCfg.shadowMapResolution = shadowMap.GetResolution();
    csmCfg.splitLambda = 0.35f;
    csmCfg.maxShadowDistance = 44.0f;

    ShadowCascade cascades[ShadowSystem::MAX_CASCADES]{};
    const Point3D lightRayDir{-sunDir.x, -sunDir.y, -sunDir.z};
    ShadowSystem::ComputeCascades(camDesc, lightRayDir, csmCfg, cascades);

    // 2. Pase de Sombras CSM (antes de BeginHDRScenePass)
    bool csmActive = false;
    if (shadowMap.IsReady()) {
#if defined(__WIIU__) || defined(__wiiu__)
        void* ctx = Window::GetActiveNativeContextState();
        void* col = Window::GetActiveNativeColorBuffer();
        void* dep = Window::GetActiveNativeDepthBuffer();
        const bool passOk = shadowMap.BeginShadowPassCSM(
            cascades, csmCfg.cascadeCount, static_cast<GX2ContextState*>(ctx), true, 2.0f, 1.5f);
#else
        void* ctx = nullptr;
        void* col = nullptr;
        void* dep = nullptr;
        const bool passOk = shadowMap.BeginShadowPassCSM(cascades, csmCfg.cascadeCount, nullptr, true, 2.0f, 1.5f);
#endif
        if (passOk) {
            for (uint32_t c = 0u; c < csmCfg.cascadeCount; ++c) {
                shadowMap.SelectCascade(c);
                for (const auto& p : kCourtyardPillars) {
                    const Matrix4x4 m = Matrix4x4::Translation(p.x, p.y, p.z) * Matrix4x4::Scale(p.sx, p.sy, p.sz);
                    shadowMap.RenderCaster(m_boxMesh, m);
                }
                for (size_t i = 0u; i < 4u; ++i) {
                    const Matrix4x4 pedM = Matrix4x4::Translation(kPropCoords[i][0], 0.45f, kPropCoords[i][2]) *
                                           Matrix4x4::Scale(1.35f, 0.90f, 1.35f);
                    shadowMap.RenderCaster(m_boxMesh, pedM);
                    shadowMap.RenderCaster(m_sphereMesh,
                                           Matrix4x4::Translation(kPropCoords[i][0], kPropCoords[i][1] + 0.45f, kPropCoords[i][2]));
                }
                if (m_castSkinnedShadow && m_birdLoaded) {
                    shadowMap.RenderSkinnedCaster(m_birdMesh, birdModel,
                                                  m_birdBonePalette.data(),
                                                  std::min<uint32_t>(m_birdSkeleton.jointCount, MAX_SKIN_BONES));
                }
            }
#if defined(__WIIU__) || defined(__wiiu__)
            shadowMap.EndShadowPass(static_cast<GX2ContextState*>(ctx),
                                    static_cast<GX2ColorBuffer*>(col),
                                    static_cast<GX2DepthBuffer*>(dep), 1280u, 720u);
#else
            shadowMap.EndShadowPass(ctx, col, dep, 1280u, 720u);
#endif
            csmActive = true;
        }
    }

    // 3. Inicio del pase HDR (con depth sampleable D32F para SSAO)
    bool hdrPassActive = false;
    if (m_postFX.IsReady() && m_postFX.BeginHDRScenePass(0.16f, 0.24f, 0.36f, 1.0f)) {
        hdrPassActive = true;
    }

    if (csmActive) {
        const float texX = 1.0f / static_cast<float>(std::max(1u, shadowMap.GetWidth()));
        const float texY = 1.0f / static_cast<float>(std::max(1u, shadowMap.GetHeight()));
        const uint32_t mode = kShadowModes[m_shadowFilterIdx % 4u];
        if (m_useTwoCascades && shadowMap.IsCSMAtlas()) {
            renderer.SetDirectionalCSMState(
                cascades[0].lightViewProjMatrix,
                cascades[1].lightViewProjMatrix,
                cascades[0].splitDepthFar,
                mode, 0.0022f, texX, texY, 0.16f);
        } else if (shadowMap.IsCSMAtlas()) {
            renderer.SetDirectionalCSMState(
                cascades[0].lightViewProjMatrix,
                cascades[0].lightViewProjMatrix,
                1000000.0f,
                mode, 0.0022f, texX, texY, 0.16f);
        } else {
            renderer.SetDirectionalShadowState(
                cascades[0].lightViewProjMatrix,
                mode, 0.0022f, texY, 0.16f);
        }
    }

    GX2Texture* activeCube = m_skyAtlasLoaded ? &m_skyAtlasTex : nullptr;

    // 4. Suelo: Baked Lightmap UV2 o PBR con sombras CSM segun modo Indirecto
    {
        const bool useLightmap = (m_indirectMode != 1u) && m_lightmapTexLoaded && (m_shadowFilterIdx != 3u);
        MaterialPropertyBlock floorMat{};
        floorMat.diffuseTexture = m_brickTexLoaded ? &m_brickTex : nullptr;
        floorMat.envCubeMap = activeCube;
        floorMat.ubo.albedoTint[0] = 0.88f;
        floorMat.ubo.albedoTint[1] = 0.88f;
        floorMat.ubo.albedoTint[2] = 0.90f;
        floorMat.ubo.materialParams[0] = 0.18f;
        floorMat.ubo.materialParams[1] = m_brickTexLoaded ? 1.0f : 0.0f;
        floorMat.ubo.materialParams[2] = 1.4f;
        floorMat.ubo.materialParams[3] = 0.42f;
        floorMat.ubo.pbrParams[0] = 0.68f;
        floorMat.ubo.pbrParams[1] = 0.02f;
        floorMat.ubo.pbrParams[2] = 1.0f;
        if (useLightmap && m_indirectMode == 0u) {
            floorMat.domain = MaterialDomain::BakedLightmap;
            floorMat.lightmapTexture = &m_lightmapTex;
            renderer.RenderStaticMeshPBR(m_floorMesh, Matrix4x4::Identity(), floorMat, 0u);
        } else {
            if (useLightmap) {
                // Cuando UV2 + SH L2 esta activo, mostramos una losa trasera UV2 integrada dentro del patio
                // sin interferir con el area central receptora de sombras CSM ni crear costuras al horizonte
                floorMat.domain = MaterialDomain::BakedLightmap;
                floorMat.lightmapTexture = &m_lightmapTex;
                renderer.RenderStaticMeshPBR(
                    m_floorMesh,
                    Matrix4x4::Translation(0.0f, 0.03f, -12.0f) * Matrix4x4::Scale(0.26f, 1.0f, 0.26f),
                    floorMat, 0u);
                floorMat.domain = MaterialDomain::StandardPBR;
                floorMat.lightmapTexture = nullptr;
            }
            renderer.SubmitStaticMeshPBR(m_floorMesh, Matrix4x4::Identity(), floorMat, 0u);
        }
    }

    // 5. Columnata arquitectonica (recibe CSM + proyecta contacto para SSAO)
    {
        MaterialPropertyBlock pillarMat{};
        pillarMat.diffuseTexture = m_brickTexLoaded ? &m_brickTex : nullptr;
        pillarMat.envCubeMap = activeCube;
        pillarMat.ubo.albedoTint[0] = 0.84f;
        pillarMat.ubo.albedoTint[1] = 0.80f;
        pillarMat.ubo.albedoTint[2] = 0.74f;
        pillarMat.ubo.materialParams[0] = 0.15f;
        pillarMat.ubo.materialParams[1] = m_brickTexLoaded ? 1.0f : 0.0f;
        pillarMat.ubo.materialParams[2] = 1.8f;
        pillarMat.ubo.materialParams[3] = 0.28f;
        pillarMat.ubo.pbrParams[0] = 0.56f;
        pillarMat.ubo.pbrParams[1] = 0.05f;
        for (const auto& p : kCourtyardPillars) {
            const Matrix4x4 m = Matrix4x4::Translation(p.x, p.y, p.z) * Matrix4x4::Scale(p.sx, p.sy, p.sz);
            renderer.SubmitStaticMeshPBR(m_boxMesh, m, pillarMat, 0u);
        }
    }
    renderer.FlushRenderQueue();

    // 6. Props dinamicos con interpolacion trilineal LightProbeGrid SH L2
    const bool useSH = (m_indirectMode >= 1u);
    for (size_t i = 0u; i < 4u; ++i) {
        if (useSH) {
            renderer.SetActiveSHProbe(m_propProbeBlocks[i]);
        } else {
            renderer.ClearActiveSHProbe();
        }
        MaterialPropertyBlock pedMat{};
        pedMat.envCubeMap = activeCube;
        pedMat.ubo.albedoTint[0] = 0.76f;
        pedMat.ubo.albedoTint[1] = 0.78f;
        pedMat.ubo.albedoTint[2] = 0.82f;
        pedMat.ubo.materialParams[0] = 0.25f;
        pedMat.ubo.materialParams[1] = 0.0f;
        pedMat.ubo.materialParams[3] = 0.42f;
        pedMat.ubo.pbrParams[0] = 0.50f;
        pedMat.ubo.pbrParams[1] = 0.08f;
        renderer.RenderStaticMeshPBR(
            m_boxMesh,
            Matrix4x4::Translation(kPropCoords[i][0], 0.45f, kPropCoords[i][2]) * Matrix4x4::Scale(1.35f, 0.90f, 1.35f),
            pedMat, 0u);

        MaterialPropertyBlock sphMat{};
        sphMat.envCubeMap = activeCube;
        sphMat.ubo.albedoTint[0] = (i % 2u == 0u) ? 0.92f : 0.88f;
        sphMat.ubo.albedoTint[1] = (i % 2u == 0u) ? 0.78f : 0.88f;
        sphMat.ubo.albedoTint[2] = (i % 2u == 0u) ? 0.44f : 0.94f;
        sphMat.ubo.materialParams[0] = 0.90f;
        sphMat.ubo.materialParams[1] = 0.0f;
        sphMat.ubo.materialParams[3] = 0.44f;
        sphMat.ubo.pbrParams[0] = (i < 2u) ? 0.22f : 0.62f;
        sphMat.ubo.pbrParams[1] = (i < 2u) ? 0.90f : 0.06f;
        renderer.RenderStaticMeshPBR(
            m_sphereMesh,
            Matrix4x4::Translation(kPropCoords[i][0], kPropCoords[i][1] + 0.45f, kPropCoords[i][2]),
            sphMat, 0u);
    }
    renderer.ClearActiveSHProbe();

    // 7. SkinnedMesh animado en vuelo (proyecta sombra animada sobre el patio)
    if (m_birdLoaded) {
        renderer.RenderSkinnedMesh(
            m_birdMesh, birdModel, m_birdBonePalette.data(),
            std::min<uint32_t>(m_birdSkeleton.jointCount, MAX_SKIN_BONES),
            m_birdTexLoaded ? &m_birdTex : nullptr, activeCube, 0.20f, false);
    }

    // 8. Skybox infinito
    if (activeCube) {
        MaterialPropertyBlock skyMat{};
        skyMat.envCubeMap = activeCube;
        skyMat.depthTest = true;
        skyMat.depthWrite = false;
        skyMat.backfaceCull = false;
        renderer.SubmitStaticMeshPBR(
            m_skyboxMesh,
            Matrix4x4::Translation(camPos.x, camPos.y, camPos.z) * Matrix4x4::Scale(120.0f, 120.0f, 120.0f),
            skyMat, 6u);
        renderer.FlushRenderQueue();
    }

    // 9. PostProcessHDR + Half-Res SSAO Bilateral Composite
    if (hdrPassActive) {
        struct PostCtx {
            Graphics::PostProcessHDRGX2* postFX;
            const Graphics::PostProcessHDRSettings* settings;
        };
        PostCtx ctx{&m_postFX, &m_settings};
        RenderGraph postGraph;
        (void)postGraph.AddPass(
            "G13_SSAO_PostFX",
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
}

void SceneQA_RTR4_ShadowsSSAO::OnQARenderHUD() {
    Render2D::DrawBox(18, 92, 1244, 126, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    char line1[160];
    char line2[160];
    std::snprintf(line1, sizeof(line1), NELEO_LOC_CSTR("qag13.line1"),
                  m_useTwoCascades ? "2-CASCADE ATLAS" : "1-CASCADE",
                  GetShadowFilterLabel(),
                  m_castSkinnedShadow ? "ON" : "OFF");
    std::snprintf(line2, sizeof(line2), NELEO_LOC_CSTR("qag13.line2"),
                  GetSSAOLabel(),
                  GetIndirectLabel(),
                  m_probeGrid.GetProbeCount());

    Render2D::DrawPixelString(line1, 30, 104, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2, 30, 130, 2, ColorRGBA::White());
    Render2D::DrawPixelString(NELEO_LOC("qag13.line3"), 30, 156, 2, ColorRGBA{150, 255, 175, 255});
    Render2D::DrawPixelString(NELEO_LOC("qag13.tip"), 30, 184, 2, ColorRGBA::Yellow());
}

} // namespace Neleo
