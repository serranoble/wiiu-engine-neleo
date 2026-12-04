#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Core/ECS/Entity.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace Neleo {

class ECSWorld;
class RigidBodyPhysicsSystem;

/**
 * @brief Suite G9: Escena integradora interactiva de sistemas de gameplay (Fases 2-4 Jason Gregory).
 *
 * Demuestra en vivo sobre Wii U GX2 y Windows OpenGL 3.3 Core (0 heap allocs en bucle caliente):
 * - Fase 2: Carga y roundtrip `.wscene` (SceneSerializer) + lectura por reflexión estática (ComponentReflection).
 * - Fase 3: Colisionadores OBB rotados (SAT 15 ejes), RaycastOBB en espacio local y Hinge Joint XPBD con límites.
 * - Fase 4: BlendSpace1D (Idle -> Walk -> Run con phase sync) y Additive Pose Blending SQT con máscara de huesos.
 */
class SceneQA_GameplaySystems final : public GraphicsQASceneBase {
public:
    SceneQA_GameplaySystems() noexcept;
    ~SceneQA_GameplaySystems() override;

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G9: Sistemas Gameplay (.wscene / OBB / Hinge / Anim)";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G9"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag9.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag9.controls"; }

private:
    struct RigData;

    void InitializeRigClips();
    void ReloadFromWScene();

    std::unique_ptr<ECSWorld> m_world;
    std::unique_ptr<RigidBodyPhysicsSystem> m_physics;
    std::unique_ptr<RigData> m_rig;

    StaticMesh m_floorMesh;
    StaticMesh m_boxMesh;
    StaticMesh m_jointSphereMesh;

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    Entity m_floorEntity{Entity::Null};
    Entity m_hingeDoorEntity{Entity::Null};
    Entity m_obbEntities[3]{Entity::Null, Entity::Null, Entity::Null};
    Entity m_animRigEntity{Entity::Null};

    Matrix4x4 m_lastView{Matrix4x4::Identity()};
    Matrix4x4 m_lastProj{Matrix4x4::Identity()};

    float m_blendParam{0.35f};
    bool m_additiveEnabled{true};
    bool m_impulseSignPositive{true};
    float m_physicsAccum{0.0f};

    uint32_t m_wsceneReloadCount{0u};
    uint32_t m_wsceneEntitiesLoaded{0u};
    size_t m_wsceneSerializedBytes{0u};
    Point3D m_reflectedDoorPos{0.0f, 0.0f, 0.0f};

    int32_t m_rayHitIndex{-1};
    Point3D m_rayHitPoint{0.0f, 0.0f, 0.0f};
    Point3D m_rayHitNormal{0.0f, 1.0f, 0.0f};
    float m_rayHitDist{0.0f};
};

} // namespace Neleo
