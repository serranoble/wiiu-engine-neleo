#include "Scene/SceneQA_GameplaySystems.hpp"
#include "Audio/AudioManager.hpp"
#include "Core/ECS/ComponentReflection.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/ColliderComponent.hpp"
#include "Core/ECS/Components/RigidBodyComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/SceneSerializer.hpp"
#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/CollisionSystem.hpp"
#include "Core/ECS/Systems/RigidBodyPhysicsSystem.hpp"
#include "Core/StackString.hpp"
#include "Graphics/Animation/AnimationClip.hpp"
#include "Graphics/Animation/Skeleton.hpp"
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
constexpr float kHingeLimitRad = 1.0471975f; // +/- 60 deg
constexpr Point3D kHingePivot{0.0f, 1.6f, -1.6f};
constexpr Point3D kRigBasePos{3.6f, 0.0f, -1.4f};

constexpr const char kGameplaySceneWScene[] =
    "[Prefab \"OBBCrate\"]\n"
    "Collider.shape = 2\n"
    "Collider.halfExtents = 0.65, 0.50, 0.50\n"
    "Collider.isStatic = false\n"
    "Collider.layer = 16\n"
    "RigidBody.motionType = 2\n"
    "RigidBody.mass = 2.0\n"
    "RigidBody.restitution = 0.30\n"
    "RigidBody.friction = 0.55\n"
    "RigidBody.canSleep = false\n"
    "\n"
    "[Entity \"Floor\"]\n"
    "Transform.position = 0.0, -0.5, 0.0\n"
    "Collider.shape = 1\n"
    "Collider.halfExtents = 14.0, 0.5, 14.0\n"
    "Collider.isStatic = true\n"
    "Collider.layer = 2\n"
    "RigidBody.motionType = 0\n"
    "\n"
    "[Entity \"OBB_0\" : OBBCrate]\n"
    "Transform.position = -3.4, 0.65, -1.5\n"
    "Collider.orientation = 0.0, 0.38268, 0.0, 0.92388\n"
    "\n"
    "[Entity \"OBB_1\" : OBBCrate]\n"
    "Transform.position = -3.1, 2.35, -1.35\n"
    "Collider.orientation = 0.25882, 0.0, 0.0, 0.96593\n"
    "\n"
    "[Entity \"OBB_2\" : OBBCrate]\n"
    "Transform.position = -1.7, 0.85, 0.65\n"
    "Collider.orientation = 0.0, -0.25882, 0.25882, 0.93038\n"
    "\n"
    "[Entity \"HingeDoor\"]\n"
    "Transform.position = 0.75, 1.6, -1.6\n"
    "Collider.shape = 2\n"
    "Collider.halfExtents = 0.75, 0.90, 0.12\n"
    "Collider.orientation = 0.0, 0.0, 0.0, 1.0\n"
    "Collider.isStatic = false\n"
    "Collider.layer = 16\n"
    "RigidBody.motionType = 2\n"
    "RigidBody.mass = 2.5\n"
    "RigidBody.linearDamping = 0.08\n"
    "RigidBody.angularDamping = 0.12\n"
    "RigidBody.gravityScale = 0.0\n"
    "RigidBody.canSleep = false\n";

void DrawOBBWireframe(const Point3D& center,
                      const Point3D& halfExt,
                      const Quaternion& orient,
                      float width,
                      const ColorRGBA& color) noexcept {
    static constexpr int kEdges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };
    const Point3D localCorners[8] = {
        {-halfExt.x, -halfExt.y, -halfExt.z},
        { halfExt.x, -halfExt.y, -halfExt.z},
        { halfExt.x,  halfExt.y, -halfExt.z},
        {-halfExt.x,  halfExt.y, -halfExt.z},
        {-halfExt.x, -halfExt.y,  halfExt.z},
        { halfExt.x, -halfExt.y,  halfExt.z},
        { halfExt.x,  halfExt.y,  halfExt.z},
        {-halfExt.x,  halfExt.y,  halfExt.z}
    };
    Point3D worldCorners[8]{};
    const Quaternion q = orient.Normalized();
    for (int i = 0; i < 8; ++i) {
        worldCorners[i] = center + q.Rotate(localCorners[i]);
    }
    for (int e = 0; e < 12; ++e) {
        DebugDraw3D::DrawLine(worldCorners[kEdges[e][0]], worldCorners[kEdges[e][1]], width, color);
    }
}

void ConfigureJointKeyframes(AnimationClip& clip,
                             uint32_t jointIdx,
                             const Point3D& t0, const Quaternion& r0,
                             const Point3D& t1, const Quaternion& r1,
                             const Point3D& t2, const Quaternion& r2) noexcept {
    JointTrack& tr = clip.tracks[jointIdx];
    tr.keyframeCount = 3u;
    tr.keyframes[0] = JointKeyframe{0.0f, t0, r0.Normalized(), Point3D{1.0f, 1.0f, 1.0f}};
    tr.keyframes[1] = JointKeyframe{clip.duration * 0.5f, t1, r1.Normalized(), Point3D{1.0f, 1.0f, 1.0f}};
    tr.keyframes[2] = JointKeyframe{clip.duration, t2, r2.Normalized(), Point3D{1.0f, 1.0f, 1.0f}};
}

} // namespace

struct SceneQA_GameplaySystems::RigData {
    Skeleton skeleton{};
    AnimationClip clipIdle{};
    AnimationClip clipWalk{};
    AnimationClip clipRun{};
    AnimationClip clipAddRef{};
    AnimationClip clipAddWave{};
};

SceneQA_GameplaySystems::SceneQA_GameplaySystems() noexcept = default;

SceneQA_GameplaySystems::~SceneQA_GameplaySystems() {
    OnQAExit();
}

void SceneQA_GameplaySystems::InitializeRigClips() {
    if (!m_rig) return;
    Skeleton& skel = m_rig->skeleton;
    skel = Skeleton{};
    skel.jointCount = 5u;

    std::snprintf(skel.joints[0].name, sizeof(skel.joints[0].name), "Root");
    skel.joints[0].parentIndex = -1;
    skel.joints[0].localBindPose = Matrix4x4::Translation(0.0f, 0.8f, 0.0f);

    std::snprintf(skel.joints[1].name, sizeof(skel.joints[1].name), "Spine");
    skel.joints[1].parentIndex = 0;
    skel.joints[1].localBindPose = Matrix4x4::Translation(0.0f, 0.75f, 0.0f);

    std::snprintf(skel.joints[2].name, sizeof(skel.joints[2].name), "ArmL");
    skel.joints[2].parentIndex = 1;
    skel.joints[2].localBindPose = Matrix4x4::Translation(-0.55f, 0.30f, 0.0f);

    std::snprintf(skel.joints[3].name, sizeof(skel.joints[3].name), "ArmR");
    skel.joints[3].parentIndex = 1;
    skel.joints[3].localBindPose = Matrix4x4::Translation(0.55f, 0.30f, 0.0f);

    std::snprintf(skel.joints[4].name, sizeof(skel.joints[4].name), "Head");
    skel.joints[4].parentIndex = 1;
    skel.joints[4].localBindPose = Matrix4x4::Translation(0.0f, 0.65f, 0.0f);

    auto setupDefaults = [&](AnimationClip& clip, float dur) noexcept {
        clip = AnimationClip{};
        clip.duration = dur;
        clip.isLooping = true;
        clip.jointCount = 5u;
        for (uint32_t j = 0u; j < 5u; ++j) {
            const Point3D t = skel.joints[j].localBindPose.GetTranslation();
            ConfigureJointKeyframes(clip, j, t, Quaternion::Identity(), t, Quaternion::Identity(), t, Quaternion::Identity());
        }
    };

    setupDefaults(m_rig->clipIdle, 1.4f);
    setupDefaults(m_rig->clipWalk, 1.0f);
    setupDefaults(m_rig->clipRun, 0.55f);
    setupDefaults(m_rig->clipAddRef, 1.0f);
    setupDefaults(m_rig->clipAddWave, 0.9f);

    // Idle: respiracion suave vertical y balanceo sutil
    ConfigureJointKeyframes(
        m_rig->clipIdle, 0u,
        Point3D{0.0f, 0.80f, 0.0f}, Quaternion::Identity(),
        Point3D{0.0f, 0.86f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, 0.08f),
        Point3D{0.0f, 0.80f, 0.0f}, Quaternion::Identity());
    ConfigureJointKeyframes(
        m_rig->clipIdle, 4u,
        Point3D{0.0f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.05f),
        Point3D{0.0f, 0.68f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 0.06f),
        Point3D{0.0f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.05f));

    // Walk: giro de torso + braceo opuesto
    ConfigureJointKeyframes(
        m_rig->clipWalk, 0u,
        Point3D{0.0f, 0.82f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, -0.18f),
        Point3D{0.0f, 0.92f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f},  0.18f),
        Point3D{0.0f, 0.82f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, -0.18f));
    ConfigureJointKeyframes(
        m_rig->clipWalk, 2u,
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.45f),
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.45f),
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.45f));
    ConfigureJointKeyframes(
        m_rig->clipWalk, 3u,
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.45f),
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.45f),
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.45f));

    // Run: inclinacion frontal y braceo amplio rapido (phase-synced con Walk)
    ConfigureJointKeyframes(
        m_rig->clipRun, 0u,
        Point3D{0.0f, 0.76f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 0.22f),
        Point3D{0.0f, 0.96f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 0.30f),
        Point3D{0.0f, 0.76f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 0.22f));
    ConfigureJointKeyframes(
        m_rig->clipRun, 2u,
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.95f),
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.85f),
        Point3D{-0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.95f));
    ConfigureJointKeyframes(
        m_rig->clipRun, 3u,
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.85f),
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, -0.95f),
        Point3D{0.55f, 0.30f, 0.0f}, Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f},  0.85f));

    // Capa aditiva: saludo lateral en ArmR + inclinacion de cabeza en Head
    ConfigureJointKeyframes(
        m_rig->clipAddWave, 3u,
        Point3D{0.55f, 0.55f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, 1.15f),
        Point3D{0.55f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, 1.75f),
        Point3D{0.55f, 0.55f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, 1.15f));
    ConfigureJointKeyframes(
        m_rig->clipAddWave, 4u,
        Point3D{0.0f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, -0.20f),
        Point3D{0.0f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f},  0.20f),
        Point3D{0.0f, 0.65f, 0.0f}, Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, -0.20f));
}

void SceneQA_GameplaySystems::ReloadFromWScene() {
    if (!m_world || !m_physics || !m_rig) return;

    m_physics->Clear();
    m_physics->SetGravity(Point3D{0.0f, -9.81f, 0.0f});
    m_world->Clear();

    m_floorEntity = Entity::Null;
    m_hingeDoorEntity = Entity::Null;
    for (int i = 0; i < 3; ++i) m_obbEntities[i] = Entity::Null;
    m_animRigEntity = Entity::Null;

    SceneLoadResult loadRes{};
    (void)SceneSerializer::LoadFromText(*m_world, kGameplaySceneWScene, &loadRes);
    m_wsceneEntitiesLoaded = loadRes.entitiesCreated;
    ++m_wsceneReloadCount;

    uint32_t obbIdx = 0u;
    m_world->ForEachLivingEntity([&](Entity e) {
        const auto* col = m_world->GetComponent<ColliderComponent>(e);
        auto* rb = m_world->GetComponent<RigidBodyComponent>(e);
        if (!col) return;

        if (col->isStatic && col->halfExtents.x > 10.0f) {
            m_floorEntity = e;
        } else if (col->shape == ColliderShape::OBB && col->halfExtents.z < 0.25f) {
            m_hingeDoorEntity = e;
            if (rb) {
                rb->orientation = col->orientation.Normalized();
                rb->angularVelocity = Point3D{0.0f, m_impulseSignPositive ? 3.2f : -3.2f, 0.0f};
            }
        } else if (col->shape == ColliderShape::OBB && obbIdx < 3u) {
            m_obbEntities[obbIdx++] = e;
            if (rb) {
                rb->orientation = col->orientation.Normalized();
            }
        }
    });

    if (m_hingeDoorEntity.IsValid()) {
        const PhysicsConstraint hinge = PhysicsConstraint::MakeHinge(
            m_hingeDoorEntity,
            Entity::Null,
            Point3D{-0.75f, 0.0f, 0.0f},
            kHingePivot,
            Point3D{0.0f, 1.0f, 0.0f},
            Point3D{0.0f, 1.0f, 0.0f},
            true,
            -kHingeLimitRad,
            kHingeLimitRad,
            0.0f);
        (void)m_physics->AddConstraint(hinge);
    }

    // Roundtrip Zero-Alloc de .wscene en buffer estatico (evita presion en stack Cafe OS)
    static char wsceneBuf[4096]{};
    (void)SceneSerializer::SerializeWorld(*m_world, wsceneBuf, sizeof(wsceneBuf), &m_wsceneSerializedBytes);

    // Entidad de animacion SQT (BlendSpace1D + Additive Layer)
    m_animRigEntity = m_world->CreateEntity();
    m_world->AddComponent<TransformComponent>(m_animRigEntity, kRigBasePos);
    m_world->AddComponent<SkeletalMeshComponent>(m_animRigEntity, &m_rig->skeleton);
    auto& anim = m_world->AddComponent<AnimatorComponent>(m_animRigEntity);
    anim.SetBlendSpace1D(&m_rig->clipIdle, &m_rig->clipWalk, &m_rig->clipRun, 0.5f, true);
    anim.SetBlendSpaceParameter(m_blendParam);
    anim.SetAdditiveLayer(&m_rig->clipAddWave, &m_rig->clipAddRef,
                          m_additiveEnabled ? 0.85f : 0.0f,
                          (1u << 3) | (1u << 4),
                          true, 0.0f);
    AnimationSystem::Update(*m_world, 0.0f);
}

void SceneQA_GameplaySystems::OnQAEnter() {
    SetDefaultCamera(Point3D{0.0f, 3.6f, 8.8f}, 0.0f, -0.24f);

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    (void)Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 28.0f, 28.0f, 8.0f, 8.0f, 4u, 4u, 0.24f, 0.27f, 0.32f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    (void)Graphics::ProceduralMeshBuilder::CreateUVSphere(m_jointSphereMesh, 0.16f, 14u, 10u, 1.0f, 1.0f, 1.0f);

    m_world = std::make_unique<ECSWorld>();
    m_physics = std::make_unique<RigidBodyPhysicsSystem>();
    m_rig = std::make_unique<RigData>();
    InitializeRigClips();

    m_wsceneReloadCount = 0u;
    m_blendParam = 0.35f;
    m_additiveEnabled = true;
    m_physicsAccum = 0.0f;
    ReloadFromWScene();
}

void SceneQA_GameplaySystems::OnQAExit() {
    WaitForGpuIdleSafe();
    m_floorMesh.Destroy();
    m_boxMesh.Destroy();
    m_jointSphereMesh.Destroy();

    if (m_physics) {
        m_physics->Clear();
        m_physics.reset();
    }
    if (m_world) {
        m_world->Clear();
        m_world.reset();
    }
    m_rig.reset();

    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

void SceneQA_GameplaySystems::OnQAUpdate(float dt) {
    if (!m_world || !m_physics) return;

    bool triggerImpulse = false;
    bool toggleAdditive = false;
    bool reloadScene = false;
    float blendDelta = 0.0f;

    for (size_t p = 0u; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::A))      triggerImpulse = true;
        if (pad.WasJustPressed(VirtualButton::X))      toggleAdditive = true;
        if (pad.WasJustPressed(VirtualButton::DPadUp)) reloadScene = true;
        if (pad.IsHeld(VirtualButton::DPadLeft))       blendDelta -= 1.0f;
        if (pad.IsHeld(VirtualButton::DPadRight))      blendDelta += 1.0f;
    }

    if (reloadScene) {
        AudioManager::Instance().PlayClick();
        ReloadFromWScene();
        return;
    }

    if (triggerImpulse) {
        AudioManager::Instance().PlayClick();
        m_impulseSignPositive = !m_impulseSignPositive;
        if (auto* doorRb = m_world->GetComponent<RigidBodyComponent>(m_hingeDoorEntity)) {
            doorRb->WakeUp();
            doorRb->angularVelocity.y += (m_impulseSignPositive ? 4.8f : -4.8f);
        }
        if (auto* obbRb = m_world->GetComponent<RigidBodyComponent>(m_obbEntities[1])) {
            obbRb->WakeUp();
            obbRb->ApplyLinearImpulse(Point3D{0.0f, 7.5f, 0.0f});
            obbRb->ApplyAngularImpulse(Point3D{1.8f, 2.4f, -1.2f});
        }
    }

    if (toggleAdditive) {
        AudioManager::Instance().PlayClick();
        m_additiveEnabled = !m_additiveEnabled;
        if (auto* anim = m_world->GetComponent<AnimatorComponent>(m_animRigEntity)) {
            anim->SetAdditiveWeight(m_additiveEnabled ? 0.85f : 0.0f);
        }
    }

    if (std::abs(blendDelta) > 0.01f) {
        m_blendParam = std::clamp(m_blendParam + blendDelta * dt * 0.65f, 0.0f, 1.0f);
        if (auto* anim = m_world->GetComponent<AnimatorComponent>(m_animRigEntity)) {
            anim->SetBlendSpaceParameter(m_blendParam);
        }
    }

    // Paso fijo de fisica OBB + Hinge Joint XPBD
    constexpr float kFixedDt = 1.0f / 60.0f;
    m_physicsAccum = std::min(m_physicsAccum + dt, kFixedDt * 3.0f);
    int substeps = 0;
    while (m_physicsAccum >= kFixedDt && substeps < 2) {
        m_physics->Update(*m_world, kFixedDt);
        m_physicsAccum -= kFixedDt;
        ++substeps;
    }

    // Evaluacion Zero-Alloc de BlendSpace1D + Additive Pose Blending
    AnimationSystem::Update(*m_world, dt);

    // Inspeccion por Reflexion Estatica (ComponentReflection) de la puerta Hinge
    if (const auto* tfDesc = ReflectionRegistry::FindType("Transform")) {
        if (const auto* posProp = tfDesc->FindProperty("position")) {
            if (const auto* doorTf = m_world->GetComponent<TransformComponent>(m_hingeDoorEntity)) {
                (void)ReadProperty(*tfDesc, doorTf, *posProp, m_reflectedDoorPos);
            }
        }
    }

    // RaycastOBB continuo desde la camara sobre los 3 OBBs + HingeDoor
    const float cosP = std::cos(GetCameraPitch());
    const float sinP = std::sin(GetCameraPitch());
    const float sinY = std::sin(GetCameraYaw());
    const float cosY = std::cos(GetCameraYaw());
    const Point3D lookDir = Point3D{sinY * cosP, sinP, -cosY * cosP}.Normalized();

    m_rayHitIndex = -1;
    float bestDist = 45.0f;
    const Entity candidates[4] = {m_obbEntities[0], m_obbEntities[1], m_obbEntities[2], m_hingeDoorEntity};
    for (int32_t i = 0; i < 4; ++i) {
        const auto* tf = m_world->GetComponent<TransformComponent>(candidates[i]);
        const auto* col = m_world->GetComponent<ColliderComponent>(candidates[i]);
        if (!tf || !col) continue;
        const auto* rb = m_world->GetComponent<RigidBodyComponent>(candidates[i]);
        const Quaternion q = rb ? rb->orientation.Normalized() : col->orientation.Normalized();
        RaycastHit hit{};
        if (CollisionSystem::RaycastOBB(GetCameraPos(), lookDir, bestDist,
                                        tf->position + col->localOffset, col->halfExtents, q, hit) &&
            hit.hit && hit.distance < bestDist) {
            bestDist = hit.distance;
            m_rayHitIndex = i;
            m_rayHitPoint = hit.point;
            m_rayHitNormal = hit.normal;
            m_rayHitDist = hit.distance;
        }
    }
}

void SceneQA_GameplaySystems::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_lastView = viewMatrix;
    m_lastProj = projMatrix;
    if (!m_world) return;

    auto& renderer = ForwardRendererGX2::Instance();
    auto& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    lights.SetDirectionalLight(Point3D{0.55f, 0.80f, 0.45f}.Normalized(), Point3D{1.0f, 0.97f, 0.92f}, 32.0f);
    lights.ClearPointLights();
    lights.ClearSpotLight();

    // 1. Suelo
    MaterialPropertyBlock floorMat{};
    floorMat.ubo.albedoTint[0] = 0.85f; floorMat.ubo.albedoTint[1] = 0.88f; floorMat.ubo.albedoTint[2] = 0.92f;
    floorMat.ubo.materialParams[3] = 0.35f;
    floorMat.ubo.pbrParams[0] = 0.72f;
    floorMat.ubo.pbrParams[1] = 0.05f;
    renderer.SubmitStaticMeshPBR(m_floorMesh, Matrix4x4::Identity(), floorMat, 0u);

    // 2. Cajas OBB y Puerta Hinge
    const Entity physEnts[4] = {m_obbEntities[0], m_obbEntities[1], m_obbEntities[2], m_hingeDoorEntity};
    for (int32_t i = 0; i < 4; ++i) {
        const auto* tf = m_world->GetComponent<TransformComponent>(physEnts[i]);
        const auto* col = m_world->GetComponent<ColliderComponent>(physEnts[i]);
        if (!tf || !col) continue;
        const auto* rb = m_world->GetComponent<RigidBodyComponent>(physEnts[i]);
        const Quaternion q = rb ? rb->orientation.Normalized() : col->orientation.Normalized();
        const Point3D fullSize = col->halfExtents * 2.0f;
        const Matrix4x4 model = Matrix4x4::FromTRS(tf->position + col->localOffset, q, fullSize);

        MaterialPropertyBlock mat{};
        if (m_rayHitIndex == i) {
            mat.ubo.albedoTint[0] = 1.0f; mat.ubo.albedoTint[1] = 0.88f; mat.ubo.albedoTint[2] = 0.25f;
        } else if (i == 3) {
            mat.ubo.albedoTint[0] = 0.28f; mat.ubo.albedoTint[1] = 0.85f; mat.ubo.albedoTint[2] = 0.95f;
        } else {
            mat.ubo.albedoTint[0] = 0.92f; mat.ubo.albedoTint[1] = 0.45f; mat.ubo.albedoTint[2] = 0.28f;
        }
        mat.ubo.materialParams[3] = 0.35f;
        mat.ubo.pbrParams[0] = 0.42f;
        mat.ubo.pbrParams[1] = (i == 3) ? 0.35f : 0.15f;
        renderer.SubmitStaticMeshPBR(m_boxMesh, model, mat, 0u);
    }

    // 3. Rig Esqueletico (BlendSpace1D + Additive Pose) renderizado por articulaciones
    if (const auto* skelMesh = m_world->GetComponent<SkeletalMeshComponent>(m_animRigEntity)) {
        if (skelMesh->IsValid()) {
            const Matrix4x4 rigRoot = Matrix4x4::Translation(kRigBasePos.x, kRigBasePos.y, kRigBasePos.z);
            MaterialPropertyBlock jointMat{};
            jointMat.ubo.materialParams[3] = 0.40f;
            jointMat.ubo.pbrParams[0] = 0.35f;
            jointMat.ubo.pbrParams[1] = 0.25f;
            for (uint32_t j = 0u; j < skelMesh->jointCount; ++j) {
                const bool isAdditiveBone = m_additiveEnabled && (j == 3u || j == 4u);
                jointMat.ubo.albedoTint[0] = isAdditiveBone ? 0.30f : 0.95f;
                jointMat.ubo.albedoTint[1] = isAdditiveBone ? 1.00f : 0.85f;
                jointMat.ubo.albedoTint[2] = isAdditiveBone ? 0.45f : 0.25f;
                const Matrix4x4 jointWorld = rigRoot * skelMesh->worldPoses[j];
                renderer.SubmitStaticMeshPBR(m_jointSphereMesh, jointWorld, jointMat, 0u);
            }
        }
    }
}

void SceneQA_GameplaySystems::OnQARenderHUD() {
    if (!m_world) return;

    DebugDraw3D::SetMatrices(m_lastView, m_lastProj);

    // Wireframe OBB + resalte de impacto RaycastOBB
    const Entity physEnts[4] = {m_obbEntities[0], m_obbEntities[1], m_obbEntities[2], m_hingeDoorEntity};
    for (int32_t i = 0; i < 4; ++i) {
        const auto* tf = m_world->GetComponent<TransformComponent>(physEnts[i]);
        const auto* col = m_world->GetComponent<ColliderComponent>(physEnts[i]);
        if (!tf || !col) continue;
        const auto* rb = m_world->GetComponent<RigidBodyComponent>(physEnts[i]);
        const Quaternion q = rb ? rb->orientation.Normalized() : col->orientation.Normalized();
        const ColorRGBA wireCol = (m_rayHitIndex == i) ? ColorRGBA::Yellow() : ColorRGBA::Cyan();
        DrawOBBWireframe(tf->position + col->localOffset, col->halfExtents, q, 2.0f, wireCol);
    }

    if (m_rayHitIndex >= 0) {
        DebugDraw3D::DrawSphere(m_rayHitPoint, 0.09f, 2.0f, ColorRGBA::Yellow(), 10);
        DebugDraw3D::DrawArrow(m_rayHitPoint, m_rayHitNormal, 0.75f, 2.5f, ColorRGBA::Green());
    }

    // Eje de bisagra Hinge Joint y abanico de limites (+/- 60 deg)
    DebugDraw3D::DrawLine(kHingePivot - Point3D{0.0f, 1.2f, 0.0f},
                          kHingePivot + Point3D{0.0f, 1.2f, 0.0f},
                          3.0f, ColorRGBA::Orange());
    const Point3D limMin = kHingePivot + Point3D{std::cos(-kHingeLimitRad) * 1.5f, 0.0f, -std::sin(-kHingeLimitRad) * 1.5f};
    const Point3D limMax = kHingePivot + Point3D{std::cos( kHingeLimitRad) * 1.5f, 0.0f, -std::sin( kHingeLimitRad) * 1.5f};
    DebugDraw3D::DrawLine(kHingePivot, limMin, 2.0f, ColorRGBA::Red());
    DebugDraw3D::DrawLine(kHingePivot, limMax, 2.0f, ColorRGBA::Red());

    // Huesos padre->hijo del rig animado
    if (const auto* skelMesh = m_world->GetComponent<SkeletalMeshComponent>(m_animRigEntity)) {
        if (skelMesh->IsValid() && m_rig) {
            for (uint32_t j = 0u; j < skelMesh->jointCount; ++j) {
                const int16_t pIdx = m_rig->skeleton.joints[j].parentIndex;
                if (pIdx >= 0 && static_cast<uint32_t>(pIdx) < skelMesh->jointCount) {
                    const Point3D pA = kRigBasePos + skelMesh->worldPoses[pIdx].GetTranslation();
                    const Point3D pB = kRigBasePos + skelMesh->worldPoses[j].GetTranslation();
                    DebugDraw3D::DrawLine(pA, pB, 2.5f, ColorRGBA::Green());
                }
            }
        }
    }

    // Reticula central de apuntado para RaycastOBB
    Render2D::DrawRect(634, 359, 12, 2, ColorRGBA::Yellow());
    Render2D::DrawRect(639, 354, 2, 12, ColorRGBA::Yellow());

    // Panel HUD informativo Zero-Alloc
    Render2D::DrawBox(18, 92, 860, 126, ColorRGBA{10, 20, 36, 205}, ColorRGBA::Yellow());

    StackString<128> line1;
    line1.Format(".WSCENE: %u ENT | %zu B | RELOADS: %u | HINGE POS: (%.2f, %.2f, %.2f)",
                 m_wsceneEntitiesLoaded,
                 m_wsceneSerializedBytes,
                 m_wsceneReloadCount,
                 static_cast<double>(m_reflectedDoorPos.x),
                 static_cast<double>(m_reflectedDoorPos.y),
                 static_cast<double>(m_reflectedDoorPos.z));

    StackString<128> line2;
    if (m_rayHitIndex >= 0) {
        line2.Format("OBB RAYCAST: HIT #%d (DIST=%.2fM) | HINGE LIMITS: +/-60 DEG",
                     m_rayHitIndex, static_cast<double>(m_rayHitDist));
    } else {
        line2.Format("OBB RAYCAST: NONE (APUNTA RETICULA) | HINGE LIMITS: +/-60 DEG");
    }

    StackString<128> line3;
    line3.Format("BLENDSPACE 1D: u=%.2f (IDLE->WALK->RUN) | ADDITIVE LAYER: %s",
                 static_cast<double>(m_blendParam),
                 m_additiveEnabled ? "ON (0.85)" : "OFF (0.00)");

    Render2D::DrawPixelString(line1.string_view(), 30, 106, 2, ColorRGBA::Cyan());
    Render2D::DrawPixelString(line2.string_view(), 30, 136, 2, ColorRGBA::White());
    Render2D::DrawPixelString(line3.string_view(), 30, 166, 2, ColorRGBA{150, 255, 175, 255});
}

} // namespace Neleo
