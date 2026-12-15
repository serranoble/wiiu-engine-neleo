#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>
#include <string>

namespace Neleo {

/**
 * @brief Suite G12: Validación integral de RTR4 Ola 1:
 *        - FXAA 3.11 Quality-Lite y Color Grading LUT 16^3 (256x16)
 *        - Specular IBL Split-Sum BRDF LUT 64x64 + Specular AA
 *        - Dominios PBR especializados (ParallaxPOM, Clearcoat, ClothSSS) + Sphere Area Light
 *        - Texturas normales BC5 (fmtCode=4) con cadena de mipmaps cocinados (.wtex)
 */
class SceneQA_RTR4_MaterialsAA final : public GraphicsQASceneBase {
public:
    SceneQA_RTR4_MaterialsAA() noexcept = default;
    ~SceneQA_RTR4_MaterialsAA() override { OnQAExit(); }

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G12: RTR4 Materiales, IBL Split-Sum, BC5, FXAA & LUT";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G12"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override {
        return "qag12.title";
    }
    [[nodiscard]] const char* GetControlsHint() const noexcept override {
        return "qag12.controls";
    }

private:
    [[nodiscard]] const char* GetLUTLabel() const noexcept;

    StaticMesh m_floorMesh;
    StaticMesh m_wallMesh;
    StaticMesh m_sphereMesh;
    StaticMesh m_skyboxMesh;
    StaticMesh m_orbMesh;

    GX2Texture m_skyAtlasTex{};
    GX2Texture m_reliefTex{};
    GX2Texture m_bc5NormTex{};
    bool m_skyAtlasLoaded{false};
    bool m_reliefLoaded{false};
    bool m_bc5Loaded{false};

    Graphics::PostProcessHDRGX2 m_postFX;
    Graphics::PostProcessHDRSettings m_settings{};

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    uint32_t m_lutMode{2u}; // 0=OFF, 1=Neutral, 2=WarmCinematic, 3=CoolNoir, 4=Vivid
    bool m_areaLightEnabled{true};
    float m_animTime{0.0f};
};

} // namespace Neleo
