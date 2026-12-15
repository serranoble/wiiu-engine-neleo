#pragma once

#include "Scene/GraphicsQASceneBase.hpp"
#include "Core/Math/SplineCurve.hpp"
#include "Core/Spatial/PortalCuller.hpp"
#include "Core/Spatial/SceneBVH.hpp"
#include "Graphics/ClusteredLightCuller.hpp"
#include "Graphics/DecalSystem.hpp"
#include "Graphics/GPUTimestampProfiler.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/Mesh/MorphTargetMesh.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/ObjectIdPicker.hpp"
#include "Graphics/OcclusionQueryPool.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/RenderGraph.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace Neleo {

/**
 * @brief Suite G15: Validacion integral de RTR4 Olas 4 + 5:
 *        - Clustered Forward Lighting (48 luces dinamicas en CPU Core 2 + Heatmap)
 *        - SceneBVH + PortalCuller + OcclusionQueryPool (1 frame de latencia)
 *        - GPU Timestamp Profiling integrado en RenderGraph
 *        - GPU Object-ID Picking (320x180) + Projected Box Decals (DecalSystem)
 *        - Malla compacta .wmesh v2, Morph Targets GPU y tubo extruido SplineCurve
 */
class SceneQA_RTR4_ClusteredDecals final : public GraphicsQASceneBase {
public:
    SceneQA_RTR4_ClusteredDecals() noexcept = default;
    ~SceneQA_RTR4_ClusteredDecals() override { OnQAExit(); }

    [[nodiscard]] std::string GetSceneName() const override {
        return "QA G15: RTR4 Wave 4+5 Clustered48, BVH/Portal/Occlusion, GPUProf, Pick & Decals";
    }

protected:
    void OnQAEnter() override;
    void OnQAExit() override;
    void OnQAUpdate(float dt) override;
    void OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) override;
    void OnQARenderHUD() override;

    [[nodiscard]] const char* GetSuiteCode() const noexcept override { return "SUITE G15"; }
    [[nodiscard]] const char* GetSuiteTitle() const noexcept override { return "qag15.title"; }
    [[nodiscard]] const char* GetControlsHint() const noexcept override { return "qag15.controls"; }

private:
    struct SceneProp {
        Point3D pos{0.0f, 0.0f, 0.0f};
        Point3D scale{1.0f, 1.0f, 1.0f};
        float color[3]{1.0f, 1.0f, 1.0f};
        uint16_t objectId{1u};
        uint32_t cellIdx{0u};
        bool useCompactV2{false};
    };

    static constexpr uint32_t PROP_COUNT = 12u;
    static constexpr uint32_t CLUSTERED_LIGHT_COUNT = 48u;

    static void PassPickHook(void* userData);
    static void PassClusteredSceneHook(void* userData);
    static void PassMorphSplineDecalsHook(void* userData);
    static void PassPostHDRHook(void* userData);
    static void GpuPassBeginHook(uint32_t passIdx, const char* name, void* userData);
    static void GpuPassEndHook(uint32_t passIdx, const char* name, void* userData);

    void RenderPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix);
    void RenderSceneClusteredPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix);
    void RenderMorphSplineDecalsPass();
    void RenderPostHDRPass();

    StaticMesh m_floorMesh;
    StaticMesh m_boxMesh;
    StaticMesh m_compactV2Mesh;
    StaticMesh m_splineTubeMesh;
    StaticMesh m_unitCubeMesh;
    MorphTargetMesh m_morphMesh;
    Core::Math::SplineCurve m_spline;

    GX2Texture m_tileTex{};
    bool m_tileTexLoaded{false};

    ClusteredLightCuller m_culler;
    SceneBVH m_sceneBvh;
    PortalCuller m_portalCuller;
    Graphics::OcclusionQueryPool m_occlusionPool;
    Graphics::GPUTimestampProfiler m_gpuProfiler;
    Graphics::ObjectIdPicker m_picker;
    DecalSystem m_decals;
    Graphics::PostProcessHDRGX2 m_postFX;
    Graphics::PostProcessHDRSettings m_postSettings{};
    RenderGraph m_renderGraph{};

    std::array<SceneProp, PROP_COUNT> m_props{};
    std::array<uint32_t, PROP_COUNT> m_bvhVisibleIds{};

    LightBlockUBO m_savedLightBlock{};
    bool m_lightBlockSaved{false};

    Matrix4x4 m_currView{};
    Matrix4x4 m_currProj{};
    bool m_hdrActive{false};

    uint32_t m_lightMode{0u};   // 0=Clustered 48, 1=Forward 8 fallback, 2=Cluster Heatmap
    bool m_cullingEnabled{true};
    bool m_portalOpen{true};
    uint32_t m_portalGateIdx{0u};
    uint32_t m_visibleCellMask{0xFFFFu};
    uint32_t m_bvhVisibleCount{PROP_COUNT};
    uint32_t m_occlusionCulledCount{0u};
    uint32_t m_drawnPropsCount{PROP_COUNT};
    uint16_t m_selectedObjectId{0u};

    float m_animTime{0.0f};
    bool m_qaActive{false};
};

} // namespace Neleo
