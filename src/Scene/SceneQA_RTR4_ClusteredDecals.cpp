#include "Scene/SceneQA_RTR4_ClusteredDecals.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/StackString.hpp"
#include "Core/Window.hpp"
#include "Graphics/Color.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/Mesh/ProceduralMeshBuilder.hpp"
#include "Graphics/Render2D.hpp"
#include "Input/InputManager.hpp"
#include "Audio/AudioManager.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/surface.h>
#endif

namespace Neleo {

namespace {

constexpr float kNearPlane   = 0.15f;
constexpr float kFarPlane    = 120.0f;
constexpr float kClusterNear = 0.5f;
constexpr float kClusterFar  = 48.0f;

} // namespace

void SceneQA_RTR4_ClusteredDecals::GpuPassBeginHook(uint32_t passIdx, const char* name, void* userData) {
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->m_gpuProfiler.BeginPass(passIdx, name);
    }
}

void SceneQA_RTR4_ClusteredDecals::GpuPassEndHook(uint32_t passIdx, const char* name, void* userData) {
    (void)name;
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->m_gpuProfiler.EndPass(passIdx);
    }
}

void SceneQA_RTR4_ClusteredDecals::PassPickHook(void* userData) {
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->RenderPickPass(self->m_currView, self->m_currProj);
    }
}

void SceneQA_RTR4_ClusteredDecals::PassClusteredSceneHook(void* userData) {
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->RenderSceneClusteredPass(self->m_currView, self->m_currProj);
    }
}

void SceneQA_RTR4_ClusteredDecals::PassMorphSplineDecalsHook(void* userData) {
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->RenderMorphSplineDecalsPass();
    }
}

void SceneQA_RTR4_ClusteredDecals::PassPostHDRHook(void* userData) {
    auto* self = static_cast<SceneQA_RTR4_ClusteredDecals*>(userData);
    if (self) {
        self->RenderPostHDRPass();
    }
}

void SceneQA_RTR4_ClusteredDecals::OnQAEnter() {
    m_qaActive = true;
    SetDefaultCamera(Point3D{0.0f, 4.2f, 13.5f}, 0.0f, -0.18f);

    m_lightMode = 0u;
    m_cullingEnabled = true;
    m_portalOpen = true;
    m_selectedObjectId = 0u;
    m_animTime = 0.0f;

    m_savedLightBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    m_lightBlockSaved = true;

    m_postSettings = Graphics::PostProcessHDRSettings{};
    m_postSettings.toneMap = Graphics::ToneMapOperator::ACES;
    m_postSettings.exposure = 1.0f;
    m_postSettings.bloomEnabled = true;
    m_postSettings.bloomThreshold = 1.25f;
    m_postSettings.bloomIntensity = 0.45f;
    m_postSettings.gammaEnabled = true;
    m_postSettings.fxaaEnabled = true;
    m_postSettings.karisBloom = true;
    m_postSettings.cameraNear = kNearPlane;
    m_postSettings.cameraFar = 300.0f;

    (void)m_postFX.InitializeForActiveTier();
    (void)m_occlusionPool.Initialize();
    (void)m_gpuProfiler.Initialize();
    (void)m_picker.Initialize();

    (void)Graphics::ProceduralMeshBuilder::CreatePlane(m_floorMesh, 34.0f, 34.0f, 8.0f, 8.0f, 8u, 8u, 0.85f, 0.88f, 0.92f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_boxMesh, 1.0f, 1.0f, 0.92f, 0.92f, 0.95f);
    (void)Graphics::ProceduralMeshBuilder::CreateCube(m_unitCubeMesh, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);

    // Malla compacta .wmesh v2 (24 B/vertice, Octahedral Normal + Float16 UV)
    {
        std::vector<MeshVertex> v2Verts{
            {{-0.5f, -0.5f,  0.5f}, {0, 0, 1}, {0, 0}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f,  0.5f}, {0, 0, 1}, {1, 0}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 1}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {0, 1}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f, -0.5f}, {0, 0,-1}, {0, 0}, {1, 1, 1, 1}},
            {{-0.5f, -0.5f, -0.5f}, {0, 0,-1}, {1, 0}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f, -0.5f}, {0, 0,-1}, {1, 1}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f, -0.5f}, {0, 0,-1}, {0, 1}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f,  0.5f}, {0, 1, 0}, {0, 0}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f,  0.5f}, {0, 1, 0}, {1, 0}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 1}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {0, 1}, {1, 1, 1, 1}},
            {{-0.5f, -0.5f, -0.5f}, {0,-1, 0}, {0, 0}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f, -0.5f}, {0,-1, 0}, {1, 0}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f,  0.5f}, {0,-1, 0}, {1, 1}, {1, 1, 1, 1}},
            {{-0.5f, -0.5f,  0.5f}, {0,-1, 0}, {0, 1}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f,  0.5f}, {1, 0, 0}, {0, 0}, {1, 1, 1, 1}},
            {{ 0.5f, -0.5f, -0.5f}, {1, 0, 0}, {1, 0}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f, -0.5f}, {1, 0, 0}, {1, 1}, {1, 1, 1, 1}},
            {{ 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 1}, {1, 1, 1, 1}},
            {{-0.5f, -0.5f, -0.5f}, {-1,0, 0}, {0, 0}, {1, 1, 1, 1}},
            {{-0.5f, -0.5f,  0.5f}, {-1,0, 0}, {1, 0}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f,  0.5f}, {-1,0, 0}, {1, 1}, {1, 1, 1, 1}},
            {{-0.5f,  0.5f, -0.5f}, {-1,0, 0}, {0, 1}, {1, 1, 1, 1}}
        };
        std::vector<uint32_t> v2Idx;
        for (uint32_t f = 0u; f < 6u; ++f) {
            const uint32_t b = f * 4u;
            v2Idx.push_back(b + 0u); v2Idx.push_back(b + 1u); v2Idx.push_back(b + 2u);
            v2Idx.push_back(b + 0u); v2Idx.push_back(b + 2u); v2Idx.push_back(b + 3u);
        }
        std::vector<uint8_t> compactBlob;
        if (StaticMesh::SerializeCompactV2(v2Verts, v2Idx, compactBlob)) {
            (void)m_compactV2Mesh.LoadFromMemory(compactBlob.data(), compactBlob.size());
        } else {
            (void)Graphics::ProceduralMeshBuilder::CreateCube(m_compactV2Mesh, 1.0f, 1.0f, 0.9f, 0.9f, 0.95f);
        }
    }

    // SplineCurve Catmull-Rom + Tubo extruido (Ola 4 Cap. 17)
    {
        m_spline.Clear();
        const Core::Math::SplineVec3 pts[6]{
            {-5.5f, 2.6f,  2.0f},
            {-2.6f, 4.0f, -1.8f},
            { 0.0f, 3.2f,  1.2f},
            { 2.6f, 4.1f, -1.8f},
            { 5.5f, 2.7f,  2.0f},
            { 0.0f, 2.3f,  4.8f}
        };
        (void)m_spline.SetControlPoints(pts, 6u, Core::Math::SplineType::CatmullRom);
        (void)Graphics::ProceduralMeshBuilder::CreateSplineTube(m_splineTubeMesh, m_spline, 44u, 10u, 0.16f, 0.90f, 0.94f, 1.0f);
    }

    // MorphTargetMesh (Ola 4 Cap. 4.5): esfera base con 2 blend shapes
    {
        std::vector<MeshVertex> baseVerts;
        std::vector<uint32_t> baseIdx;
        constexpr uint32_t slices = 18u;
        constexpr uint32_t stacks = 12u;
        for (uint32_t st = 0u; st <= stacks; ++st) {
            const float phi = 3.14159265f * static_cast<float>(st) / static_cast<float>(stacks);
            const float sp = std::sin(phi);
            const float cp = std::cos(phi);
            for (uint32_t sl = 0u; sl <= slices; ++sl) {
                const float th = 6.28318530f * static_cast<float>(sl) / static_cast<float>(slices);
                const float nx = sp * std::cos(th);
                const float ny = cp;
                const float nz = sp * std::sin(th);
                MeshVertex v{};
                v.pos[0] = nx * 0.9f; v.pos[1] = ny * 0.9f; v.pos[2] = nz * 0.9f;
                v.normal[0] = nx; v.normal[1] = ny; v.normal[2] = nz;
                v.texCoord[0] = static_cast<float>(sl) / static_cast<float>(slices);
                v.texCoord[1] = static_cast<float>(st) / static_cast<float>(stacks);
                v.color[0] = 0.92f; v.color[1] = 0.88f; v.color[2] = 1.0f; v.color[3] = 1.0f;
                baseVerts.push_back(v);
            }
        }
        for (uint32_t st = 0u; st < stacks; ++st) {
            for (uint32_t sl = 0u; sl < slices; ++sl) {
                const uint32_t r0 = st * (slices + 1u) + sl;
                const uint32_t r1 = r0 + (slices + 1u);
                baseIdx.push_back(r0); baseIdx.push_back(r1); baseIdx.push_back(r0 + 1u);
                baseIdx.push_back(r0 + 1u); baseIdx.push_back(r1); baseIdx.push_back(r1 + 1u);
            }
        }
        std::vector<MorphDeltaVertex> deltas(baseVerts.size());
        for (size_t i = 0; i < baseVerts.size(); ++i) {
            const float x = baseVerts[i].normal[0];
            const float y = baseVerts[i].normal[1];
            const float z = baseVerts[i].normal[2];
            // Target 0: elongacion vertical/onda
            deltas[i].deltaPos[0][0] = -x * 0.18f;
            deltas[i].deltaPos[0][1] =  y * 0.55f;
            deltas[i].deltaPos[0][2] = -z * 0.18f;
            // Target 1: pulsacion radial por lobulos
            const float lobe = std::sin(x * 4.0f) * std::cos(z * 4.0f) * 0.32f;
            deltas[i].deltaPos[1][0] = x * lobe;
            deltas[i].deltaPos[1][1] = y * lobe * 0.4f;
            deltas[i].deltaPos[1][2] = z * lobe;
        }
        (void)m_morphMesh.CreateFromMeshAndDeltas(baseVerts, baseIdx, deltas, 2u);
    }

    m_tileTexLoaded = Graphics::TextureLoaderGX2::CreateProceduralReliefTexture(m_tileTex, 256u, "QA_G15_Tile");

    // 12 objetos seleccionables y cullables en 2 celdas (Cell 0 frente, Cell 1 trasera tras muro oclusor)
    m_props = {{
        {{-6.2f, 1.4f,  2.8f}, {1.2f, 2.8f, 1.2f}, {0.92f, 0.85f, 0.78f}, 1u,  0u, true},
        {{-3.0f, 1.2f,  3.2f}, {1.2f, 2.4f, 1.2f}, {0.78f, 0.90f, 0.96f}, 2u,  0u, false},
        {{ 3.0f, 1.2f,  3.2f}, {1.2f, 2.4f, 1.2f}, {0.96f, 0.84f, 0.72f}, 3u,  0u, true},
        {{ 6.2f, 1.4f,  2.8f}, {1.2f, 2.8f, 1.2f}, {0.82f, 0.94f, 0.82f}, 4u,  0u, false},
        {{-5.4f, 1.1f, -1.6f}, {1.4f, 2.2f, 1.4f}, {0.94f, 0.78f, 0.88f}, 5u,  0u, true},
        {{ 5.4f, 1.1f, -1.6f}, {1.4f, 2.2f, 1.4f}, {0.86f, 0.88f, 0.98f}, 6u,  0u, false},
        {{-2.8f, 2.2f, -3.5f}, {3.6f, 4.4f, 1.1f}, {0.65f, 0.68f, 0.74f}, 7u,  0u, false}, // Muro oclusor izquierdo
        {{ 2.8f, 2.2f, -3.5f}, {3.6f, 4.4f, 1.1f}, {0.65f, 0.68f, 0.74f}, 8u,  0u, false}, // Muro oclusor derecho
        {{-2.6f, 1.3f, -8.0f}, {1.3f, 2.6f, 1.3f}, {1.00f, 0.72f, 0.45f}, 9u,  1u, true},  // Alcoba trasera (Cell 1)
        {{ 2.6f, 1.3f, -8.0f}, {1.3f, 2.6f, 1.3f}, {0.45f, 0.88f, 1.00f}, 10u, 1u, true},  // Alcoba trasera (Cell 1)
        {{ 0.0f, 1.1f, -9.8f}, {1.8f, 2.2f, 1.5f}, {0.95f, 0.92f, 0.55f}, 11u, 1u, false}, // Alcoba trasera (Cell 1)
        {{ 0.0f, 0.75f, 0.5f}, {1.5f, 1.5f, 1.5f}, {0.90f, 0.92f, 0.96f}, 12u, 0u, true}   // Pedestal central
    }};

    m_sceneBvh.Clear();
    for (uint32_t i = 0u; i < PROP_COUNT; ++i) {
        const auto& p = m_props[i];
        const SpatialAABB box{
            Point3D{p.pos.x - p.scale.x * 0.5f, p.pos.y - p.scale.y * 0.5f, p.pos.z - p.scale.z * 0.5f},
            Point3D{p.pos.x + p.scale.x * 0.5f, p.pos.y + p.scale.y * 0.5f, p.pos.z + p.scale.z * 0.5f}
        };
        (void)m_sceneBvh.AddObject(i, box, p.cellIdx);
    }
    m_sceneBvh.Build();

    m_portalCuller.Clear();
    const uint32_t c0 = m_portalCuller.AddCell(SpatialAABB{{-20.0f, -2.0f, -3.5f}, {20.0f, 14.0f, 22.0f}});
    const uint32_t c1 = m_portalCuller.AddCell(SpatialAABB{{-4.6f, -2.0f, -14.0f}, {4.6f, 6.0f, -3.5f}});
    const Point3D gateCorners[4]{
        {-1.0f, 0.0f, -3.5f},
        { 1.0f, 0.0f, -3.5f},
        { 1.0f, 3.8f, -3.5f},
        {-1.0f, 3.8f, -3.5f}
    };
    m_portalGateIdx = m_portalCuller.AddPortal(c0, c1, gateCorners, true);

    m_decals.Clear();
    const float cyanTint[4]{0.25f, 0.90f, 1.00f, 0.92f};
    const float goldTint[4]{1.00f, 0.78f, 0.22f, 0.92f};
    (void)m_decals.AddDecal(Point3D{0.0f, 1.52f, 0.5f}, Point3D{0.0f, 0.35f, 0.0f}, Point3D{0.85f, 0.35f, 0.85f}, cyanTint);
    (void)m_decals.AddDecal(Point3D{-3.0f, 0.02f, 3.2f}, Point3D{0.0f, 0.0f, 0.0f}, Point3D{1.15f, 0.30f, 1.15f}, goldTint);

    m_renderGraph.SetGpuProfilerHooks(&GpuPassBeginHook, &GpuPassEndHook, this);
}

void SceneQA_RTR4_ClusteredDecals::OnQAExit() {
    if (!m_qaActive) {
        return;
    }
    m_qaActive = false;
    WaitForGpuIdleSafe();

    m_renderGraph.SetGpuProfilerHooks(nullptr, nullptr, nullptr);
    m_picker.Shutdown();
    m_gpuProfiler.Shutdown();
    m_occlusionPool.Shutdown();
    m_postFX.Shutdown();

    m_morphMesh.Destroy();
    m_splineTubeMesh.Destroy();
    m_compactV2Mesh.Destroy();
    m_boxMesh.Destroy();
    m_unitCubeMesh.Destroy();
    m_floorMesh.Destroy();

    if (m_tileTexLoaded) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_tileTex);
        m_tileTexLoaded = false;
    }
    if (m_lightBlockSaved) {
        MaterialRegistry::Instance().GetActiveLightBlock() = m_savedLightBlock;
        m_lightBlockSaved = false;
    }
}

void SceneQA_RTR4_ClusteredDecals::OnQAUpdate(float dt) {
    m_animTime += dt;
    m_decals.Update(dt);

    for (size_t p = 0; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::X)) {
            AudioManager::Instance().PlayClick();
            m_lightMode = (m_lightMode + 1u) % 3u;
        }
        if (pad.WasJustPressed(VirtualButton::A)) {
            AudioManager::Instance().PlayClick();
            m_portalOpen = !m_portalOpen;
            m_portalCuller.SetPortalOpen(m_portalGateIdx, m_portalOpen);
        }
        if (pad.WasJustPressed(VirtualButton::DPadDown)) {
            AudioManager::Instance().PlayClick();
            m_cullingEnabled = !m_cullingEnabled;
        }
    }

    const float w0 = 0.5f + 0.5f * std::sin(m_animTime * 2.1f);
    const float w1 = 0.5f + 0.5f * std::cos(m_animTime * 1.6f);
    m_morphMesh.SetWeights(w0, w1, 0.0f, 0.0f);

    const auto& touch = InputManager::Instance().GetTouchState();
    if (touch.justPressed && m_picker.IsReady()) {
        const float normX = std::clamp(touch.x / 1280.0f, 0.0f, 1.0f);
        const float normY = std::clamp(touch.y / 720.0f, 0.0f, 1.0f);
        const uint16_t picked = m_picker.ReadObjectId(normX, normY);
        if (picked != 0u) {
            m_selectedObjectId = picked;
            AudioManager::Instance().PlayClick();
            for (const auto& prop : m_props) {
                if (prop.objectId == picked) {
                    const float decalTint[4]{1.0f, 0.35f, 0.20f, 0.94f};
                    (void)m_decals.AddDecal(
                        Point3D{prop.pos.x, prop.pos.y + prop.scale.y * 0.5f + 0.02f, prop.pos.z},
                        Point3D{0.0f, m_animTime * 0.6f, 0.0f},
                        Point3D{0.85f, 0.45f, 0.85f},
                        decalTint, nullptr, 12.0f, 2.0f);
                    break;
                }
            }
        }
    }
}

void SceneQA_RTR4_ClusteredDecals::RenderPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    if (!m_picker.BeginPickPass(viewMatrix, projMatrix)) {
        return;
    }
    for (uint32_t i = 0u; i < PROP_COUNT; ++i) {
        const auto& prop = m_props[i];
        const StaticMesh& mesh = prop.useCompactV2 ? m_compactV2Mesh : m_boxMesh;
        const Matrix4x4 model = Matrix4x4::Translation(prop.pos.x, prop.pos.y, prop.pos.z) *
                                Matrix4x4::Scale(prop.scale.x, prop.scale.y, prop.scale.z);
        m_picker.RenderPickableMesh(mesh, model, prop.objectId);
    }
    m_picker.EndPickPass();
}

void SceneQA_RTR4_ClusteredDecals::RenderSceneClusteredPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_hdrActive = m_postFX.BeginHDRScenePass(0.02f, 0.03f, 0.05f, 1.0f);

    auto& renderer = ForwardRendererGX2::Instance();
    renderer.SetClusteredLightCuller(&m_culler);

    // 1. Suelo
    {
        MaterialPropertyBlock floorMat{};
        floorMat.diffuseTexture = m_tileTexLoaded ? &m_tileTex : nullptr;
        floorMat.ubo.albedoTint[0] = 0.56f;
        floorMat.ubo.albedoTint[1] = 0.58f;
        floorMat.ubo.albedoTint[2] = 0.64f;
        floorMat.ubo.pbrParams[0] = 0.52f;
        floorMat.ubo.pbrParams[1] = 0.08f;
        floorMat.ubo.pbrParams[2] = 1.0f;
        floorMat.ubo.pbrParams[3] = (m_lightMode == 1u) ? -1.0f : 1.0f;
        floorMat.ubo.materialParams[3] = 0.20f;
        renderer.RenderStaticMeshClustered(m_floorMesh, Matrix4x4::Identity(), floorMat);
    }

    // 2. Culling combinado: PortalCuller + SceneBVH + OcclusionQueryPool (1 frame de latencia)
    const Matrix4x4 vp = projMatrix * viewMatrix;
    const Point3D activeCamPos = renderer.GetCameraPosition();
    ViewFrustum frustum{};
    frustum.ExtractFromViewProj(vp);
    m_bvhVisibleCount = m_sceneBvh.QueryFrustum(frustum, m_bvhVisibleIds.data(), PROP_COUNT);
    (void)m_portalCuller.ComputeVisibleCells(activeCamPos, vp, m_visibleCellMask, nullptr, 0u);

    std::array<bool, PROP_COUNT> inBvhFrustum{};
    inBvhFrustum.fill(!m_cullingEnabled);
    if (m_cullingEnabled) {
        for (uint32_t k = 0u; k < std::min(m_bvhVisibleCount, PROP_COUNT); ++k) {
            const uint32_t idx = m_bvhVisibleIds[k];
            if (idx < PROP_COUNT) {
                inBvhFrustum[idx] = true;
            }
        }
    }

    // Registrar muros oclusores para OcclusionQueryPool (activo en GX2 SW Z-buf; GL usa HW depth)
    for (uint32_t occIdx : {6u, 7u}) {
        const auto& wall = m_props[occIdx];
        const SpatialAABB wBox{
            Point3D{wall.pos.x - wall.scale.x * 0.5f, wall.pos.y - wall.scale.y * 0.5f, wall.pos.z - wall.scale.z * 0.5f},
            Point3D{wall.pos.x + wall.scale.x * 0.5f, wall.pos.y + wall.scale.y * 0.5f, wall.pos.z + wall.scale.z * 0.5f}
        };
        m_occlusionPool.SubmitOccluderBox(wBox, vp);
    }

    const bool cameraInFrontOfWalls = (activeCamPos.z > -3.5f) &&
                                      (std::abs(activeCamPos.x) < 4.6f) &&
                                      (activeCamPos.y < 4.4f);
    const bool applyPortalMask = cameraInFrontOfWalls || !m_portalOpen;
    auto isCellVisible = [&](uint32_t cellIdx) noexcept -> bool {
        return !m_cullingEnabled || !applyPortalMask || ((m_visibleCellMask & (1u << cellIdx)) != 0u);
    };

    uint32_t drawn = 0u;
    for (uint32_t i = 0u; i < PROP_COUNT; ++i) {
        const auto& prop = m_props[i];
        const bool isOccluderWall = (i == 6u || i == 7u);
        const bool occVisible = !m_cullingEnabled || isOccluderWall || m_occlusionPool.IsVisibleLastFrame(i);
        if (!inBvhFrustum[i] || !isCellVisible(prop.cellIdx) || !occVisible) {
            continue;
        }
        MaterialPropertyBlock mat{};
        mat.diffuseTexture = m_tileTexLoaded ? &m_tileTex : nullptr;
        const bool isSelected = (prop.objectId == m_selectedObjectId);
        mat.ubo.albedoTint[0] = isSelected ? 1.0f : prop.color[0];
        mat.ubo.albedoTint[1] = isSelected ? 0.92f : prop.color[1];
        mat.ubo.albedoTint[2] = isSelected ? 0.35f : prop.color[2];
        mat.ubo.pbrParams[0] = 0.42f;
        mat.ubo.pbrParams[1] = 0.14f;
        mat.ubo.pbrParams[3] = (m_lightMode == 1u) ? -1.0f : 1.0f;
        mat.ubo.materialParams[3] = 0.22f;
        if (isSelected) {
            mat.ubo.emissive[0] = 0.35f;
            mat.ubo.emissive[1] = 0.22f;
        }

        const StaticMesh& mesh = prop.useCompactV2 ? m_compactV2Mesh : m_boxMesh;
        const Matrix4x4 model = Matrix4x4::Translation(prop.pos.x, prop.pos.y, prop.pos.z) *
                                Matrix4x4::Scale(prop.scale.x, prop.scale.y, prop.scale.z);
        renderer.RenderStaticMeshClustered(mesh, model, mat);
        ++drawn;
    }
    m_drawnPropsCount = drawn;

    // Emitir queries de oclusion para el frame siguiente (1 frame de latencia, cero stalls)
    constexpr float kProxyPad = 0.08f;
    constexpr float kCamInsideMargin = kNearPlane + 0.20f;
    for (uint32_t i = 0u; i < PROP_COUNT; ++i) {
        if (i == 6u || i == 7u) {
            m_occlusionPool.MarkConservativeVisible(i);
            continue;
        }
        const auto& prop = m_props[i];
        const float halfX = prop.scale.x * 0.5f + kProxyPad * 0.5f;
        const float halfY = prop.scale.y * 0.5f + kProxyPad * 0.5f;
        const float halfZ = prop.scale.z * 0.5f + kProxyPad * 0.5f;
        const bool camInsideBox =
            (std::abs(activeCamPos.x - prop.pos.x) <= (halfX + kCamInsideMargin)) &&
            (std::abs(activeCamPos.y - prop.pos.y) <= (halfY + kCamInsideMargin)) &&
            (std::abs(activeCamPos.z - prop.pos.z) <= (halfZ + kCamInsideMargin));

        if (!inBvhFrustum[i] || !isCellVisible(prop.cellIdx) || camInsideBox) {
            m_occlusionPool.MarkConservativeVisible(i);
            continue;
        }

        const SpatialAABB pBox{
            Point3D{prop.pos.x - halfX, prop.pos.y - halfY, prop.pos.z - halfZ},
            Point3D{prop.pos.x + halfX, prop.pos.y + halfY, prop.pos.z + halfZ}
        };
        m_occlusionPool.BeginQuery(i);
#if !defined(__WIIU__) && !defined(__wiiu__)
        const Matrix4x4 model = Matrix4x4::Translation(prop.pos.x, prop.pos.y, prop.pos.z) *
                                Matrix4x4::Scale(prop.scale.x + kProxyPad, prop.scale.y + kProxyPad, prop.scale.z + kProxyPad);
        renderer.RenderOcclusionProxyBox(m_unitCubeMesh, model);
#endif
        m_occlusionPool.EndQuery(i);
        m_occlusionPool.TestQueryBox(i, pBox, vp);
    }
    m_occlusionCulledCount = m_occlusionPool.GetCulledCount();
}

void SceneQA_RTR4_ClusteredDecals::RenderMorphSplineDecalsPass() {
    auto& renderer = ForwardRendererGX2::Instance();

    // 1. Tubo extruido por SplineCurve (Ola 4 Cap. 17)
    {
        MaterialPropertyBlock tubeMat{};
        tubeMat.ubo.albedoTint[0] = 0.35f;
        tubeMat.ubo.albedoTint[1] = 0.85f;
        tubeMat.ubo.albedoTint[2] = 1.00f;
        tubeMat.ubo.pbrParams[0] = 0.28f;
        tubeMat.ubo.pbrParams[1] = 0.65f;
        tubeMat.ubo.pbrParams[3] = (m_lightMode == 1u) ? -1.0f : 1.0f;
        renderer.RenderStaticMeshClustered(m_splineTubeMesh, Matrix4x4::Identity(), tubeMat);
    }

    // 2. Malla animada con Morph Targets GPU (Ola 4 Cap. 4.5)
    {
        MaterialPropertyBlock morphMat{};
        morphMat.ubo.albedoTint[0] = 0.92f;
        morphMat.ubo.albedoTint[1] = 0.72f;
        morphMat.ubo.albedoTint[2] = 1.00f;
        morphMat.ubo.pbrParams[0] = 0.32f;
        morphMat.ubo.pbrParams[1] = 0.25f;
        morphMat.ubo.materialParams[3] = 0.28f;
        renderer.RenderMorphTargetMesh(
            m_morphMesh, Matrix4x4::Translation(0.0f, 2.35f, 0.5f), morphMat);
    }

    // 3. Projected Box Decals sobre Depth D32F (Ola 4 Cap. 20.2)
    if (m_hdrActive && m_postFX.GetHDRRenderTarget().HasSampleableDepth() && m_decals.GetActiveCount() > 0u) {
        GX2Texture* safeDepth = renderer.PrepareSoftParticleDepth(
            m_postFX.GetHDRRenderTarget().GetDepthTexture(),
            m_postFX.GetWidth(), m_postFX.GetHeight());
        if (safeDepth) {
            renderer.RenderDecalSystem(m_unitCubeMesh, m_decals, safeDepth,
                                       m_postFX.GetWidth(), m_postFX.GetHeight());
        }
    }
}

void SceneQA_RTR4_ClusteredDecals::RenderPostHDRPass() {
    ForwardRendererGX2::Instance().EndFrame();
    if (m_hdrActive) {
#if defined(__WIIU__) || defined(__wiiu__)
        m_postFX.EndHDRScenePassAndCompose(
            m_postSettings,
            static_cast<GX2ContextState*>(Window::GetActiveNativeContextState()),
            static_cast<GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer()),
            static_cast<GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer()),
            1280u, 720u);
#else
        m_postFX.EndHDRScenePassAndCompose(m_postSettings, nullptr, nullptr, nullptr, 1280u, 720u);
#endif
        m_hdrActive = false;
    }
}

void SceneQA_RTR4_ClusteredDecals::OnQARender3D(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_currView = viewMatrix;
    m_currProj = projMatrix;

    m_gpuProfiler.BeginFrame();
    m_occlusionPool.BeginFrame();

    // Poblar 48 luces puntuales dinamicas en 3 anillos proporcionales y clasificar clusters 16x8x16 en CPU Core 2
    m_culler.Clear();
    m_culler.SetHeatmapMode(m_lightMode == 2u);
    struct RingSpec {
        uint32_t count;
        float orbitRadius;
        float lightRadius;
        float speed;
    };
    constexpr RingSpec kRings[3]{
        {8u,  3.4f,  2.2f, 0.45f},
        {16u, 7.2f,  2.4f, 0.57f},
        {24u, 11.4f, 2.5f, 0.69f}
    };
    uint32_t lightIdx = 0u;
    for (const auto& ring : kRings) {
        const float step = 6.2831853f / static_cast<float>(ring.count);
        for (uint32_t k = 0u; k < ring.count && lightIdx < CLUSTERED_LIGHT_COUNT; ++k) {
            const float ang = m_animTime * ring.speed + static_cast<float>(k) * step;
            const float lx = std::cos(ang) * ring.orbitRadius;
            const float lz = std::sin(ang) * ring.orbitRadius - 1.5f;
            const float ly = 0.85f + 1.35f * std::sin(m_animTime * 1.4f + static_cast<float>(lightIdx) * 0.5f) * 0.5f + 0.7f;
            const float hue = static_cast<float>(lightIdx % 6u) / 6.0f;
            const Point3D col{
                0.55f + 0.45f * std::cos(hue * 6.28318f),
                0.55f + 0.45f * std::cos((hue + 0.333f) * 6.28318f),
                0.55f + 0.45f * std::cos((hue + 0.667f) * 6.28318f)
            };
            (void)m_culler.AddLight(Point3D{lx, ly, lz}, ring.lightRadius, col, 2.15f);
            ++lightIdx;
        }
    }
    m_culler.BuildClusters(viewMatrix, projMatrix, kClusterNear, kClusterFar);

    LightBlockUBO dirBlock = MaterialRegistry::Instance().GetActiveLightBlock();
    dirBlock.ClearPointLights();
    dirBlock.ClearSpotLight();
    dirBlock.ClearAreaLight();
    dirBlock.SetDirectionalLight(Point3D{0.45f, 0.75f, 0.48f}, Point3D{0.55f, 0.58f, 0.66f}, 32.0f);
    MaterialRegistry::Instance().GetActiveLightBlock() = dirBlock;

    // Unico RenderGraph sin colisiones de indice (0=PickID, 1=Clustered48, 2=MorphDecal, 3=PostHDR)
    m_renderGraph.Reset();
    (void)m_renderGraph.AddPass("PickID", ProfileZone::Render3D, &PassPickHook, this, true);
    (void)m_renderGraph.AddPass("Clustered48", ProfileZone::OpaquePBR, &PassClusteredSceneHook, this, true);
    (void)m_renderGraph.AddPass("MorphDecal", ProfileZone::Render3D, &PassMorphSplineDecalsHook, this, true);
    (void)m_renderGraph.AddPass("PostHDR", ProfileZone::PostFX, &PassPostHDRHook, this, true);
    m_renderGraph.Execute();

    m_gpuProfiler.EndFrame();
}

void SceneQA_RTR4_ClusteredDecals::OnQARenderHUD() {
    const char* modeLabel = (m_lightMode == 0u) ? "CLUSTERED 48"
                          : ((m_lightMode == 1u) ? "FORWARD 8" : "CLUSTER HEATMAP");

    StackString<128> line1;
    line1.Format(NELEO_LOC_CSTR("qag15.line1"),
                 modeLabel,
                 m_culler.GetActiveLightCount(),
                 m_culler.GetOccupiedClusterCount(),
                 m_culler.GetMaxLightsInAnyCluster());

    StackString<128> line2;
    line2.Format(NELEO_LOC_CSTR("qag15.line2"),
                 m_cullingEnabled ? "ON" : "OFF",
                 m_portalOpen ? "OPEN" : "CLOSED",
                 m_drawnPropsCount,
                 PROP_COUNT,
                 m_bvhVisibleCount,
                 m_occlusionCulledCount);

    StackString<128> line3;
    line3.Format(NELEO_LOC_CSTR("qag15.line3"),
                 static_cast<unsigned>(m_selectedObjectId),
                 m_decals.GetActiveCount(),
                 static_cast<double>(m_gpuProfiler.GetTotalGpuMs()),
                 static_cast<double>(m_gpuProfiler.GetLastPassGpuUs(0u)),
                 static_cast<double>(m_gpuProfiler.GetLastPassGpuUs(1u)));

    Render2D::DrawBox(18, 566, 1244, 82, ColorRGBA{8, 16, 28, 205}, ColorRGBA{80, 150, 210, 255});
    Render2D::DrawPixelString(line1.string_view(), 24, 572, 2, ColorRGBA{120, 255, 190, 255});
    Render2D::DrawPixelString(line2.string_view(), 24, 592, 2, ColorRGBA::White());
    Render2D::DrawPixelString(line3.string_view(), 24, 612, 2, ColorRGBA{255, 220, 120, 255});
    Render2D::DrawPixelString(NELEO_LOC("qag15.tip"), 24, 632, 1, ColorRGBA{190, 225, 255, 255});
}

} // namespace Neleo
