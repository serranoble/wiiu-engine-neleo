#include "Scene/SceneQA_PhysicsAudioStreaming.hpp"
#include "Audio/AdaptiveMusicMixer.hpp"
#include "Audio/AudioManager.hpp"
#include "Core/ECS/Components/ClothComponent.hpp"
#include "Core/ECS/Components/ColliderComponent.hpp"
#include "Core/ECS/Components/RigidBodyComponent.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Systems/ClothSimulationSystem.hpp"
#include "Core/ECS/Systems/RigidBodyPhysicsSystem.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/StackString.hpp"
#include "Graphics/Color.hpp"
#include "Graphics/DebugDraw3D.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/Mesh/ProceduralMeshBuilder.hpp"
#include "Graphics/Render2D.hpp"
#include "Input/InputManager.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Neleo {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.28318530f;

constexpr Point3D kWallPos{-1.8f, 1.8f, -1.6f};
constexpr Point3D kWallHalfExt{0.06f, 1.65f, 2.0f};
constexpr Point3D kProjLaunchPos{-6.8f, 1.8f, -1.6f};
constexpr float kProjRadius = 0.22f;
constexpr float kProjLaunchSpeed = 54.0f;

constexpr Point3D kClothOrigin{1.2f, 3.3f, -1.8f};
constexpr float kClothSpacing = 0.34f;

constexpr float kChunkCellSize = 8.0f;
constexpr Point3D kMiniMapOrigin{5.6f, 0.15f, 1.1f};
constexpr float kMiniMapScale = 0.14f;

constexpr const char kMiniChunkPayload[] =
    "[Entity \"ChunkNode\"]\n"
    "Transform.position = 0.0, 0.0, 0.0\n";

ColorRGBA GetChunkStateColor(WorldChunkState st) noexcept {
    switch (st) {
        case WorldChunkState::Loaded:  return ColorRGBA::Green();
        case WorldChunkState::Loading: return ColorRGBA::Yellow();
        case WorldChunkState::Failed:  return ColorRGBA::Red();
        case WorldChunkState::Unloaded:
        default:                       return ColorRGBA{125, 140, 165, 210};
    }
}

} // namespace

SceneQA_PhysicsAudioStreaming::SceneQA_PhysicsAudioStreaming() noexcept = default;

SceneQA_PhysicsAudioStreaming::~SceneQA_PhysicsAudioStreaming() {
    OnQAExit();
}

void SceneQA_PhysicsAudioStreaming::LaunchProjectile() {
    if (!m_world || !m_projEntity.IsValid()) return;
    if (auto* tf = m_world->GetComponent<TransformComponent>(m_projEntity)) {
        tf->SetPosition(kProjLaunchPos);
    }
    if (auto* rb = m_world->GetComponent<RigidBodyComponent>(m_projEntity)) {
        rb->WakeUp();
        rb->linearVelocity = Point3D{kProjLaunchSpeed, 0.0f, 0.0f};
        rb->angularVelocity = Point3D{0.0f, 0.0f, 0.0f};
        rb->enableCCD = m_ccdEnabled;
        rb->ccdMotionThreshold = 0.14f;
    }
    m_prevProjPos = kProjLaunchPos;
    m_projEvaluatedThisShot = false;
    m_projShotTimer = 0.0f;
}

void SceneQA_PhysicsAudioStreaming::SetupPhysicsAndCloth() {
    if (!m_world || !m_physics) return;

    m_physics->Clear();
    m_physics->SetGravity(Point3D{0.0f, -9.81f, 0.0f});
    m_physics->SetSubsteps(1u);
    m_physics->SetSolverIterations(6u);

    // 1. Pared delgada estatica para probar CCD Swept Sphere vs Tunneling
    m_wallEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_wallEntity, kWallPos);
    auto& wallCol = m_world->AddComponent<ColliderComponent>(m_wallEntity);
    wallCol.shape = ColliderShape::AABB;
    wallCol.halfExtents = kWallHalfExt;
    wallCol.isStatic = true;
    wallCol.layer = 2u;
    auto& wallRb = m_world->AddComponent<RigidBodyComponent>(m_wallEntity);
    wallRb.motionType = RigidBodyMotionType::Static;
    wallRb.mass = 0.0f;
    wallRb.invMass = 0.0f;
    wallRb.restitution = 0.85f;

    // 2. Proyectil esferico de alta velocidad
    m_projEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_projEntity, kProjLaunchPos);
    auto& projCol = m_world->AddComponent<ColliderComponent>(m_projEntity);
    projCol.shape = ColliderShape::Sphere;
    projCol.radius = kProjRadius;
    projCol.isStatic = false;
    projCol.layer = 16u;
    auto& projRb = m_world->AddComponent<RigidBodyComponent>(m_projEntity);
    projRb.motionType = RigidBodyMotionType::Dynamic;
    projRb.mass = 1.0f;
    projRb.invMass = 1.0f;
    projRb.restitution = 0.85f;
    projRb.linearDamping = 0.0f;
    projRb.gravityScale = 0.0f;
    projRb.canSleep = false;
    projRb.enableCCD = m_ccdEnabled;
    projRb.ccdMotionThreshold = 0.14f;

    LaunchProjectile();

    // 3. Bandera de Tela XPBD 8x8 anclada al mastil por su borde izquierdo
    m_clothEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_clothEntity, kClothOrigin);
    auto& cloth = m_world->AddComponent<ClothComponent>(m_clothEntity);
    (void)cloth.InitializeGrid(ClothComponent::MAX_GRID_W,
                               ClothComponent::MAX_GRID_H,
                               kClothSpacing,
                               kClothOrigin,
                               false,
                               0.09f,
                               0.0004f);
    for (uint8_t row = 0u; row < cloth.height; ++row) {
        cloth.PinParticle(0u, row, true);
    }
    cloth.solverIterations = 6u;
    cloth.damping = 0.06f;
    cloth.windForce = Point3D{m_windStrength, 0.4f, 1.5f};
}

void SceneQA_PhysicsAudioStreaming::SetupWorldChunks() {
    if (!m_world) return;
    m_chunkManager.ClearRegistry(*m_world);

    WorldChunkConfig cfg{};
    cfg.cellSize = kChunkCellSize;
    cfg.loadRadius = 0;
    cfg.unloadRadius = 1;
    cfg.maxConcurrentLoads = 4u;
    cfg.maxMountsPerFrame = 2u;
    cfg.autoResolvePattern = false;
    m_chunkManager.Configure(cfg);

    for (int32_t cz = -1; cz <= 1; ++cz) {
        for (int32_t cx = -1; cx <= 1; ++cx) {
            StackString<64> relPath;
            relPath.Format("qa_g10_chunks/chunk_%d_%d.wchunk", cx, cz);
            (void)WorldChunkManager::SaveChunkToVFS(relPath.string_view(),
                                                    WorldChunkCoord{cx, cz},
                                                    kChunkCellSize,
                                                    kMiniChunkPayload);

            StackString<96> vfsPath;
            vfsPath.Format("save:/qa_g10_chunks/chunk_%d_%d.wchunk", cx, cz);
            (void)m_chunkManager.RegisterChunk(WorldChunkCoord{cx, cz}, vfsPath.string_view());
        }
    }

    m_streamAngle = 0.0f;
    m_streamCursor = Point3D{4.0f, 0.0f, 4.0f};
    m_chunkManager.Update(*m_world, m_streamCursor);
}

void SceneQA_PhysicsAudioStreaming::SynthesizeStemBuffers() {
    const float sr = static_cast<float>(STEM_SAMPLE_RATE);
    for (uint32_t s = 0u; s < STEM_COUNT; ++s) {
        m_stemBuffers[s].assign(static_cast<size_t>(STEM_FRAMES) * 2u, 0);
    }

    for (uint32_t i = 0u; i < STEM_FRAMES; ++i) {
        const float t = static_cast<float>(i) / sr; // [0, 1) s = 2 beats @ 120 BPM
        const float beatPhase = std::fmod(t * 2.0f, 1.0f);
        const float sixteenthPhase = std::fmod(t * 8.0f, 1.0f);

        // Stem 0: Bass 110 Hz + sub 55 Hz con envolvente por beat
        const float bassEnv = 0.45f + 0.55f * std::exp(-beatPhase * 4.5f);
        const float bassSample = (std::sin(kTwoPi * 110.0f * t) * 0.65f +
                                  std::sin(kTwoPi * 55.0f * t) * 0.35f) * bassEnv * 0.30f;

        // Stem 1: Pad armonico (220 + 264 + 330 Hz)
        const float padSample = (std::sin(kTwoPi * 220.0f * t) +
                                 std::sin(kTwoPi * 264.0f * t) * 0.75f +
                                 std::sin(kTwoPi * 330.0f * t) * 0.65f) * 0.11f;

        // Stem 2: Arpegio rítmico 440 / 528 / 660 / 880 Hz (8 pasos/seg)
        const uint32_t arpStep = static_cast<uint32_t>(t * 8.0f) % 4u;
        static constexpr float kArpFreqs[4] = {440.0f, 528.0f, 660.0f, 880.0f};
        const float arpEnv = std::exp(-sixteenthPhase * 6.0f);
        const float arpSample = std::sin(kTwoPi * kArpFreqs[arpStep] * t) * arpEnv * 0.22f;

        // Stem 3: Pulso percusivo sintetico @ 2 Hz + contratiempo @ 4 Hz
        const float kickFreq = 50.0f + 95.0f * std::exp(-beatPhase * 18.0f);
        const float kickEnv = std::exp(-beatPhase * 12.0f);
        const float hatPhase = std::fmod(t * 4.0f + 0.5f, 1.0f);
        const float hatEnv = std::exp(-hatPhase * 22.0f);
        const float hatTone = std::sin(kTwoPi * 3100.0f * t) * std::cos(kTwoPi * 4700.0f * t);
        const float percSample = (std::sin(kTwoPi * kickFreq * t) * kickEnv * 0.38f) +
                                 (hatTone * hatEnv * 0.14f);

        const float raw[STEM_COUNT] = {bassSample, padSample, arpSample, percSample};
        for (uint32_t s = 0u; s < STEM_COUNT; ++s) {
            const float pan = (s == 1u) ? -0.18f : ((s == 2u) ? 0.18f : 0.0f);
            const float gainL = std::clamp(1.0f - std::max(0.0f, pan), 0.2f, 1.0f);
            const float gainR = std::clamp(1.0f + std::min(0.0f, pan), 0.2f, 1.0f);
            const int32_t lVal = static_cast<int32_t>(std::clamp(raw[s] * gainL, -0.95f, 0.95f) * 32767.0f);
            const int32_t rVal = static_cast<int32_t>(std::clamp(raw[s] * gainR, -0.95f, 0.95f) * 32767.0f);
            m_stemBuffers[s][static_cast<size_t>(i) * 2u + 0u] = static_cast<int16_t>(lVal);
            m_stemBuffers[s][static_cast<size_t>(i) * 2u + 1u] = static_cast<int16_t>(rVal);
        }
    }
}

void SceneQA_PhysicsAudioStreaming::SetupAdaptiveMusic() {
    SynthesizeStemBuffers();
    m_stemTargetActive = {true, false, false, false};
    m_nextBeatStemCursor = 1u;
    m_barGrooveActive = false;

    auto& audio = AudioManager::Instance();
    auto& mixer = audio.GetAdaptiveMixer();
    audio.LockAudioDevice();
    mixer.Reset();
    mixer.Configure(STEM_SAMPLE_RATE, 120.0f, 4u);
    for (uint32_t s = 0u; s < STEM_COUNT; ++s) {
        const float initGain = m_stemTargetActive[s] ? 0.85f : 0.0f;
        (void)mixer.SetStemBuffer(s, m_stemBuffers[s].data(), STEM_FRAMES, initGain);
    }
    mixer.SetPlaying(true);
    audio.UnlockAudioDevice();
}

void SceneQA_PhysicsAudioStreaming::OnQAEnter() {
    SetDefaultCamera(Point3D{0.0f, 4.2f, 9.6f}, 0.0f, -0.22f);

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 26.0f, 22.0f, 6.0f, 6.0f, 4u, 4u, 0.22f, 0.25f, 0.30f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_sphereMesh, kProjRadius, 18u, 12u, 1.0f, 1.0f, 1.0f);

    m_ccdEnabled = true;
    m_ccdBlockedCount = 0u;
    m_tunnelCount = 0u;
    m_windStrength = 9.5f;
    m_physicsAccum = 0.0f;
    m_streamAutoOrbit = true;
    m_lastView = Matrix4x4::Identity();
    m_lastProj = Matrix4x4::Identity();

    m_world = std::make_unique<ECSWorld>();
    m_physics = std::make_unique<RigidBodyPhysicsSystem>();

    SetupPhysicsAndCloth();
    SetupWorldChunks();
    SetupAdaptiveMusic();
}

void SceneQA_PhysicsAudioStreaming::OnQAExit() {
    WaitForGpuIdleSafe();

    auto& audio = AudioManager::Instance();
    auto& mixer = audio.GetAdaptiveMixer();
    mixer.SetPlaying(false);
    audio.LockAudioDevice();
    mixer.Reset();
    audio.UnlockAudioDevice();
    for (auto& buf : m_stemBuffers) {
        buf.clear();
        buf.shrink_to_fit();
    }

    if (m_world) {
        m_chunkManager.ClearRegistry(*m_world);
    }
    if (m_physics) {
        m_physics->Clear();
        m_physics.reset();
    }
    if (m_world) {
        m_world->Clear();
        m_world.reset();
    }

    m_wallEntity = Entity::Null;
    m_projEntity = Entity::Null;
    m_clothEntity = Entity::Null;

    m_floorMesh.Destroy();
    m_boxMesh.Destroy();
    m_sphereMesh.Destroy();

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

void SceneQA_PhysicsAudioStreaming::OnQAUpdate(float dt) {
    if (!m_world || !m_physics) return;

    bool toggleCcd = false;
    bool fireProj = false;
    bool toggleOrbit = false;
    bool queueBeatStem = false;
    bool toggleBarGroove = false;
    float windDelta = 0.0f;

    for (size_t p = 0u; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::A))         toggleCcd = true;
        if (pad.WasJustPressed(VirtualButton::X))         fireProj = true;
        if (pad.WasJustPressed(VirtualButton::DPadUp) ||
            pad.WasJustPressed(VirtualButton::DPadDown))  toggleOrbit = true;
        if (pad.IsHeld(VirtualButton::DPadLeft))          windDelta -= 1.0f;
        if (pad.IsHeld(VirtualButton::DPadRight))         windDelta += 1.0f;
        if (pad.WasJustPressed(VirtualButton::L))         queueBeatStem = true;
        if (pad.WasJustPressed(VirtualButton::R))         toggleBarGroove = true;
    }

    if (toggleCcd) {
        AudioManager::Instance().PlayClick();
        m_ccdEnabled = !m_ccdEnabled;
        LaunchProjectile();
    }
    if (fireProj) {
        AudioManager::Instance().PlayClick();
        LaunchProjectile();
    }
    if (toggleOrbit) {
        AudioManager::Instance().PlayClick();
        m_streamAutoOrbit = !m_streamAutoOrbit;
    }
    if (std::fabs(windDelta) > 0.01f) {
        m_windStrength = std::clamp(m_windStrength + windDelta * dt * 10.0f, 0.0f, 22.0f);
    }

    auto& mixer = AudioManager::Instance().GetAdaptiveMixer();
    if (queueBeatStem) {
        AudioManager::Instance().PlayClick();
        const uint32_t idx = m_nextBeatStemCursor % STEM_COUNT;
        m_stemTargetActive[idx] = !m_stemTargetActive[idx];
        (void)mixer.QueueStemGainOnNextBeat(idx, m_stemTargetActive[idx] ? 0.85f : 0.0f, 0.15f);
        m_nextBeatStemCursor = (idx == 3u) ? 1u : (idx + 1u);
    }
    if (toggleBarGroove) {
        AudioManager::Instance().PlayClick();
        m_barGrooveActive = !m_barGrooveActive;
        const float target = m_barGrooveActive ? 0.85f : 0.0f;
        for (uint32_t s = 1u; s < STEM_COUNT; ++s) {
            m_stemTargetActive[s] = m_barGrooveActive;
            (void)mixer.QueueStemGainOnNextBar(s, target, 0.25f);
        }
    }

    // Actualizar viento turbulento en tela XPBD
    if (auto* cloth = m_world->GetComponent<ClothComponent>(m_clothEntity)) {
        const float t = GetElapsedTime();
        cloth->windForce = Point3D{
            m_windStrength * (0.85f + 0.25f * std::sin(t * 2.7f)),
            0.35f + 0.25f * std::cos(t * 1.9f),
            m_windStrength * 0.42f * std::sin(t * 3.4f)
        };
    }

    // Paso fijo de fisica CCD + Tela XPBD
    constexpr float kFixedDt = 1.0f / 60.0f;
    m_physicsAccum = std::min(m_physicsAccum + dt, kFixedDt * 3.0f);
    int steps = 0;
    while (m_physicsAccum >= kFixedDt && steps < 2) {
        if (const auto* projTf = m_world->GetComponent<TransformComponent>(m_projEntity)) {
            m_prevProjPos = projTf->position;
        }
        m_physics->Update(*m_world, kFixedDt);
        ClothSimulationSystem::Update(*m_world, kFixedDt);

        if (const auto* projTf = m_world->GetComponent<TransformComponent>(m_projEntity)) {
            const auto* projRb = m_world->GetComponent<RigidBodyComponent>(m_projEntity);
            if (!m_projEvaluatedThisShot && projRb) {
                if (projRb->linearVelocity.x < -1.0f && projTf->position.x <= kWallPos.x) {
                    ++m_ccdBlockedCount;
                    m_projEvaluatedThisShot = true;
                } else if (projTf->position.x > (kWallPos.x + kWallHalfExt.x + kProjRadius + 0.15f)) {
                    ++m_tunnelCount;
                    m_projEvaluatedThisShot = true;
                }
            }
        }
        m_physicsAccum -= kFixedDt;
        ++steps;
    }

    m_projShotTimer += dt;
    if (m_projShotTimer >= 1.35f) {
        LaunchProjectile();
    }

    // Cursor de streaming .wchunk en orbita sobre grilla 3x3
    if (m_streamAutoOrbit) {
        m_streamAngle += dt * 0.65f;
        m_streamCursor.x = 4.0f + std::cos(m_streamAngle) * 7.8f;
        m_streamCursor.z = 4.0f + std::sin(m_streamAngle) * 7.8f;
    }
    m_chunkManager.Update(*m_world, m_streamCursor);
}

void SceneQA_PhysicsAudioStreaming::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_lastView = viewMatrix;
    m_lastProj = projMatrix;
    if (!m_world) return;

    auto& renderer = ForwardRendererGX2::Instance();
    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    lights.SetDirectionalLight(Point3D{0.50f, 0.82f, 0.45f}.Normalized(), Point3D{1.0f, 0.97f, 0.92f}, 32.0f);
    lights.ClearPointLights();
    lights.ClearSpotLight();

    // 1. Suelo
    MaterialPropertyBlock floorMat{};
    floorMat.ubo.albedoTint[0] = 0.82f; floorMat.ubo.albedoTint[1] = 0.85f; floorMat.ubo.albedoTint[2] = 0.90f;
    floorMat.ubo.materialParams[3] = 0.35f;
    floorMat.ubo.pbrParams[0] = 0.72f;
    floorMat.ubo.pbrParams[1] = 0.05f;
    renderer.SubmitStaticMeshPBR(m_floorMesh, Matrix4x4::Identity(), floorMat, 0u);

    // 2. Pared delgada para CCD
    MaterialPropertyBlock wallMat{};
    wallMat.ubo.albedoTint[0] = m_ccdEnabled ? 0.25f : 0.92f;
    wallMat.ubo.albedoTint[1] = m_ccdEnabled ? 0.85f : 0.32f;
    wallMat.ubo.albedoTint[2] = m_ccdEnabled ? 0.95f : 0.28f;
    wallMat.ubo.materialParams[3] = 0.35f;
    wallMat.ubo.pbrParams[0] = 0.45f;
    wallMat.ubo.pbrParams[1] = 0.20f;
    const Matrix4x4 wallModel = Matrix4x4::FromTRS(kWallPos, Quaternion::Identity(), kWallHalfExt * 2.0f);
    renderer.SubmitStaticMeshPBR(m_boxMesh, wallModel, wallMat, 0u);

    // 3. Proyectil esferico
    if (const auto* projTf = m_world->GetComponent<TransformComponent>(m_projEntity)) {
        MaterialPropertyBlock projMat{};
        projMat.ubo.albedoTint[0] = 1.0f;
        projMat.ubo.albedoTint[1] = m_ccdEnabled ? 0.88f : 0.30f;
        projMat.ubo.albedoTint[2] = 0.22f;
        projMat.ubo.materialParams[3] = 0.40f;
        projMat.ubo.pbrParams[0] = 0.28f;
        projMat.ubo.pbrParams[1] = 0.35f;
        renderer.SubmitStaticMeshPBR(m_sphereMesh,
                                     Matrix4x4::Translation(projTf->position.x, projTf->position.y, projTf->position.z),
                                     projMat, 0u);
    }

    // 4. Mastil vertical de la bandera XPBD
    MaterialPropertyBlock poleMat{};
    poleMat.ubo.albedoTint[0] = 0.75f; poleMat.ubo.albedoTint[1] = 0.78f; poleMat.ubo.albedoTint[2] = 0.82f;
    poleMat.ubo.materialParams[3] = 0.40f;
    poleMat.ubo.pbrParams[0] = 0.30f;
    poleMat.ubo.pbrParams[1] = 0.85f;
    const Matrix4x4 poleModel = Matrix4x4::FromTRS(
        Point3D{kClothOrigin.x, 1.75f, kClothOrigin.z},
        Quaternion::Identity(),
        Point3D{0.10f, 3.5f, 0.10f});
    renderer.SubmitStaticMeshPBR(m_boxMesh, poleModel, poleMat, 0u);
}

void SceneQA_PhysicsAudioStreaming::OnQARenderHUD() {
    if (!m_world) return;

    DebugDraw3D::SetMatrices(m_lastView, m_lastProj);

    // 1. Trayectoria del proyectil CCD
    if (const auto* projTf = m_world->GetComponent<TransformComponent>(m_projEntity)) {
        DebugDraw3D::DrawLine(m_prevProjPos, projTf->position, 3.0f,
                              m_ccdEnabled ? ColorRGBA::Cyan() : ColorRGBA::Red());
    }
    DebugDraw3D::DrawAABB(kWallPos - kWallHalfExt, kWallPos + kWallHalfExt, 2.0f, ColorRGBA::White());

    // 2. Malla de Tela XPBD 8x8
    if (const auto* cloth = m_world->GetComponent<ClothComponent>(m_clothEntity)) {
        const uint8_t w = cloth->width;
        const uint8_t h = cloth->height;
        for (uint8_t row = 0u; row < h; ++row) {
            for (uint8_t col = 0u; col < w; ++col) {
                const uint16_t idx = static_cast<uint16_t>(row) * static_cast<uint16_t>(w) + col;
                const ColorRGBA edgeCol = (col < 3u) ? ColorRGBA::Cyan()
                                                     : ((col < 6u) ? ColorRGBA::Yellow() : ColorRGBA::Orange());
                if (col + 1u < w) {
                    DebugDraw3D::DrawLine(cloth->positions[idx], cloth->positions[idx + 1u], 2.0f, edgeCol);
                }
                if (row + 1u < h) {
                    DebugDraw3D::DrawLine(cloth->positions[idx], cloth->positions[idx + w], 2.0f, edgeCol);
                }
            }
        }
    }

    // 3. Diorama 3D de celdas .wchunk (3x3) + cursor de streaming
    for (int32_t cz = -1; cz <= 1; ++cz) {
        for (int32_t cx = -1; cx <= 1; ++cx) {
            const WorldChunkState st = m_chunkManager.GetChunkState(WorldChunkCoord{cx, cz});
            const Point3D bMin{
                kMiniMapOrigin.x + (static_cast<float>(cx) * kChunkCellSize) * kMiniMapScale,
                kMiniMapOrigin.y,
                kMiniMapOrigin.z + (static_cast<float>(cz) * kChunkCellSize) * kMiniMapScale
            };
            const Point3D bMax{
                bMin.x + kChunkCellSize * kMiniMapScale,
                kMiniMapOrigin.y + ((st == WorldChunkState::Loaded) ? 0.55f : 0.22f),
                bMin.z + kChunkCellSize * kMiniMapScale
            };
            DebugDraw3D::DrawAABB(bMin, bMax, (st == WorldChunkState::Loaded) ? 2.5f : 1.5f, GetChunkStateColor(st));
        }
    }
    const Point3D miniCursor{
        kMiniMapOrigin.x + m_streamCursor.x * kMiniMapScale,
        kMiniMapOrigin.y + 0.45f,
        kMiniMapOrigin.z + m_streamCursor.z * kMiniMapScale
    };
    DebugDraw3D::DrawSphere(miniCursor, 0.14f, 2.0f, ColorRGBA::Yellow(), 10);

    // 4. Panel HUD Zero-Alloc
    const WorldChunkStats chunkStats = m_chunkManager.GetStats();
    const auto& mixer = AudioManager::Instance().GetAdaptiveMixer();

    Render2D::DrawBox(18, 92, 920, 154, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    StackString<128> line1;
    line1.Format(NELEO_LOC_CSTR("qag10.line1"),
                 m_ccdEnabled ? "ON" : "OFF",
                 m_ccdBlockedCount,
                 m_tunnelCount,
                 static_cast<double>(m_windStrength));

    StackString<128> line2;
    line2.Format(NELEO_LOC_CSTR("qag10.line2"),
                 chunkStats.loadedChunkCount,
                 chunkStats.registeredChunkCount,
                 chunkStats.loadedEntityCount,
                 chunkStats.totalMounts,
                 chunkStats.totalUnloads,
                 m_streamAutoOrbit ? "AUTO" : "HOLD");

    StackString<128> line3;
    line3.Format(NELEO_LOC_CSTR("qag10.line3"),
                 mixer.GetCurrentBar(),
                 mixer.GetCurrentBeat(),
                 static_cast<double>(mixer.GetStemCurrentGain(0u)),
                 static_cast<double>(mixer.GetStemCurrentGain(1u)),
                 static_cast<double>(mixer.GetStemCurrentGain(2u)),
                 static_cast<double>(mixer.GetStemCurrentGain(3u)));

    Render2D::DrawPixelString(line1.string_view(), 30, 106, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2.string_view(), 30, 136, 2, ColorRGBA{150, 255, 175, 255});
    Render2D::DrawPixelString(line3.string_view(), 30, 166, 2, ColorRGBA::White());
    Render2D::DrawPixelString(NELEO_LOC("qag10.tip"), 30, 198, 2, ColorRGBA::Yellow());
}

} // namespace Neleo
