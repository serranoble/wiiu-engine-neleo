#include "Scene/GameScene3D.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/Window.hpp"
#include "Graphics/DecalSystem.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/RHI/RHIFullscreenShader.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Core/MemoryManager.hpp"
#include <algorithm>
#include <cstring>

#if defined(__WIIU__) || defined(__wiiu__)
#include <proc_ui/procui.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/event.h>
#include <gx2/state.h>
#include <gx2/clear.h>
#include <gx2r/surface.h>
#else
#include "Graphics/GL/GLFunctions.hpp"
#endif

namespace {

void DrainGPUQueueIfForeground() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if (ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Neleo::Window::HasForeground() && !Neleo::Window::IsExitingProcUI()) {
        GX2DrawDone();
    }
#endif
}

} // namespace

namespace Neleo {

GameScene3D::GameScene3D() = default;

GameScene3D::~GameScene3D() {
    // Destrucción determinista RAII: libera memoria en eDRAM y MEM1
    DestroyGX2Pipeline();
}

void GameScene3D::OnEnter() {
    // 1. Inicializar la tubería de hardware Latte GX2 (Z-Buffer + ContextState)
    if (!InitGX2Pipeline()) {
        return;
    }
    // 2. Invocar la inicialización específica del juego derivado
    OnGameInit();
}

void GameScene3D::OnExit() {
    // 1. Drenar la cola de GPU antes de destruir mallas/búferes en escenas derivadas
    DrainGPUQueueIfForeground();
    // 2. Invocar la limpieza específica del juego derivado
    OnGameExit();
    // 3. Liberar recursos de bajo nivel de silicio de forma segura
    DestroyGX2Pipeline();
}

void GameScene3D::Update(float dt) {
    // -------------------------------------------------------------------------
    // TELEMETRÍA DE RENDIMIENTO: Filtrado temporal de FPS y FrameTime
    // Fuente: Jason Gregory (Game Engine Architecture 3rd Ed., Cap. 7.5.3)
    // -------------------------------------------------------------------------
    m_fpsTimer += dt;
    ++m_frameCount;
    if (m_fpsTimer >= 0.5f) {
        m_fps = static_cast<float>(m_frameCount) / m_fpsTimer;
        m_frameTimeMs = (m_fps > 0.0f) ? (1000.0f / m_fps) : 16.6f;
        m_frameCount = 0;
        m_fpsTimer = 0.0f;
    }

    // Invocar actualización de lógica de juego polimórfica
    OnGameUpdate(dt);

    if (!DebugFreeCamera::Instance().IsActive()) {
        const Point3D orbitPos = m_orbitCamera.GetPosition();
        const Point3D lookDir = m_orbitCamera.GetTarget() - orbitPos;
        DebugFreeCamera::Instance().SetStandbyPoseFromLookDir(orbitPos, lookDir);
    }
}

Matrix4x4 GameScene3D::GetProjectionMatrix() const noexcept {
    // Matriz de proyección en perspectiva calculada en radianes
    Matrix4x4 proj = Matrix4x4::Perspective(m_fovYRad, m_aspectRatio, m_nearPlane, m_farPlane);
    if (m_reversedZ && m_farPlane > m_nearPlane) {
        const float span = m_farPlane - m_nearPlane;
        // Mapea profundidad Z a [1.0 (near) .. 0.0 (far)] manteniendo f = cot(fovY/2)
        proj.m[10] = m_nearPlane / span;
        proj.m[14] = (m_nearPlane * m_farPlane) / span;
    }
    return proj;
}

void GameScene3D::ShiftWorldOrigin(const Point3D& delta) noexcept {
    // 1. Desplazar todas las entidades ECS con TransformComponent
    m_ecsWorld.ForEach<TransformComponent>([&delta](Entity, TransformComponent& tf) noexcept {
        tf.position = tf.position + delta;
        tf.isDirty = true;
    });

    // 2. Desplazar cámara orbital y cámara libre si está activa
    m_orbitCamera.ShiftOrigin(delta);

    // 3. Sincronizar posición de cámara de niebla atmosférica e invalidar Motion Blur por salto de origen
    m_postSettings.fogCamPos = m_postSettings.fogCamPos + delta;
    m_hasPrevViewProj = false;
}

Matrix4x4 GameScene3D::GetViewProjectionMatrix() const noexcept {
    return GetProjectionMatrix() * GetViewMatrix();
}

bool GameScene3D::SetHDRPipelineEnabled(bool enabled,
                                        Graphics::RenderTargetFormat hdrFormat,
                                        bool useActiveTierResolution) {
    m_hdrPipelineEnabled = enabled;
    m_hdrColorFormat = hdrFormat;
    if (!enabled) {
        return true;
    }
    uint32_t targetW = 1280u;
    uint32_t targetH = 720u;
    if (useActiveTierResolution) {
        const TierBudgetProfile tier = EngineConfig::Instance().graphics.GetActiveTierProfile();
        targetW = std::clamp(tier.hdrRenderWidth, 64u, 1920u);
        targetH = std::clamp(tier.hdrRenderHeight, 64u, 1080u);
    }
    if (m_postProcessHdr.IsReady() &&
        m_postProcessHdr.GetWidth() == targetW &&
        m_postProcessHdr.GetHeight() == targetH &&
        m_postProcessHdr.GetHDRColorFormat() == hdrFormat) {
        return true;
    }
    if (!m_postProcessHdr.Initialize(targetW, targetH, hdrFormat)) {
        m_hdrPipelineEnabled = false;
        return false;
    }
    return true;
}

bool GameScene3D::SetDirectionalCSMEnabled(bool enabled,
                                           uint32_t cascadeResolution,
                                           float maxShadowDist,
                                           float splitLambda,
                                           uint32_t cascadeCount) {
    const uint32_t clampedCascades = std::clamp(cascadeCount, 1u, ShadowMapRendererGX2::MAX_CSM_CASCADES);
    const uint32_t maxSingleRes = (clampedCascades == 1u) ? 2048u : 1024u;
    m_csmPipelineEnabled = enabled;
    m_csmConfig.cascadeCount = clampedCascades;
    m_csmConfig.shadowMapResolution = std::clamp(cascadeResolution, 256u, maxSingleRes);
    m_csmConfig.maxShadowDistance = std::max(maxShadowDist, 10.0f);
    m_csmConfig.splitLambda = std::clamp(splitLambda, 0.0f, 1.0f);
    if (!enabled) {
        return true;
    }
    auto& shadowMgr = ShadowMapRendererGX2::Instance();
    const bool expectAtlas = (clampedCascades > 1u);
    if (!shadowMgr.IsReady() ||
        shadowMgr.IsCSMAtlas() != expectAtlas ||
        shadowMgr.GetActiveCascadeCount() != clampedCascades ||
        shadowMgr.GetResolution() != m_csmConfig.shadowMapResolution) {
        if (!shadowMgr.InitializeCSM(m_csmConfig.shadowMapResolution, clampedCascades)) {
            m_csmPipelineEnabled = false;
            return false;
        }
        m_csmConfig.shadowMapResolution = shadowMgr.GetResolution();
    }
    return true;
}

GX2Texture* GameScene3D::GetActiveSceneDepthTexture() noexcept {
    if (m_hdrPipelineEnabled && m_postProcessHdr.IsReady()) {
        return m_postProcessHdr.GetHDRRenderTarget().GetDepthTexture();
    }
    return nullptr;
}

void GameScene3D::Render() {
    const Matrix4x4 viewMatrix = GetViewMatrix();
    const Matrix4x4 projMatrix = GetProjectionMatrix();
    const Matrix4x4 viewProj = projMatrix * viewMatrix;
    const Point3D camPos = DebugFreeCamera::Instance().IsActive()
        ? DebugFreeCamera::Instance().GetPosition()
        : m_orbitCamera.GetPosition();
    const Point3D camTarget = DebugFreeCamera::Instance().IsActive()
        ? (camPos + Point3D{-viewMatrix.m[2], -viewMatrix.m[6], -viewMatrix.m[10]})
        : m_orbitCamera.GetTarget();

    // Sincronizar matrices y planos de cámara para Niebla Atmosférica, SSAO, DoF y Motion Blur
    m_postSettings.cameraNear = m_nearPlane;
    m_postSettings.cameraFar = m_farPlane;
    m_postSettings.cameraFovYRad = m_fovYRad;
    m_postSettings.fogCamPos = camPos;
    (void)DecalSystem::InvertMatrix4x4(viewProj, m_postSettings.invViewProj);
    m_postSettings.prevViewProj = m_prevViewProj;
    m_postSettings.hasPrevViewProj = m_hasPrevViewProj;

    const float r = static_cast<float>(m_clearColor.r) / 255.0f;
    const float g = static_cast<float>(m_clearColor.g) / 255.0f;
    const float b = static_cast<float>(m_clearColor.b) / 255.0f;
    const float a = static_cast<float>(m_clearColor.a) / 255.0f;

    auto& shadowMgr = ShadowMapRendererGX2::Instance();
    auto& fwdRenderer = ForwardRendererGX2::Instance();
    const uint32_t activeCascades = std::clamp(m_csmConfig.cascadeCount, 1u, ShadowMapRendererGX2::MAX_CSM_CASCADES);
    const bool runCSM = m_csmPipelineEnabled && shadowMgr.IsReady() &&
                        (shadowMgr.GetActiveCascadeCount() == activeCascades);
    if (runCSM) {
        ShadowCameraDesc sCam{};
        sCam.position = camPos;
        sCam.target = camTarget;
        sCam.up = Point3D{0.0f, 1.0f, 0.0f};
        sCam.fovDeg = m_fovYRad * (180.0f / 3.14159265358979323846f);
        sCam.aspectRatio = m_aspectRatio;
        sCam.nearClip = m_nearPlane;
        sCam.farClip = std::min(m_farPlane, m_csmConfig.maxShadowDistance);
        // ShadowSystem::ComputeCascades espera el vector de propagación de la luz (desde el sol hacia el suelo)
        const Point3D lightTravelDir{-m_shadowLightDir.x, -m_shadowLightDir.y, -m_shadowLightDir.z};
        ShadowSystem::ComputeCascades(sCam, lightTravelDir, m_csmConfig, m_csmCascades);
    }

#if defined(__WIIU__) || defined(__wiiu__)
    m_pColorBuffer = static_cast<GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer());
    m_pDepthBuffer = static_cast<GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer());
    if (!m_nativeContextState || !m_pColorBuffer) {
        return;
    }

    // Pase 1: Sombras direccionales (1 cascada enfocada o atlas CSM de 2 cascadas)
    if (runCSM) {
        if (shadowMgr.BeginShadowPassCSM(m_csmCascades, activeCascades, m_nativeContextState, true, 2.0f, 1.5f)) {
            for (uint32_t c = 0u; c < activeCascades; ++c) {
                shadowMgr.SelectCascade(c);
                ViewFrustum cf{};
                cf.ExtractFromViewProj(m_csmCascades[c].lightViewProjMatrix);
                OnGameRenderShadowCasters(shadowMgr, c, cf);
            }
            shadowMgr.EndShadowPass(m_nativeContextState, m_pColorBuffer, m_pDepthBuffer, 1280u, 720u);
        }
    }

    // Pase 2: Escena 3D (HDR lineal o LDR directo)
    const bool useHDR = m_hdrPipelineEnabled && m_postProcessHdr.IsReady() &&
                        m_postProcessHdr.BeginHDRScenePass(r, g, b, a);
    if (!useHDR) {
        GX2SetContextState(m_nativeContextState);
        GX2SetColorBuffer(m_pColorBuffer, GX2_RENDER_TARGET_0);
        if (m_pDepthBuffer) GX2SetDepthBuffer(m_pDepthBuffer);
        GX2SetViewport(0.0f, 0.0f, 1280.0f, 720.0f, 0.0f, 1.0f);
        GX2SetScissor(0, 0, 1280, 720);
        GX2ClearColor(m_pColorBuffer, r, g, b, a);
        if (m_pDepthBuffer) GX2ClearDepthStencilEx(m_pDepthBuffer, 1.0f, 0u, GX2_CLEAR_FLAGS_DEPTH);
        GX2SetContextState(m_nativeContextState);
        GX2SetColorBuffer(m_pColorBuffer, GX2_RENDER_TARGET_0);
        if (m_pDepthBuffer) GX2SetDepthBuffer(m_pDepthBuffer);
        GX2SetViewport(0.0f, 0.0f, 1280.0f, 720.0f, 0.0f, 1.0f);
        GX2SetScissor(0, 0, 1280, 720);
        GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
        RHIPipelineCache::Instance().Invalidate();
    }

    const RHIFullscreenShader::ScopedActiveFrameTargets scopedTargets(
        m_pColorBuffer, m_pDepthBuffer);
    DebugDraw3D::SetMatrices(viewMatrix, projMatrix, 1280.0f, 720.0f, m_nearPlane);

    fwdRenderer.SetLinearHDROutput(useHDR);
    fwdRenderer.BeginFrame(camPos, viewMatrix, projMatrix);
    if (runCSM) {
        if (activeCascades == 1u) {
            fwdRenderer.SetDirectionalShadowState(
                m_csmCascades[0].lightViewProjMatrix,
                m_csmShadowMode,
                m_csmDepthBias,
                1.0f / static_cast<float>(shadowMgr.GetResolution()),
                m_csmMinLit);
        } else {
            fwdRenderer.SetDirectionalCSMState(
                m_csmCascades[0].lightViewProjMatrix,
                m_csmCascades[1].lightViewProjMatrix,
                m_csmCascades[0].splitDepthFar,
                m_csmShadowMode,
                m_csmDepthBias,
                1.0f / static_cast<float>(shadowMgr.GetWidth()),
                1.0f / static_cast<float>(shadowMgr.GetHeight()),
                m_csmMinLit);
        }
    }
    OnGameRender3D(fwdRenderer);
    fwdRenderer.FlushRenderQueue();
    GX2Texture* depthTex = useHDR ? m_postProcessHdr.GetHDRRenderTarget().GetDepthTexture() : nullptr;
    if (depthTex) {
        depthTex = fwdRenderer.PrepareSoftParticleDepth(
            depthTex, m_postProcessHdr.GetWidth(), m_postProcessHdr.GetHeight());
    }
    OnGameRenderDecals(fwdRenderer, depthTex);
    OnGameRenderTransparents(fwdRenderer, depthTex);
    fwdRenderer.EndFrame();
    fwdRenderer.SetLinearHDROutput(false);

    // Pase 3: Composición HDR (Niebla Atmosférica + SSAO + God Rays + Motion Blur + Bloom + ACES + LUT + FXAA)
    if (useHDR) {
        m_postProcessHdr.EndHDRScenePassAndCompose(
            m_postSettings, m_nativeContextState, m_pColorBuffer, m_pDepthBuffer, 1280u, 720u);
    }

    // Pase 4: Interfaz 2D aislada (Debug3D + HUD)
    {
        UI::ScopedUIPass uiPass(m_nativeContextState, m_pColorBuffer);
        OnGameRenderDebug3D();
        OnGameRenderHUD();
    }
#else
    if (runCSM) {
        if (shadowMgr.BeginShadowPassCSM(m_csmCascades, activeCascades, nullptr, true, 2.0f, 1.5f)) {
            for (uint32_t c = 0u; c < activeCascades; ++c) {
                shadowMgr.SelectCascade(c);
                ViewFrustum cf{};
                cf.ExtractFromViewProj(m_csmCascades[c].lightViewProjMatrix);
                OnGameRenderShadowCasters(shadowMgr, c, cf);
            }
            shadowMgr.EndShadowPass(nullptr, nullptr, nullptr, 1280u, 720u);
        }
    }

    const bool useHDR = m_hdrPipelineEnabled && m_postProcessHdr.IsReady() &&
                        m_postProcessHdr.BeginHDRScenePass(r, g, b, a);
    if (!useHDR && Graphics::GL::IsLoaded()) {
        const auto& gl = Graphics::GL::GetFunctions();
        Graphics::GL::GLint vp[4]{0, 0, 1280, 720};
        if (gl.GetIntegerv) {
            gl.GetIntegerv(Graphics::GL::GL_VIEWPORT_VAL, vp);
        }
        gl.Enable(Graphics::GL::GL_SCISSOR_TEST_VAL);
        gl.Scissor(vp[0], vp[1], vp[2], vp[3]);
        gl.ClearColor(r, g, b, a);
        gl.Clear(Graphics::GL::GL_COLOR_BUFFER_BIT_VAL | Graphics::GL::GL_DEPTH_BUFFER_BIT_VAL);
        gl.Disable(Graphics::GL::GL_SCISSOR_TEST_VAL);
    }

    DebugDraw3D::SetMatrices(viewMatrix, projMatrix, 1280.0f, 720.0f, m_nearPlane);

    fwdRenderer.SetLinearHDROutput(useHDR);
    fwdRenderer.BeginFrame(camPos, viewMatrix, projMatrix);
    if (runCSM) {
        if (activeCascades == 1u) {
            fwdRenderer.SetDirectionalShadowState(
                m_csmCascades[0].lightViewProjMatrix,
                m_csmShadowMode,
                m_csmDepthBias,
                1.0f / static_cast<float>(shadowMgr.GetResolution()),
                m_csmMinLit);
        } else {
            fwdRenderer.SetDirectionalCSMState(
                m_csmCascades[0].lightViewProjMatrix,
                m_csmCascades[1].lightViewProjMatrix,
                m_csmCascades[0].splitDepthFar,
                m_csmShadowMode,
                m_csmDepthBias,
                1.0f / static_cast<float>(shadowMgr.GetWidth()),
                1.0f / static_cast<float>(shadowMgr.GetHeight()),
                m_csmMinLit);
        }
    }
    OnGameRender3D(fwdRenderer);
    fwdRenderer.FlushRenderQueue();
    GX2Texture* depthTex = useHDR ? m_postProcessHdr.GetHDRRenderTarget().GetDepthTexture() : nullptr;
    if (depthTex) {
        depthTex = fwdRenderer.PrepareSoftParticleDepth(
            depthTex, m_postProcessHdr.GetWidth(), m_postProcessHdr.GetHeight());
    }
    OnGameRenderDecals(fwdRenderer, depthTex);
    OnGameRenderTransparents(fwdRenderer, depthTex);
    fwdRenderer.EndFrame();
    fwdRenderer.SetLinearHDROutput(false);

    if (useHDR) {
        m_postProcessHdr.EndHDRScenePassAndCompose(m_postSettings, nullptr, nullptr, nullptr, 1280u, 720u);
    }

    Render2D::Begin();
    OnGameRenderDebug3D();
    OnGameRenderHUD();
    Render2D::End();
#endif

    m_prevViewProj = viewProj;
    m_hasPrevViewProj = true;
}

bool GameScene3D::InitGX2Pipeline() {
#if defined(__WIIU__) || defined(__wiiu__)
    // 1. Inicializar shaders, samplers y estado de ForwardRendererGX2
    const bool rendererOk = ForwardRendererGX2::Instance().Initialize();

    // 2. Reutilizar el DepthBuffer principal en eDRAM/MEM1 (560 GB/s + HiZ) gestionado por WindowWiiU
    //    (evita el cuello de botella DDR3/MEM2 de 12.8 GB/s y sobrevive automáticamente a ProcUI/HOME).
    m_pDepthBuffer = static_cast<GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer());

    // 3. Crear Context State con alineación estricta de 256 bytes
    if (!m_nativeContextState) {
        m_nativeContextState = static_cast<GX2ContextState*>(
            MemoryManager::Instance().AllocAligned(GX2_CONTEXT_STATE_ALIGNMENT, sizeof(GX2ContextState),
                                                  MemoryTag::ContextState, "GameScene3D_ContextState")
        );
        if (m_nativeContextState) {
            GX2SetupContextStateEx(m_nativeContextState, TRUE);
        }
    }

    return rendererOk && (m_nativeContextState != nullptr);
#else
    return ForwardRendererGX2::Instance().Initialize();
#endif
}

void GameScene3D::DestroyGX2Pipeline() {
#if defined(__WIIU__) || defined(__wiiu__)
    // Limpiar registro global de targets antes de liberar las superficies GPU
    RHIFullscreenShader::ClearActiveFrameTargets();

    // Guarda de micronúcleo de Cafe OS: solo drenar si el proceso está activo en primer plano
    DrainGPUQueueIfForeground();

    // Liberación automática RAII de todas las texturas, PostProcessHDR y CubeMap de la escena (GPU ya drenada)
    m_postProcessHdr.Shutdown();
    m_hasPrevViewProj = false;
    ReleaseSceneTextures();

    m_pColorBuffer = nullptr;
    m_pDepthBuffer = nullptr;

    // Liberación del Context State alineado
    if (m_nativeContextState) {
        void* rawCtx = static_cast<void*>(m_nativeContextState);
        MemoryManager::Instance().FreeAligned(rawCtx);
        m_nativeContextState = nullptr;
    }
#else
    m_postProcessHdr.Shutdown();
    m_hasPrevViewProj = false;
    ReleaseSceneTextures();
#endif
}

ResourceHandle<GX2Texture> GameScene3D::LoadSceneTexture(std::string_view filepath, const char* debugLabel) {
    ResourceHandle<GX2Texture> handle = m_sceneTexturePool.Emplace();
    GX2Texture* tex = m_sceneTexturePool.Get(handle);
    if (!tex) {
        return ResourceHandle<GX2Texture>{};
    }
    if (!Graphics::TextureLoaderGX2::LoadCookedTextureFromFile(filepath, *tex, debugLabel)) {
        m_sceneTexturePool.Destroy(handle);
        return ResourceHandle<GX2Texture>{};
    }
    return handle;
}

ResourceHandle<GX2Texture> GameScene3D::LoadSceneTextureFromMemory(const uint8_t* data, size_t size, const char* debugLabel) {
    ResourceHandle<GX2Texture> handle = m_sceneTexturePool.Emplace();
    GX2Texture* tex = m_sceneTexturePool.Get(handle);
    if (!tex) {
        return ResourceHandle<GX2Texture>{};
    }
    if (!Graphics::TextureLoaderGX2::LoadCookedTextureFromMemory(data, size, *tex, debugLabel)) {
        m_sceneTexturePool.Destroy(handle);
        return ResourceHandle<GX2Texture>{};
    }
    return handle;
}

ResourceHandle<GX2Texture> GameScene3D::CreateSceneSolidTexture(uint32_t rgba8Color, const char* debugLabel) {
    ResourceHandle<GX2Texture> handle = m_sceneTexturePool.Emplace();
    GX2Texture* tex = m_sceneTexturePool.Get(handle);
    if (!tex) {
        return ResourceHandle<GX2Texture>{};
    }
    if (!Graphics::TextureLoaderGX2::CreateSolidColorTexture(*tex, rgba8Color, debugLabel)) {
        m_sceneTexturePool.Destroy(handle);
        return ResourceHandle<GX2Texture>{};
    }
    return handle;
}

bool GameScene3D::LoadSceneCubeMap(std::string_view filepath, const char* debugLabel) {
    if (m_sceneCubeMapCreated) {
        DrainGPUQueueIfForeground();
        Graphics::TextureLoaderGX2::DestroyTexture(m_sceneCubeMap);
        m_sceneCubeMapCreated = false;
    }
    if (Graphics::TextureLoaderGX2::LoadCookedCubeMapFromFile(filepath, m_sceneCubeMap, debugLabel)) {
        m_sceneCubeMapCreated = true;
        return true;
    }
    return false;
}

bool GameScene3D::LoadSceneCubeMapFromMemory(const uint8_t* data, size_t size, const char* debugLabel) {
    if (m_sceneCubeMapCreated) {
        DrainGPUQueueIfForeground();
        Graphics::TextureLoaderGX2::DestroyTexture(m_sceneCubeMap);
        m_sceneCubeMapCreated = false;
    }
    if (Graphics::TextureLoaderGX2::LoadCookedCubeMapFromMemory(data, size, m_sceneCubeMap, debugLabel)) {
        m_sceneCubeMapCreated = true;
        return true;
    }
    return false;
}

GX2Texture* GameScene3D::GetSceneTexture(ResourceHandle<GX2Texture> handle) noexcept {
    return m_sceneTexturePool.Get(handle);
}

GX2Texture* GameScene3D::GetSceneCubeMap() noexcept {
    return m_sceneCubeMapCreated ? &m_sceneCubeMap : nullptr;
}

void GameScene3D::ReleaseSceneTextures() noexcept {
    m_sceneTexturePool.ForEachActive([](GX2Texture& tex) {
        Graphics::TextureLoaderGX2::DestroyTexture(tex);
    });
    m_sceneTexturePool.Clear();
    if (m_sceneCubeMapCreated) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_sceneCubeMap);
        m_sceneCubeMapCreated = false;
    }
}

} // namespace Neleo
