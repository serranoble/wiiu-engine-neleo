#include "Scene/SceneQA_LightProbesAnim4thEd.hpp"
#include "Audio/AudioManager.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/IKRigComponent.hpp"
#include "Core/ECS/Components/MotionMatchingComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/MotionMatchingSystem.hpp"
#include "Core/ECS/Systems/TransformSystem.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/StackString.hpp"
#include "Graphics/Animation/AnimationClip.hpp"
#include "Graphics/Animation/Skeleton.hpp"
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

constexpr float kTwoPi = 6.28318530f;
constexpr Point3D kRigBasePos{3.6f, 0.0f, -1.6f};
constexpr uint32_t kAnimModeCount = 3u;

void SetClipTrack5(AnimationClip& clip,
                   uint32_t jointIdx,
                   const Point3D& tBase,
                   const Quaternion& r0,
                   const Quaternion& r1,
                   const Quaternion& r2,
                   const Quaternion& r3,
                   const Point3D& tMidOffset = Point3D{0.0f, 0.0f, 0.0f}) noexcept {
    JointTrack& tr = clip.tracks[jointIdx];
    tr.keyframeCount = 5u;
    const Quaternion q[5] = {r0.Normalized(), r1.Normalized(), r2.Normalized(), r3.Normalized(), r0.Normalized()};
    const float yOff[5] = {0.0f, tMidOffset.y, 0.0f, tMidOffset.y, 0.0f};
    for (uint32_t k = 0u; k < 5u; ++k) {
        const float alpha = static_cast<float>(k) / 4.0f;
        tr.keyframes[k] = JointKeyframe{
            clip.duration * alpha,
            Point3D{tBase.x + tMidOffset.x * std::sin(alpha * 3.14159265f), tBase.y + yOff[k], tBase.z},
            q[k],
            Point3D{1.0f, 1.0f, 1.0f}
        };
    }
}

struct SchedulerAnimContext {
    uint32_t animMode{0u};
};

struct SchedulerOrbitContext {
    Entity companion{Entity::Null};
    float elapsed{0.0f};
};

struct SchedulerProbeBakeContext {
    LightProbeGrid* grid{nullptr};
    const StacklessBVHBuilder::BuildResult* bvh{nullptr};
    PRNG* rng{nullptr};
    SHProbeUniformBlock* outBlock{nullptr};
    bool shEnabled{true};
    uint32_t lastBakedProbe{0u};
};

void TaskEvaluateAnimAndMM(ECSWorld& world, float dt, void* rawCtx) {
    const auto* ctx = static_cast<const SchedulerAnimContext*>(rawCtx);
    if (ctx && ctx->animMode == 2u) {
        MotionMatchingSystem::Update(world, dt);
    }
    AnimationSystem::Update(world, dt);
}

void TaskBakeOneSHProbe(ECSWorld& /*world*/, float /*dt*/, void* rawCtx) {
    auto* ctx = static_cast<SchedulerProbeBakeContext*>(rawCtx);
    if (!ctx || !ctx->grid || !ctx->bvh || !ctx->rng || !ctx->outBlock) return;
    ctx->lastBakedProbe = ctx->grid->StepStochasticBake(
        *ctx->bvh,
        Point3D{0.55f, 0.55f, 0.52f},
        Point3D{0.35f, 0.34f, 0.32f},
        Point3D{-0.25f, -0.90f, -0.35f},
        Point3D{0.95f, 0.92f, 0.86f},
        *ctx->rng,
        32u);
    (void)ctx->grid->SampleTrilinearBlock(Point3D{-3.0f, 2.0f, -1.5f},
                                          *ctx->outBlock,
                                          ctx->shEnabled ? 1.0f : 0.0f);
}

void TaskCompanionOrbit(ECSWorld& world, float /*dt*/, void* rawCtx) {
    const auto* ctx = static_cast<const SchedulerOrbitContext*>(rawCtx);
    if (!ctx || !ctx->companion.IsValid()) return;
    if (auto* tf = world.GetComponent<TransformComponent>(ctx->companion)) {
        const float a = ctx->elapsed * 1.4f;
        tf->SetPosition(Point3D{
            kRigBasePos.x + std::cos(a) * 1.65f,
            1.6f + std::sin(a * 2.0f) * 0.25f,
            kRigBasePos.z + std::sin(a) * 1.65f
        });
        tf->SetRotation(Point3D{0.0f, -a, 0.0f});
    }
}

void TaskUpdateTransforms(ECSWorld& world, float /*dt*/, void* /*rawCtx*/) {
    TransformSystem::Update(world);
}

} // namespace

struct SceneQA_LightProbesAnim4thEd::RigData {
    Skeleton skeleton{};
    AnimationClip clipIdle{};
    AnimationClip clipWalk{};
    AnimationClip clipRun{};
    AnimationClip clipStrafeL{};
    AnimationClip clipStrafeR{};
    CompressedAnimationClip compressedRun{};
    MotionMatchingDatabase mmDb{};
    SchedulerAnimContext animCtx{};
    SchedulerOrbitContext orbitCtx{};
    SchedulerProbeBakeContext probeCtx{};
};

SceneQA_LightProbesAnim4thEd::SceneQA_LightProbesAnim4thEd() noexcept = default;

SceneQA_LightProbesAnim4thEd::~SceneQA_LightProbesAnim4thEd() {
    OnQAExit();
}

const char* SceneQA_LightProbesAnim4thEd::GetAnimModeName() const noexcept {
    switch (m_animMode) {
        case 0u: return "STATE MACHINE (IDLE/WALK/RUN)";
        case 1u: return "BLENDSPACE 2D (STRAFE/SPEED)";
        case 2u: return "MOTION MATCHING (SIMD Z-SCORE)";
        default: return "ANIM";
    }
}

void SceneQA_LightProbesAnim4thEd::InitializeCornellProbes() {
    m_probeRng.SetSeed(0x611C0FFEE4ULL);
    (void)m_probeGrid.Configure(Point3D{-5.6f, 0.6f, -3.9f}, Point3D{-0.4f, 4.6f, 0.9f}, 2u, 2u, 2u);

    // Primitivas proxy de la Cornell Box para rebote cromatico estocastico real (rojo izq / azul der)
    const StacklessBVHBuilder::SpherePrim cornellPrims[8] = {
        {Point3D{-6.2f, 2.5f, -2.5f}, 1.8f, {0.96f, 0.12f, 0.10f, 0.05f}},
        {Point3D{-6.2f, 2.5f,  0.2f}, 1.8f, {0.96f, 0.14f, 0.12f, 0.05f}},
        {Point3D{ 0.2f, 2.5f, -2.5f}, 1.8f, {0.10f, 0.34f, 0.96f, 0.05f}},
        {Point3D{ 0.2f, 2.5f,  0.2f}, 1.8f, {0.12f, 0.36f, 0.96f, 0.05f}},
        {Point3D{-3.0f, 5.2f, -1.5f}, 1.4f, {1.00f, 0.96f, 0.88f, 0.15f}},
        {Point3D{-3.0f, -0.8f, -1.5f}, 1.8f, {0.72f, 0.72f, 0.70f, 0.05f}},
        {Point3D{-3.0f, 2.5f, -4.6f}, 1.9f, {0.76f, 0.75f, 0.72f, 0.05f}},
        {Point3D{-2.0f, 1.3f, -2.2f}, 0.9f, {0.86f, 0.86f, 0.84f, 0.10f}}
    };
    StacklessBVHBuilder::Build(cornellPrims, 8u, m_probeBvh);
    m_activeShBlock = SHProbeUniformBlock{};
}

void SceneQA_LightProbesAnim4thEd::InitializeAnimRigAndScheduler() {
    if (!m_world || !m_rig) return;

    Skeleton& skel = m_rig->skeleton;
    skel = Skeleton{};
    skel.jointCount = 7u;

    const char* names[7] = {"Root", "Spine", "Head", "ArmL", "ArmR", "LegL", "LegR"};
    const int16_t parents[7] = {-1, 0, 1, 1, 1, 0, 0};
    const Point3D offsets[7] = {
        {0.0f, 0.95f, 0.0f},
        {0.0f, 0.65f, 0.0f},
        {0.0f, 0.55f, 0.0f},
        {-0.48f, 0.35f, 0.0f},
        { 0.48f, 0.35f, 0.0f},
        {-0.22f, -0.50f, 0.0f},
        { 0.22f, -0.50f, 0.0f}
    };
    for (uint32_t j = 0u; j < 7u; ++j) {
        std::snprintf(skel.joints[j].name, sizeof(skel.joints[j].name), "%s", names[j]);
        skel.joints[j].parentIndex = parents[j];
        skel.joints[j].localBindPose = Matrix4x4::Translation(offsets[j].x, offsets[j].y, offsets[j].z);
    }

    auto initClip = [&](AnimationClip& clip, const char* clipName, float dur) {
        clip = AnimationClip{};
        std::snprintf(clip.name, sizeof(clip.name), "%s", clipName);
        clip.duration = dur;
        clip.frameRate = 30.0f;
        clip.isLooping = true;
        clip.jointCount = 7u;
        for (uint32_t j = 0u; j < 7u; ++j) {
            SetClipTrack5(clip, j, offsets[j],
                          Quaternion::Identity(), Quaternion::Identity(),
                          Quaternion::Identity(), Quaternion::Identity());
        }
    };

    initClip(m_rig->clipIdle, "Idle", 1.2f);
    initClip(m_rig->clipWalk, "Walk", 0.90f);
    initClip(m_rig->clipRun, "Run", 0.52f);
    initClip(m_rig->clipStrafeL, "StrafeL", 0.78f);
    initClip(m_rig->clipStrafeR, "StrafeR", 0.78f);

    const Point3D axX{1.0f, 0.0f, 0.0f};
    const Point3D axY{0.0f, 1.0f, 0.0f};
    const Point3D axZ{0.0f, 0.0f, 1.0f};

    // Idle
    SetClipTrack5(m_rig->clipIdle, 0u, offsets[0],
                  Quaternion::Identity(), Quaternion::FromAxisAngle(axY, 0.06f),
                  Quaternion::Identity(), Quaternion::FromAxisAngle(axY, -0.06f),
                  Point3D{0.0f, 0.04f, 0.0f});

    // Walk
    SetClipTrack5(m_rig->clipWalk, 0u, offsets[0],
                  Quaternion::FromAxisAngle(axY, -0.10f), Quaternion::FromAxisAngle(axY, 0.10f),
                  Quaternion::FromAxisAngle(axY, -0.10f), Quaternion::FromAxisAngle(axY, 0.10f),
                  Point3D{0.0f, 0.07f, 0.0f});
    SetClipTrack5(m_rig->clipWalk, 3u, offsets[3],
                  Quaternion::FromAxisAngle(axX, -0.45f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX,  0.45f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipWalk, 4u, offsets[4],
                  Quaternion::FromAxisAngle(axX,  0.45f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX, -0.45f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipWalk, 5u, offsets[5],
                  Quaternion::FromAxisAngle(axX,  0.50f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX, -0.50f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipWalk, 6u, offsets[6],
                  Quaternion::FromAxisAngle(axX, -0.50f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX,  0.50f), Quaternion::Identity());

    // Run
    SetClipTrack5(m_rig->clipRun, 0u, offsets[0],
                  Quaternion::FromAxisAngle(axX, 0.24f), Quaternion::FromAxisAngle(axX, 0.30f),
                  Quaternion::FromAxisAngle(axX, 0.24f), Quaternion::FromAxisAngle(axX, 0.30f),
                  Point3D{0.0f, 0.14f, 0.0f});
    SetClipTrack5(m_rig->clipRun, 3u, offsets[3],
                  Quaternion::FromAxisAngle(axX, -0.95f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX,  0.90f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipRun, 4u, offsets[4],
                  Quaternion::FromAxisAngle(axX,  0.90f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX, -0.95f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipRun, 5u, offsets[5],
                  Quaternion::FromAxisAngle(axX,  0.95f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX, -0.90f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipRun, 6u, offsets[6],
                  Quaternion::FromAxisAngle(axX, -0.90f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axX,  0.95f), Quaternion::Identity());

    // Strafe Left / Right
    SetClipTrack5(m_rig->clipStrafeL, 1u, offsets[1],
                  Quaternion::FromAxisAngle(axZ, 0.18f), Quaternion::FromAxisAngle(axZ, 0.24f),
                  Quaternion::FromAxisAngle(axZ, 0.18f), Quaternion::FromAxisAngle(axZ, 0.24f));
    SetClipTrack5(m_rig->clipStrafeL, 5u, offsets[5],
                  Quaternion::FromAxisAngle(axZ, 0.40f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axZ, -0.30f), Quaternion::Identity());
    SetClipTrack5(m_rig->clipStrafeR, 1u, offsets[1],
                  Quaternion::FromAxisAngle(axZ, -0.18f), Quaternion::FromAxisAngle(axZ, -0.24f),
                  Quaternion::FromAxisAngle(axZ, -0.18f), Quaternion::FromAxisAngle(axZ, -0.24f));
    SetClipTrack5(m_rig->clipStrafeR, 6u, offsets[6],
                  Quaternion::FromAxisAngle(axZ, -0.40f), Quaternion::Identity(),
                  Quaternion::FromAxisAngle(axZ,  0.30f), Quaternion::Identity());

    // Compresion Smallest-Three 4 B + cuantizacion 16-bit sobre clipRun
    m_rig->compressedRun.CompressFrom(m_rig->clipRun, 1e-3f, 2e-3f, 1e-3f);
    m_compressionRatio = m_rig->compressedRun.GetCompressionRatio(m_rig->clipRun);
    uint32_t rawKf = 0u;
    for (uint32_t j = 0u; j < m_rig->clipRun.jointCount; ++j) {
        rawKf += m_rig->clipRun.tracks[j].keyframeCount;
    }
    m_rawClipBytes = rawKf * static_cast<uint32_t>(sizeof(JointKeyframe));
    m_compressedClipBytes = m_rig->compressedRun.GetTotalKeyframeCount() *
                            static_cast<uint32_t>(sizeof(CompressedJointKeyframe));

    // Base de datos de Motion Matching (5 clips x 8 frames)
    auto& db = m_rig->mmDb;
    db.Clear();
    const uint16_t idIdle = db.AddClip(&m_rig->clipIdle);
    const uint16_t idWalk = db.AddClip(&m_rig->clipWalk);
    const uint16_t idRun = db.AddClip(&m_rig->clipRun);
    const uint16_t idStrL = db.AddClip(&m_rig->clipStrafeL);
    const uint16_t idStrR = db.AddClip(&m_rig->clipStrafeR);

    auto addClipFrames = [&](uint16_t cid, const AnimationClip& clip, float vx, float vz) {
        for (uint32_t k = 0u; k < 8u; ++k) {
            const float phase = static_cast<float>(k) / 8.0f;
            MotionFeatureVector fv{};
            fv.SetTrajectoryPoint(0u, vx * 0.2f, vz * 0.2f);
            fv.SetTrajectoryPoint(1u, vx * 0.4f, vz * 0.4f);
            fv.SetTrajectoryPoint(2u, vx * 0.6f, vz * 0.6f);
            const float mag = std::sqrt(vx * vx + vz * vz);
            fv.SetTrajectoryDir((mag > 1e-3f) ? (vx / mag) : 0.0f, (mag > 1e-3f) ? (vz / mag) : 1.0f);
            fv.SetHipVelXZ(vx, vz);
            fv.SetFeetPosXZ(-0.22f, std::sin(phase * kTwoPi) * 0.35f,
                             0.22f, -std::sin(phase * kTwoPi) * 0.35f);
            (void)db.AddFrame(cid, clip.duration * phase, fv);
        }
    };
    addClipFrames(idIdle, m_rig->clipIdle, 0.0f, 0.0f);
    addClipFrames(idWalk, m_rig->clipWalk, 0.0f, 2.2f);
    addClipFrames(idRun,  m_rig->clipRun,  0.0f, 5.5f);
    addClipFrames(idStrL, m_rig->clipStrafeL, -2.5f, 1.5f);
    addClipFrames(idStrR, m_rig->clipStrafeR,  2.5f, 1.5f);
    db.ComputeNormalizationStats();

    // Entidades ECS
    m_world->Clear();
    m_rigEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_rigEntity, kRigBasePos);
    m_world->AddComponent<SkeletalMeshComponent>(m_rigEntity, &m_rig->skeleton);
    auto& anim = m_world->AddComponent<AnimatorComponent>(m_rigEntity);

    // Configurar StateMachine (param 0 = speed)
    anim.stateMachine.Clear();
    const uint8_t stIdle = anim.stateMachine.AddState(&m_rig->clipIdle, true, 1.0f);
    const uint8_t stWalk = anim.stateMachine.AddState(&m_rig->clipWalk, true, 1.0f);
    const uint8_t stRun  = anim.stateMachine.AddState(&m_rig->clipRun,  true, 1.0f);
    const uint8_t pSpeed = anim.stateMachine.AddParam(ASMParamType::Float);
    (void)anim.stateMachine.AddTransition(stIdle, stWalk, pSpeed, ASMCompareOp::Greater, 0.25f, 0.18f);
    (void)anim.stateMachine.AddTransition(stWalk, stRun,  pSpeed, ASMCompareOp::Greater, 0.70f, 0.18f);
    (void)anim.stateMachine.AddTransition(stRun,  stWalk, pSpeed, ASMCompareOp::Less,    0.60f, 0.18f);
    (void)anim.stateMachine.AddTransition(stWalk, stIdle, pSpeed, ASMCompareOp::Less,    0.15f, 0.18f);

    auto& mm = m_world->AddComponent<MotionMatchingComponent>(m_rigEntity);
    mm.Configure(&m_rig->mmDb, 0.10f, 0.16f, 0.03f);
    mm.enabled = false;

    m_companionEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_companionEntity, kRigBasePos + Point3D{1.65f, 1.6f, 0.0f});

    // Registrar 3 fases disjuntas en ECSConcurrentScheduler (0 Data Hazards):
    // Fase 0 (paralela): Anim/MM (declara lectura de TransformComponent/IKRigComponent por IKSystem) + SH L2 Bake
    // Fase 1: Orbita de entidad companera sobre TransformComponent
    // Fase 2: Sincronizacion de jerarquia TransformSystem
    m_scheduler.Clear();
    const uint64_t tfBit = ECSComponentBit<TransformComponent>();
    const uint64_t hierBit = ECSComponentBit<HierarchyComponent>();
    const uint64_t ikBit = ECSComponentBit<IKRigComponent>();
    const uint64_t animRead = ECSComponentBit<MotionMatchingComponent>() | tfBit | ikBit;
    const uint64_t animWrite = ECSComponentBit<MotionMatchingComponent>() |
                               ECSComponentBit<AnimatorComponent>() |
                               ECSComponentBit<SkeletalMeshComponent>();

    m_rig->animCtx.animMode = m_animMode;
    m_rig->orbitCtx.companion = m_companionEntity;
    m_rig->orbitCtx.elapsed = 0.0f;
    m_rig->probeCtx.grid = &m_probeGrid;
    m_rig->probeCtx.bvh = &m_probeBvh;
    m_rig->probeCtx.rng = &m_probeRng;
    m_rig->probeCtx.outBlock = &m_activeShBlock;
    m_rig->probeCtx.shEnabled = m_shEnabled;
    m_rig->probeCtx.lastBakedProbe = 0u;

    (void)m_scheduler.AddTask(0u, TaskEvaluateAnimAndMM, animRead, animWrite, &m_rig->animCtx, "AnimAndMM");
    (void)m_scheduler.AddTask(0u, TaskBakeOneSHProbe, 0ULL, 0ULL, &m_rig->probeCtx, "ProbeBakeSH");
    (void)m_scheduler.AddTask(1u, TaskCompanionOrbit, tfBit, tfBit, &m_rig->orbitCtx, "CompanionOrbit");
    (void)m_scheduler.AddTask(2u, TaskUpdateTransforms, tfBit | hierBit, tfBit | hierBit, nullptr, "TransformSync");

    ApplyAnimationMode(m_animMode);
    m_scheduler.Execute(*m_world, 0.0f);
}

void SceneQA_LightProbesAnim4thEd::ApplyAnimationMode(uint32_t mode) {
    m_animMode = mode % kAnimModeCount;
    if (!m_world || !m_rig || !m_rigEntity.IsValid()) return;

    auto* anim = m_world->GetComponent<AnimatorComponent>(m_rigEntity);
    auto* mm = m_world->GetComponent<MotionMatchingComponent>(m_rigEntity);
    if (!anim || !mm) return;

    m_rig->animCtx.animMode = m_animMode;
    if (m_animMode == 0u) {
        mm->enabled = false;
        (void)anim->stateMachine.SetFloat(0u, m_paramY);
        (void)anim->EnableStateMachine(0u);
    } else if (m_animMode == 1u) {
        mm->enabled = false;
        anim->SetBlendSpace2D(&m_rig->clipStrafeL, &m_rig->clipStrafeR,
                              &m_rig->clipWalk, &m_rig->clipRun,
                              -1.0f, 1.0f, 0.0f, 1.0f, true);
        anim->SetBlendSpace2DParameters(m_paramX, m_paramY);
    } else {
        anim->DisableStateMachine();
        anim->ClearBlendSpace2D();
        mm->Configure(&m_rig->mmDb, 0.08f, 0.14f, 0.02f);
        mm->enabled = true;
    }
}

void SceneQA_LightProbesAnim4thEd::OnQAEnter() {
    SetDefaultCamera(Point3D{0.3f, 3.6f, 9.8f}, 0.0f, -0.14f);

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_sphereMesh, 0.85f, 20u, 14u, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_probeSphereMesh, 0.22f, 14u, 10u, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_jointSphereMesh, 0.13f, 12u, 8u, 1.0f, 1.0f, 1.0f);

    m_shEnabled = true;
    m_lastBakedProbe = 0u;
    m_animMode = 0u;
    m_paramX = 0.0f;
    m_paramY = 0.45f;
    m_lastView = Matrix4x4::Identity();
    m_lastProj = Matrix4x4::Identity();

    m_world = std::make_unique<ECSWorld>();
    m_rig = std::make_unique<RigData>();

    InitializeCornellProbes();
    InitializeAnimRigAndScheduler();
}

void SceneQA_LightProbesAnim4thEd::OnQAExit() {
    WaitForGpuIdleSafe();
    ForwardRendererGX2::Instance().ClearActiveSHProbe();

    m_scheduler.Clear();
    if (m_world) {
        m_world->Clear();
        m_world.reset();
    }
    m_rig.reset();
    m_rigEntity = Entity::Null;
    m_companionEntity = Entity::Null;

    m_boxMesh.Destroy();
    m_sphereMesh.Destroy();
    m_probeSphereMesh.Destroy();
    m_jointSphereMesh.Destroy();

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

void SceneQA_LightProbesAnim4thEd::OnQAUpdate(float dt) {
    if (!m_world || !m_rig) return;

    bool toggleSh = false;
    bool cycleAnimMode = false;
    float dx = 0.0f;
    float dy = 0.0f;

    for (size_t p = 0u; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::A)) toggleSh = true;
        if (pad.WasJustPressed(VirtualButton::X)) cycleAnimMode = true;
        if (pad.IsHeld(VirtualButton::DPadLeft))  dx -= 1.0f;
        if (pad.IsHeld(VirtualButton::DPadRight)) dx += 1.0f;
        if (pad.IsHeld(VirtualButton::DPadDown))  dy -= 1.0f;
        if (pad.IsHeld(VirtualButton::DPadUp))    dy += 1.0f;
    }

    if (toggleSh) {
        AudioManager::Instance().PlayClick();
        m_shEnabled = !m_shEnabled;
    }
    if (cycleAnimMode) {
        AudioManager::Instance().PlayClick();
        ApplyAnimationMode((m_animMode + 1u) % kAnimModeCount);
    }

    if (std::fabs(dx) > 0.01f) {
        m_paramX = std::clamp(m_paramX + dx * dt * 1.4f, -1.0f, 1.0f);
    }
    if (std::fabs(dy) > 0.01f) {
        m_paramY = std::clamp(m_paramY + dy * dt * 1.0f, 0.0f, 1.0f);
    }

    if (auto* anim = m_world->GetComponent<AnimatorComponent>(m_rigEntity)) {
        if (m_animMode == 0u) {
            (void)anim->stateMachine.SetFloat(0u, m_paramY);
        } else if (m_animMode == 1u) {
            anim->SetBlendSpace2DParameters(m_paramX, m_paramY);
        }
    }
    if (auto* mm = m_world->GetComponent<MotionMatchingComponent>(m_rigEntity)) {
        if (m_animMode == 2u) {
            const float vx = m_paramX * 2.8f;
            const float vz = m_paramY * 5.5f;
            const float mag = std::sqrt(vx * vx + vz * vz);
            mm->desiredQuery = MotionFeatureVector{};
            mm->desiredQuery.SetTrajectoryPoint(0u, vx * 0.2f, vz * 0.2f);
            mm->desiredQuery.SetTrajectoryPoint(1u, vx * 0.4f, vz * 0.4f);
            mm->desiredQuery.SetTrajectoryPoint(2u, vx * 0.6f, vz * 0.6f);
            mm->desiredQuery.SetTrajectoryDir((mag > 1e-3f) ? (vx / mag) : 0.0f,
                                              (mag > 1e-3f) ? (vz / mag) : 1.0f);
            mm->desiredQuery.SetHipVelXZ(vx, vz);
        }
    }

    m_rig->animCtx.animMode = m_animMode;
    m_rig->orbitCtx.elapsed = GetElapsedTime();
    m_rig->probeCtx.shEnabled = m_shEnabled;
    m_scheduler.Execute(*m_world, dt);
    m_lastBakedProbe = m_rig->probeCtx.lastBakedProbe;
}

void SceneQA_LightProbesAnim4thEd::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_lastView = viewMatrix;
    m_lastProj = projMatrix;
    if (!m_world) return;

    auto& renderer = ForwardRendererGX2::Instance();
    if (m_shEnabled) {
        renderer.SetActiveSHProbe(m_activeShBlock);
    } else {
        renderer.ClearActiveSHProbe();
    }

    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    lights.SetDirectionalLight(Point3D{0.25f, 0.90f, 0.35f}.Normalized(), Point3D{0.95f, 0.94f, 0.90f}, 32.0f);
    lights.ClearPointLights();
    lights.AddPointLight(Point3D{-3.0f, 4.7f, -1.5f}, 11.0f, Point3D{1.0f, 0.96f, 0.88f}, 12.0f);
    lights.ClearSpotLight();

    auto submitBox = [&](const Point3D& pos, const Point3D& size, float r, float g, float b, float rough, float metal) {
        MaterialPropertyBlock mat{};
        mat.ubo.albedoTint[0] = r;
        mat.ubo.albedoTint[1] = g;
        mat.ubo.albedoTint[2] = b;
        mat.ubo.materialParams[3] = 0.25f;
        mat.ubo.pbrParams[0] = rough;
        mat.ubo.pbrParams[1] = metal;
        renderer.SubmitStaticMeshPBR(m_boxMesh, Matrix4x4::FromTRS(pos, Quaternion::Identity(), size), mat, 0u);
    };

    // 1. Cornell Box (Izq rojo calido, Der azul frio, fondo/suelo/techo neutros)
    submitBox(Point3D{-6.2f, 2.6f, -1.5f}, Point3D{0.25f, 5.2f, 6.0f}, 0.92f, 0.16f, 0.14f, 0.78f, 0.02f);
    submitBox(Point3D{ 0.2f, 2.6f, -1.5f}, Point3D{0.25f, 5.2f, 6.0f}, 0.14f, 0.36f, 0.94f, 0.78f, 0.02f);
    submitBox(Point3D{-3.0f, 2.6f, -4.5f}, Point3D{6.65f, 5.2f, 0.25f}, 0.76f, 0.76f, 0.74f, 0.82f, 0.02f);
    submitBox(Point3D{-3.0f, 5.2f, -1.5f}, Point3D{6.65f, 0.25f, 6.0f}, 0.76f, 0.76f, 0.74f, 0.85f, 0.02f);
    submitBox(Point3D{-3.0f, -0.125f, -1.5f}, Point3D{6.65f, 0.25f, 6.0f}, 0.74f, 0.74f, 0.72f, 0.80f, 0.02f);

    // Objetos neutros dentro de la Cornell Box para apreciar SH L2
    submitBox(Point3D{-2.0f, 1.35f, -2.2f}, Point3D{1.25f, 2.7f, 1.25f}, 0.90f, 0.90f, 0.88f, 0.60f, 0.05f);
    {
        MaterialPropertyBlock sphereMat{};
        sphereMat.ubo.albedoTint[0] = 0.90f; sphereMat.ubo.albedoTint[1] = 0.90f; sphereMat.ubo.albedoTint[2] = 0.88f;
        sphereMat.ubo.materialParams[3] = 0.25f;
        sphereMat.ubo.pbrParams[0] = 0.50f;
        sphereMat.ubo.pbrParams[1] = 0.05f;
        renderer.SubmitStaticMeshPBR(m_sphereMesh, Matrix4x4::Translation(-3.9f, 0.88f, -1.4f), sphereMat, 0u);
    }

    // 2. Esferas de irradiancia por cada sonda SH L2 (2x2x2)
    for (uint32_t i = 0u; i < m_probeGrid.GetProbeCount(); ++i) {
        const Point3D pPos = m_probeGrid.GetProbeWorldPosition(i);
        const SHProbeL2* probe = m_probeGrid.GetProbe(i);
        Point3D irr{0.5f, 0.5f, 0.5f};
        if (probe) {
            irr = probe->EvaluateIrradiance(Point3D{0.0f, 1.0f, 0.0f});
        }
        MaterialPropertyBlock pMat{};
        pMat.ubo.albedoTint[0] = std::clamp(irr.x, 0.08f, 1.0f);
        pMat.ubo.albedoTint[1] = std::clamp(irr.y, 0.08f, 1.0f);
        pMat.ubo.albedoTint[2] = std::clamp(irr.z, 0.08f, 1.0f);
        pMat.ubo.materialParams[3] = 0.90f;
        pMat.ubo.pbrParams[0] = 0.25f;
        pMat.ubo.pbrParams[1] = 0.0f;
        renderer.SubmitStaticMeshPBR(m_probeSphereMesh, Matrix4x4::Translation(pPos.x, pPos.y, pPos.z), pMat, 1u);
    }

    // 3. Plataforma derecha del rig + marcador orbital de la tarea concurrente ECS
    submitBox(Point3D{kRigBasePos.x, -0.10f, kRigBasePos.z}, Point3D{4.4f, 0.20f, 4.4f}, 0.26f, 0.30f, 0.36f, 0.65f, 0.10f);
    if (const auto* compTf = m_world->GetComponent<TransformComponent>(m_companionEntity)) {
        MaterialPropertyBlock orbMat{};
        orbMat.ubo.albedoTint[0] = 0.25f; orbMat.ubo.albedoTint[1] = 0.92f; orbMat.ubo.albedoTint[2] = 0.98f;
        orbMat.ubo.materialParams[3] = 0.60f;
        orbMat.ubo.pbrParams[0] = 0.22f;
        orbMat.ubo.pbrParams[1] = 0.40f;
        renderer.SubmitStaticMeshPBR(m_probeSphereMesh, compTf->worldMatrix, orbMat, 0u);
    }

    // 4. Articulaciones del esqueleto animado
    if (const auto* skelMesh = m_world->GetComponent<SkeletalMeshComponent>(m_rigEntity)) {
        if (skelMesh->IsValid()) {
            const Matrix4x4 rigRoot = Matrix4x4::Translation(kRigBasePos.x, kRigBasePos.y, kRigBasePos.z);
            MaterialPropertyBlock jointMat{};
            jointMat.ubo.albedoTint[0] = 0.98f;
            jointMat.ubo.albedoTint[1] = (m_animMode == 2u) ? 0.45f : 0.85f;
            jointMat.ubo.albedoTint[2] = (m_animMode == 1u) ? 0.95f : 0.25f;
            jointMat.ubo.materialParams[3] = 0.40f;
            jointMat.ubo.pbrParams[0] = 0.32f;
            jointMat.ubo.pbrParams[1] = 0.25f;
            for (uint32_t j = 0u; j < skelMesh->jointCount; ++j) {
                renderer.SubmitStaticMeshPBR(m_jointSphereMesh, rigRoot * skelMesh->worldPoses[j], jointMat, 0u);
            }
        }
    }
}

void SceneQA_LightProbesAnim4thEd::OnQARenderHUD() {
    if (!m_world || !m_rig) return;

    DebugDraw3D::SetMatrices(m_lastView, m_lastProj);

    // Resaltar sonda horneada en este cuadro
    if (m_lastBakedProbe < m_probeGrid.GetProbeCount()) {
        DebugDraw3D::DrawSphere(m_probeGrid.GetProbeWorldPosition(m_lastBakedProbe),
                               0.32f, 2.5f,
                               m_shEnabled ? ColorRGBA::Yellow() : ColorRGBA{160, 160, 160, 220},
                               12);
    }

    // Esqueleto 3D animado con DebugDraw3D
    if (const auto* skelMesh = m_world->GetComponent<SkeletalMeshComponent>(m_rigEntity)) {
        if (skelMesh->IsValid()) {
            for (uint32_t j = 0u; j < skelMesh->jointCount; ++j) {
                const int16_t pIdx = m_rig->skeleton.joints[j].parentIndex;
                if (pIdx >= 0 && static_cast<uint32_t>(pIdx) < skelMesh->jointCount) {
                    const Point3D pA = kRigBasePos + skelMesh->worldPoses[pIdx].GetTranslation();
                    const Point3D pB = kRigBasePos + skelMesh->worldPoses[j].GetTranslation();
                    DebugDraw3D::DrawLine(pA, pB, 3.0f, ColorRGBA::Green());
                }
            }
        }
    }

    // Panel HUD Zero-Alloc
    const ECSSchedulerStats schedStats = m_scheduler.GetStats();
    const auto* anim = m_world->GetComponent<AnimatorComponent>(m_rigEntity);
    const auto* mm = m_world->GetComponent<MotionMatchingComponent>(m_rigEntity);
    const uint32_t smState = anim ? static_cast<uint32_t>(anim->stateMachine.GetCurrentState()) : 0u;
    const uint32_t mmEntry = mm ? mm->currentEntryIndex : 0u;

    Render2D::DrawBox(18, 92, 920, 154, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    StackString<128> line1;
    line1.Format(NELEO_LOC_CSTR("qag11.line1"),
                 m_shEnabled ? "ON" : "OFF",
                 m_lastBakedProbe,
                 m_probeGrid.GetProbeCount());

    StackString<128> line2;
    line2.Format(NELEO_LOC_CSTR("qag11.line2"),
                 GetAnimModeName(),
                 static_cast<double>(m_paramX),
                 static_cast<double>(m_paramY),
                 (m_animMode == 0u) ? smState : ((m_animMode == 2u) ? mmEntry : 0u));

    StackString<128> line3;
    line3.Format(NELEO_LOC_CSTR("qag11.line3"),
                 static_cast<double>(m_compressionRatio),
                 m_rawClipBytes,
                 m_compressedClipBytes,
                 schedStats.phaseCount,
                 schedStats.lastExecutedTasks,
                 schedStats.lastParallelDispatches,
                 schedStats.rejectedHazardCount);

    Render2D::DrawPixelString(line1.string_view(), 30, 106, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2.string_view(), 30, 136, 2, ColorRGBA::White());
    Render2D::DrawPixelString(line3.string_view(), 30, 166, 2, ColorRGBA{150, 255, 175, 255});
    Render2D::DrawPixelString(NELEO_LOC("qag11.tip"), 30, 198, 2, ColorRGBA::Yellow());
}

} // namespace Neleo
