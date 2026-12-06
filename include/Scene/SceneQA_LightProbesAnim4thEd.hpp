#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Core/ECS/ECSConcurrentScheduler.hpp"
#include "Core/ECS/Entity.hpp"
#include "Core/Math/PRNG.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Graphics/LightProbeGrid.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <cstdint>
#include <memory>
#include <string>

namespace Neleo {

class ECSWorld;

/**
 * @brief Suite G11: Cornell Box PBR con LightProbeGrid SH L2 (Fase 6),
 *        Animacion 4a Ed. (CompressedClip, StateMachine, BlendSpace2D, MotionMatching)
 *        y Scheduler ECS Concurrente por Fases (Fases 2, 3 y 6).
 */
class SceneQA_LightProbesAnim4thEd final : public GraphicsQASceneBase {
public:
    SceneQA_LightProbesAnim4thEd() noexcept;
    ~SceneQA_LightProbesAnim4thEd() override;

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G11: Light Probes SH L2, Anim 4a Ed & ECS Scheduler";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G11"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag11.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag11.controls"; }

private:
    struct RigData;

    void InitializeCornellProbes();
    void InitializeAnimRigAndScheduler();
    void ApplyAnimationMode(uint32_t mode);
    [[nodiscard]] const char* GetAnimModeName() const noexcept;

    std::unique_ptr<ECSWorld> m_world;
    std::unique_ptr<RigData> m_rig;
    ECSConcurrentScheduler m_scheduler{};

    StaticMesh m_boxMesh;
    StaticMesh m_sphereMesh;
    StaticMesh m_probeSphereMesh;
    StaticMesh m_jointSphereMesh;

    LightProbeGrid m_probeGrid{};
    StacklessBVHBuilder::BuildResult m_probeBvh{};
    PRNG m_probeRng{0x611C0FFEE4ULL};
    SHProbeUniformBlock m_activeShBlock{};
    bool m_shEnabled{true};
    uint32_t m_lastBakedProbe{0u};

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    Entity m_rigEntity{Entity::Null};
    Entity m_companionEntity{Entity::Null};

    Matrix4x4 m_lastView{Matrix4x4::Identity()};
    Matrix4x4 m_lastProj{Matrix4x4::Identity()};

    uint32_t m_animMode{0u}; // 0=StateMachine, 1=BlendSpace2D, 2=MotionMatching
    float m_paramX{0.0f};
    float m_paramY{0.45f};
    float m_compressionRatio{1.0f};
    uint32_t m_rawClipBytes{0u};
    uint32_t m_compressedClipBytes{0u};
};

} // namespace Neleo
