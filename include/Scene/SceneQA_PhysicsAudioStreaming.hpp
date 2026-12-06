#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Core/ECS/Entity.hpp"
#include "Core/ECS/WorldChunkManager.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Neleo {

class ECSWorld;
class RigidBodyPhysicsSystem;

/**
 * @brief Suite G10: Fisica Avanzada (CCD Swept Sphere + Tela XPBD 8x8),
 *        Streaming .wchunk (WorldChunkManager) y Audio Adaptativo por Stems (Fases 4b + 5).
 */
class SceneQA_PhysicsAudioStreaming final : public GraphicsQASceneBase {
public:
    SceneQA_PhysicsAudioStreaming() noexcept;
    ~SceneQA_PhysicsAudioStreaming() override;

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G10: CCD, Tela XPBD, .wchunk & Stems";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G10"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag10.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag10.controls"; }

private:
    void SetupPhysicsAndCloth();
    void LaunchProjectile();
    void SetupWorldChunks();
    void SetupAdaptiveMusic();
    void SynthesizeStemBuffers();

    std::unique_ptr<ECSWorld> m_world;
    std::unique_ptr<RigidBodyPhysicsSystem> m_physics;
    WorldChunkManager m_chunkManager{};

    StaticMesh m_floorMesh;
    StaticMesh m_boxMesh;
    StaticMesh m_sphereMesh;

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    Entity m_wallEntity{Entity::Null};
    Entity m_projEntity{Entity::Null};
    Entity m_clothEntity{Entity::Null};

    Matrix4x4 m_lastView{Matrix4x4::Identity()};
    Matrix4x4 m_lastProj{Matrix4x4::Identity()};

    bool m_ccdEnabled{true};
    bool m_projEvaluatedThisShot{false};
    float m_projShotTimer{0.0f};
    Point3D m_prevProjPos{-6.8f, 1.8f, -1.6f};
    uint32_t m_ccdBlockedCount{0u};
    uint32_t m_tunnelCount{0u};

    float m_windStrength{9.5f};
    float m_physicsAccum{0.0f};

    bool m_streamAutoOrbit{true};
    float m_streamAngle{0.0f};
    Point3D m_streamCursor{4.0f, 0.0f, 4.0f};

    static constexpr uint32_t STEM_COUNT = 4u;
    static constexpr uint32_t STEM_SAMPLE_RATE = 48000u;
    static constexpr uint32_t STEM_FRAMES = 48000u;
    std::array<std::vector<int16_t>, STEM_COUNT> m_stemBuffers{};
    std::array<bool, STEM_COUNT> m_stemTargetActive{true, false, false, false};
    uint32_t m_nextBeatStemCursor{1u};
    bool m_barGrooveActive{false};
};

} // namespace Neleo
