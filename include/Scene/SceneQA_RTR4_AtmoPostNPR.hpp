#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/ParticleSystem3D.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>
#include <string>

namespace Neleo {

/**
 * @brief Suite G14: Validacion integral de RTR4 Ola 3 (Cap. 12, 13, 14 y 15):
 *        - Dual-Kawase Karis Bloom Anti-Firefly
 *        - Depth of Field Half-Res (640x384) y Camera Motion Blur desde Depth D32F
 *        - Cielo Atmosferico Rayleigh + Mie + Screen-Space God Rays (320x192)
 *        - Soft Particles con fade por proximidad de profundidad
 *        - Outlines Screen-Space Sobel (Depth + Luminancia) y Texto 2D SDF vs Bitmap
 */
class SceneQA_RTR4_AtmoPostNPR final : public GraphicsQASceneBase {
public:
    SceneQA_RTR4_AtmoPostNPR() noexcept = default;
    ~SceneQA_RTR4_AtmoPostNPR() override { OnQAExit(); }

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G14: RTR4 Atmo Sky, Karis Bloom, DoF, MotionBlur, GodRays, Sobel & SDF";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G14"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag14.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag14.controls"; }

private:
    [[nodiscard]] const char* GetSunPresetLabel() const noexcept;
    [[nodiscard]] const char* GetPostModeLabel() const noexcept;
    void SyncSettingsFromModes() noexcept;

    StaticMesh m_floorMesh;
    StaticMesh m_boxMesh;
    StaticMesh m_sphereMesh;
    StaticMesh m_skyboxMesh;
    StaticMesh m_quadMesh;

    GX2Texture m_brickTex{};
    bool m_brickTexLoaded{false};

    Graphics::ParticleSystem3D m_particles{};
    Graphics::PostProcessHDRGX2 m_postFX;
    Graphics::PostProcessHDRSettings m_settings{};

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    uint32_t m_sunPresetIdx{1u};   // 0=Sunset, 1=Golden Hour, 2=High Noon
    uint32_t m_postModeIdx{0u};    // 0=All Cinematic, 1=GodRays+Karis, 2=DoF Half-Res, 3=Motion Blur, 4=Clean HDR
    bool m_sobelEnabled{false};
    bool m_softParticles{true};
    bool m_qaActive{false};
    float m_animTime{0.0f};
};

} // namespace Neleo
