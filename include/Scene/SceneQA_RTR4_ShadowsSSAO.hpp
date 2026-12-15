#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Graphics/Animation/Skeleton.hpp"
#include "Graphics/Animation/AnimationClip.hpp"
#include "Graphics/LightProbeGrid.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/ShadowSystem.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Neleo {

/**
 * @brief Suite G13: Validacion integral de RTR4 Ola 2 (Cap. 7 y 11):
 *        - CSM Real de 2 Cascadas en Atlas D32F + Texel Snapping
 *        - Proyeccion de sombras desde SkinnedMesh (shadow_depth_skin_gx2)
 *        - PCF Poisson Disk 8-tap rotado con Interleaved Gradient Noise (IGN)
 *        - SSAO Half-Res (640x360) con Blur Bilateral Separable sobre Depth D32F
 *        - Baked Lightmaps UV2 (MaterialDomain::BakedLightmap) + Interpolacion Trilineal SH L2
 */
class SceneQA_RTR4_ShadowsSSAO final : public GraphicsQASceneBase {
public:
    SceneQA_RTR4_ShadowsSSAO() noexcept = default;
    ~SceneQA_RTR4_ShadowsSSAO() override { OnQAExit(); }

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G13: RTR4 CSM, Skinned Shadows, Poisson IGN, SSAO & UV2";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G13"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag13.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag13.controls"; }

private:
    static constexpr uint32_t MAX_SKIN_BONES = 24u;

    void EvaluateBirdPose(float time) noexcept;
    void BuildBakedLightmapTexture();
    void BuildLightProbeGrid();

    [[nodiscard]] const char* GetShadowFilterLabel() const noexcept;
    [[nodiscard]] const char* GetSSAOLabel() const noexcept;
    [[nodiscard]] const char* GetIndirectLabel() const noexcept;

    StaticMesh m_floorMesh;
    StaticMesh m_boxMesh;
    StaticMesh m_sphereMesh;
    StaticMesh m_skyboxMesh;
    StaticMesh m_birdMesh;

    Skeleton m_birdSkeleton{};
    std::vector<AnimationClip> m_birdClips;
    std::array<Matrix4x4, MAX_SKIN_BONES> m_birdBonePalette{};
    bool m_birdLoaded{false};
    bool m_birdTexLoaded{false};

    GX2Texture m_skyAtlasTex{};
    GX2Texture m_brickTex{};
    GX2Texture m_lightmapTex{};
    GX2Texture m_birdTex{};
    bool m_skyAtlasLoaded{false};
    bool m_brickTexLoaded{false};
    bool m_lightmapTexLoaded{false};

    LightProbeGrid m_probeGrid{};
    StacklessBVHBuilder::BuildResult m_probeBvh{};
    std::array<SHProbeUniformBlock, 4> m_propProbeBlocks{};

    Graphics::PostProcessHDRGX2 m_postFX;
    Graphics::PostProcessHDRSettings m_settings{};

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    uint32_t m_shadowFilterIdx{2u}; // 0=Hard, 1=PCF4, 2=Poisson IGN, 3=Cascade Debug
    uint32_t m_ssaoMode{1u};        // 0=OFF, 1=ON, 2=Debug View
    uint32_t m_indirectMode{2u};    // 0=UV2 Lightmap, 1=SH L2 Probes, 2=Both
    bool m_useTwoCascades{true};
    bool m_castSkinnedShadow{true};
    bool m_qaActive{false};
    float m_animTime{0.0f};
};

} // namespace Neleo
