#pragma once

/**
 * @file ForwardRendererGX2.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de ForwardRendererGX2.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Graphics/RHI/RHIPipelineState.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/ShaderVariantKey.hpp"
#include "Graphics/RenderQueuePBR.hpp"
#include "Graphics/LightProbeGrid.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include "Core/Config/EngineConfig.hpp"
#include <cstdint>
#include <string_view>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/shaders.h>
#include <gx2/texture.h>
#include <gx2/sampler.h>
#include <gx2r/buffer.h>
#include <gx2r/draw.h>
#else
struct GX2RBuffer;
#endif

namespace Neleo {

class MorphTargetMesh;
class DecalSystem;
struct ProjectedDecal;
class ClusteredLightCuller;

/**
 * @brief Modos de direccionamiento UV en hardware GX2 (CGP Cap. 5 / RTR4 Cap. 6).
 */
enum class TextureWrapMode : uint8_t {
    Wrap = 0,
    Clamp = 1,
    Mirror = 2
};

/**
 * @brief Modos de filtrado entre niveles de Mipmap en hardware GX2.
 */
enum class TextureMipFilterMode : uint8_t {
    None = 0,   // Fuerza Mip 0 (ideal para contrastar Bilinear sin mipmaps vs Trilinear)
    Point = 1,  // Seleccion discreta del nivel de mipmap mas cercano
    Linear = 2  // Interpolacion trilinear suave entre dos niveles de mipmap
};

/**
 * @brief ForwardRendererGX2: Subsistema de renderizado forward desacoplado para Nintendo Wii U (Latte GX2).
 * 
 * Centraliza y orquesta:
 * 1. Pipeline de Skydome / Bóveda celeste infinita (Z=W=1.0).
 * 2. Pipeline de Mallas Avanzadas con sombreado Half-Lambert, normales analíticas en pantalla y materiales.
 * 3. Pipeline de Animación Esquelética LBS por hardware (hasta 24 huesos).
 * 
 * Disciplina estricta:
 * - Cero alocaciones dinámicas a 60 FPS en BeginFrame/Render/EndFrame.
 * - Uniformes alineados a 256 bytes para la jerarquía de memoria de Latte GX2.
 * - Soporte de fallback determinista por si fallan los assets en disco.
 */
class ForwardRendererGX2 {
public:
    static ForwardRendererGX2& Instance() noexcept;

    // Inicializa todos los shaders, fetch shaders y samplers de silicio
    bool Initialize();

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] bool IsPBRShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrShaderLoaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsPBRLiteShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrVariants[static_cast<size_t>(PBRVariantIndex::DirOnly)].loaded &&
               m_pbrVariants[static_cast<size_t>(PBRVariantIndex::DirBump)].loaded &&
               m_pbrVariants[static_cast<size_t>(PBRVariantIndex::MultiLight)].loaded &&
               m_pbrVariants[static_cast<size_t>(PBRVariantIndex::MultiBump)].loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsPBRShadowShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrVariants[static_cast<size_t>(PBRVariantIndex::Shadow)].loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsPBRVariantsReady() const noexcept {
        return IsPBRLiteShaderLoaded() && IsPBRShadowShaderLoaded();
    }

    [[nodiscard]] bool IsWaterGlassShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_waterGlassShaderLoaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsHDRFogShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_hdrFogPipe.loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsNPRProcShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_nprProcPipe.loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsPBRSpecializedReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrPomPipe.loaded && m_pbrClearcoatPipe.loaded && m_pbrClothSssPipe.loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool IsPBRLightmapShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrLightmapPipe.loaded;
#else
        return m_initialized;
#endif
    }

    [[nodiscard]] bool HasAllPBRSamplerSlots() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrShaderLoaded && (m_pbrDiffuseSlot >= 0) && (m_pbrSkyboxSlot >= 0) && (m_pbrShadowSlot >= 0);
#else
        return m_initialized;
#endif
    }

    void SetShaderTime(float elapsedSec) noexcept { m_shaderTime = elapsedSec; }

    // Actualiza dinámicamente el modo de filtrado de textura en hardware GX2
    void SetTextureFilterMode(TextureFilterMode mode);

    // Actualiza dinámicamente el modo de direccionamiento UV (Wrap / Clamp / Mirror) en GX2
    void SetTextureWrapMode(TextureWrapMode mode);

    // Actualiza dinámicamente el modo de filtrado de mipmaps (None / Point / Linear) en GX2
    void SetTextureMipFilter(TextureMipFilterMode mode);

    // Restaura el sampler de mallas a la configuración global del motor (Wrap + EngineConfig)
    void ResetMeshSamplerDefaults();

    // [Fase 6 - Jason Gregory Cap. 10/11] Aplica presupuestos de silicio por Tier (anisotropía y luces activas)
    void ApplyTierBudget(const TierBudgetProfile& profile) noexcept;
    [[nodiscard]] QualityTier GetActiveQualityTier() const noexcept { return m_activeQualityTier; }
    [[nodiscard]] uint32_t GetEffectiveMaxAnisotropy() const noexcept { return m_tierMaxAnisotropy; }
    [[nodiscard]] uint32_t GetEffectiveMaxPointLights() const noexcept { return m_tierMaxPointLights; }

    // Libera recursos asignados en MemoryManager
    void Shutdown();

    // Comienza el pase de renderizado 3D configurando cámara y matrices de vista/proyección
    void BeginFrame(const Point3D& camPos, const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix);

    // Dibuja el domo hemisférico infinito en el fondo
    void RenderSkydome(StaticMesh& skydomeMesh, GX2Texture* skyTexture);

    // [RTR4 Ola 3 - Cap. 14.2] Parámetros del cielo atmosférico físico Rayleigh + Mie
    struct AtmosphericSkyParams {
        Point3D sunDir{0.42f, 0.52f, -0.74f};
        float turbidity{2.4f};
        float rayleighStrength{1.0f};
        float mieStrength{1.0f};
        float sunIntensity{10.0f};
        float exposure{1.05f};
    };

    // [RTR4 Ola 3 - Cap. 13.8] Parámetros de renderizado para Soft Particles contra Depth D32F
    struct SoftParticleRenderParams {
        Point3D tint{1.0f, 0.55f, 0.14f};
        float alpha{0.92f};
        float nearPlane{0.20f};
        float farPlane{120.0f};
        float softRange{0.85f};
        uint32_t viewportWidth{1280u};
        uint32_t viewportHeight{720u};
        bool additiveBlend{true};
        bool isSmoke{false};
        bool useSoftFade{true};
    };

    void RenderAtmosphericSky(StaticMesh& skydomeMesh, const AtmosphericSkyParams& params);
    [[nodiscard]] GX2Texture* PrepareSoftParticleDepth(GX2Texture* sceneDepthTex,
                                                       uint32_t width,
                                                       uint32_t height);
    void RenderSoftParticleQuad(const StaticMesh& quadMesh,
                                const Matrix4x4& modelMatrix,
                                const SoftParticleRenderParams& params,
                                GX2Texture* sceneDepthTex = nullptr,
                                GX2Texture* spriteTex = nullptr);
    [[nodiscard]] bool IsAtmosphericSkyReady() const noexcept;
    [[nodiscard]] bool IsSoftParticleReady() const noexcept;

    // [RTR4 Ola 4 - Cap. 4.5] Pipeline Morph Targets GPU (0..4 Blend Shapes)
    void RenderMorphTargetMesh(const MorphTargetMesh& mesh,
                               const Matrix4x4& modelMatrix,
                               const MaterialPropertyBlock& material);
    [[nodiscard]] bool IsMorphTargetReady() const noexcept;

    // [RTR4 Ola 4 - Cap. 20.2] Projected Box Decals contra profundidad de escena D32F
    void RenderProjectedDecal(const StaticMesh& unitCubeMesh,
                              const ProjectedDecal& decal,
                              GX2Texture* sceneDepthTex,
                              uint32_t viewportWidth = 1280u,
                              uint32_t viewportHeight = 720u);
    void RenderDecalSystem(const StaticMesh& unitCubeMesh,
                           const DecalSystem& decals,
                           GX2Texture* sceneDepthTex,
                           uint32_t viewportWidth = 1280u,
                           uint32_t viewportHeight = 720u);
    [[nodiscard]] bool IsDecalShaderReady() const noexcept;

    // [RTR4 Ola 5 - Cap. 19.7 & 20.4] Clustered Forward PBR (hasta 64 luces) y Proxy de Occlusion
    void SetClusteredLightCuller(const ClusteredLightCuller* culler) noexcept { m_activeClusteredCuller = culler; }
    [[nodiscard]] const ClusteredLightCuller* GetClusteredLightCuller() const noexcept { return m_activeClusteredCuller; }
    void RenderStaticMeshClustered(const StaticMesh& mesh,
                                   const Matrix4x4& modelMatrix,
                                   const MaterialPropertyBlock& material);
    [[nodiscard]] bool IsClusteredPBRReady() const noexcept;
    void RenderOcclusionProxyBox(const StaticMesh& unitCubeMesh, const Matrix4x4& modelMatrix);

    // Dibuja una malla estática con transformación, textura difusa, parámetros de material y normal mapping
    void RenderStaticMesh(const StaticMesh& mesh, 
                         const Matrix4x4& modelMatrix, 
                         GX2Texture* diffuseTexture,
                         GX2Texture* envCubeMap = nullptr,
                         float reflectionIntensity = 0.0f,
                         bool normalMapEnabled = true,
                         float bumpScale = 2.0f,
                         float ambientIntensity = 0.38f);

    // [OPT-13 / OPT-365] Dibuja una malla estatica consumiendo directamente un MaterialPropertyBlock UBO 256B
    void RenderStaticMeshWithMaterial(const StaticMesh& mesh,
                                      const Matrix4x4& modelMatrix,
                                      const MaterialPropertyBlock& material);

    // [Suite G2] Dibuja una malla estática con shader PBR Cook-Torrance (GGX) + Multi-Luz (Dir + 4 Point + 1 Spot) + TBN
    // shadingMode: 0=PBR Cook-Torrance, 1=Blinn-Phong, 2=Debug Normales Mundo, 3=Debug Roughness/Metallic
    void RenderStaticMeshPBR(const StaticMesh& mesh,
                             const Matrix4x4& modelMatrix,
                             const MaterialPropertyBlock& material,
                             uint32_t shadingMode = 0u);

    // [OPT-459] Encola un draw call PBR en la RenderQueue del motor (Zero-Alloc) para ordenamiento
    // automatico Front-to-Back (Opacos/Cutout -> Early-Z/HiZ) y Back-to-Front (Translucidos).
    void SubmitStaticMeshPBR(const StaticMesh& mesh,
                             const Matrix4x4& modelMatrix,
                             const MaterialPropertyBlock& material,
                             uint32_t shadingMode = 0u);

    // [OPT-459] Ordena y ejecuta todos los comandos encolados (invocado automaticamente en EndFrame(),
    // o manualmente antes de cambiar de Render Target en escenas multi-pass como G5 HDR).
    void FlushRenderQueue();

    // [OPT-460] Control y telemetria de Frustum Culling automatico en SubmitStaticMeshPBR
    void SetFrustumCullingEnabled(bool enabled) noexcept { m_frustumCullingEnabled = enabled; }
    [[nodiscard]] bool IsFrustumCullingEnabled() const noexcept { return m_frustumCullingEnabled; }
    [[nodiscard]] uint32_t GetFrustumCulledCount() const noexcept { return m_frustumCulledCount; }

    // [OPT-462] Control de Z-Prepass automatico sobre la cubeta Opaque en FlushRenderQueue()
    // Se resetea a false en BeginFrame() para ser opt-in limpio por escena/pase.
    void SetDepthPrePassEnabled(bool enabled) noexcept { m_depthPrePassEnabled = enabled; }
    [[nodiscard]] bool IsDepthPrePassEnabled() const noexcept { return m_depthPrePassEnabled; }
    [[nodiscard]] bool IsDepthPrePassShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_depthPreShaderLoaded && (m_depthPrePs != nullptr);
#else
        return m_initialized;
#endif
    }

    // [OPT-464] Control y telemetria de Auto-Batching / Instancing automatico en FlushRenderQueue()
    void SetAutoBatchingEnabled(bool enabled) noexcept { m_autoBatchingEnabled = enabled; }
    [[nodiscard]] bool IsAutoBatchingEnabled() const noexcept { return m_autoBatchingEnabled; }
    [[nodiscard]] uint32_t GetAutoBatchedDrawsCount() const noexcept { return m_autoBatchedDraws; }

    // [Suite G3] Configura estado de Shadow Mapping direccional para RenderStaticMeshPBR (se resetea a OFF en BeginFrame)
    // shadowMode: 0=OFF, 1=Hard (1-tap), 2=PCF 4-tap, 3=PCF 3x3, 4=Debug Shadow, 5=PCF Poisson IGN, 6=Debug CSM Cascadas
    void SetDirectionalShadowState(const Matrix4x4& lightVP,
                                   uint32_t shadowMode,
                                   float depthBias,
                                   float texelSize,
                                   float minLitFactor = 0.14f) noexcept;

    // [RTR4 Ola 2 - Cap. 7.4] Configura estado CSM de 2 cascadas en atlas horizontal
    void SetDirectionalCSMState(const Matrix4x4& lightVP0,
                                const Matrix4x4& lightVP1,
                                float splitDist,
                                uint32_t shadowMode,
                                float depthBias,
                                float texelSizeX,
                                float texelSizeY,
                                float minLitFactor = 0.14f) noexcept;

    // [OPT-482 / Fase 6] Light Probe SH L2 activo para irradiancia indirecta difusa en shaders PBR
    void SetActiveSHProbe(const SHProbeUniformBlock& block) noexcept;
    void ClearActiveSHProbe() noexcept;
    [[nodiscard]] bool HasActiveSHProbe() const noexcept { return m_activeShProbe.shC[3] > 0.001f; }
    [[nodiscard]] const SHProbeUniformBlock& GetActiveSHProbe() const noexcept { return m_activeShProbe; }

    // [OPT-20 / OPT-319] Hardware Geometry Instancing (Multi-Frame Ring Buffer + stream divisor=1)
    static constexpr uint32_t MAX_FRAMES_IN_FLIGHT     = 3;
    static constexpr uint32_t MAX_INSTANCES_PER_FRAME  = 1024;
    static constexpr uint32_t MAX_INSTANCES_PER_DRAW   = 256;
    static constexpr uint32_t INSTANCE_RING_CAPACITY   = MAX_FRAMES_IN_FLIGHT * MAX_INSTANCES_PER_FRAME;
    void RenderStaticMeshInstanced(const StaticMesh& mesh,
                                   const Matrix4x4* modelMatrices,
                                   uint32_t instanceCount,
                                   GX2Texture* diffuseTexture,
                                   GX2Texture* envCubeMap = nullptr,
                                   const MaterialPropertyBlock* material = nullptr,
                                   bool usePbrShading = false);

    // [OPT-343] Lote instanciado de mallas esqueléticas con enlace de pipeline único (zero redundant binds)
    void RenderSkinnedMeshInstanced(const StaticMesh& skinnedMesh,
                                    const Matrix4x4* modelMatrices,
                                    const Matrix4x4* const* bonePalettes,
                                    uint32_t boneCount,
                                    uint32_t instanceCount,
                                    GX2Texture* diffuseTexture,
                                    GX2Texture* envCubeMap = nullptr,
                                    float reflectionIntensity = 0.0f,
                                    bool clayMode = false);

    // [OPT-26 / OPT-134 / OPT-161 / OPT-261] Pase Hardware Early-Z Depth Pre-Pass (Color Writes OFF)
    void BeginDepthPrePass();
    void RenderDepthPrePassBuffers(GX2RBuffer& vbo,
                                   GX2RBuffer& ibo,
                                   uint32_t indexCount,
                                   uint32_t vertexStride,
                                   const Matrix4x4& modelMatrix,
                                   bool use32BitIndices = false);
    void EndDepthPrePass();

    [[nodiscard]] const Point3D& GetCameraPosition() const noexcept { return m_camPos; }
    [[nodiscard]] const Matrix4x4& GetViewMatrix() const noexcept { return m_viewMatrix; }
    [[nodiscard]] const Matrix4x4& GetViewProjMatrix() const noexcept { return m_vpMatrix; }

    // Dibuja un componente de malla ECS estático directamente desde sus buffers de hardware
    void RenderMeshBuffers(GX2RBuffer& vbo,
                          GX2RBuffer& ibo,
                          uint32_t indexCount,
                          uint32_t vertexStride,
                          const Matrix4x4& modelMatrix,
                          GX2Texture* diffuseTexture,
                          GX2Texture* envCubeMap = nullptr,
                          float reflectionIntensity = 0.0f,
                          bool normalMapEnabled = true,
                          float bumpScale = 2.0f,
                          float ambientIntensity = 0.38f,
                          bool use32BitIndices = false,
                          BlendMode blendMode = BlendMode::Opaque,
                          bool depthTest = true,
                          bool depthWrite = true,
                          uint8_t depthCompare = RHI_COMPARE_LEQUAL);

    // Dibuja una malla skinneda con LBS acelerado por hardware desde StaticMesh
    void RenderSkinnedMesh(const StaticMesh& skinnedMesh,
                          const Matrix4x4& modelMatrix,
                          const Matrix4x4* boneMatrices,
                          uint32_t boneCount,
                          GX2Texture* diffuseTexture,
                          GX2Texture* envCubeMap = nullptr,
                          float reflectionIntensity = 0.0f,
                          bool clayMode = false);

    // Dibuja una malla skinneda con LBS acelerado por hardware
    void RenderSkinnedMesh(GX2RBuffer& vbo, 
                          GX2RBuffer& ibo, 
                          uint32_t indexCount, 
                          uint32_t vertexStride,
                          const Matrix4x4& modelMatrix, 
                          const Matrix4x4* boneMatrices, 
                          uint32_t boneCount,
                          GX2Texture* diffuseTexture,
                          GX2Texture* envCubeMap = nullptr,
                          float reflectionIntensity = 0.0f,
                          bool clayMode = false,
                          bool use32BitIndices = false);

    // Concluye el frame 3D
    void EndFrame();

    // Métricas de telemetría por frame
    [[nodiscard]] uint32_t GetDrawCallsCount() const noexcept { return m_drawCallsCount; }
    [[nodiscard]] uint32_t GetTrianglesCount() const noexcept { return m_trianglesCount; }
    [[nodiscard]] uint32_t GetInstancedDrawCalls() const noexcept { return m_instancedDrawCalls; }
    [[nodiscard]] uint32_t GetInstancedCount() const noexcept { return m_instancedCount; }
    [[nodiscard]] bool HasBRDFLUT() const noexcept { return m_brdfLutCreated; }

private:
    ForwardRendererGX2() noexcept = default;
    ~ForwardRendererGX2() = default;

    ForwardRendererGX2(const ForwardRendererGX2&) = delete;
    ForwardRendererGX2& operator=(const ForwardRendererGX2&) = delete;
    ForwardRendererGX2(ForwardRendererGX2&&) = delete;
    ForwardRendererGX2& operator=(ForwardRendererGX2&&) = delete;

    bool InitSkyShader();
    bool InitMeshShader();
    bool InitSkinningShader();
    bool InitInstancedShader();
    bool InitDepthPrePassShader();
    bool InitPBRShader();
    void ApplyTextureFilterMode(TextureFilterMode mode);
#if defined(__WIIU__) || defined(__wiiu__)
    void BindMeshTextureAndSampler(const GX2Texture* tex, uint32_t slot) noexcept;
    void BindSkinnedPipeline(GX2Texture* diffuseTexture, float reflectionIntensity, bool clayMode);
#endif
    void ApplyMeshSamplerState();

    bool m_initialized{false};
    QualityTier m_activeQualityTier{PlatformCapabilities::GetNativeDefaultTier()};
    uint32_t m_tierMaxAnisotropy{PlatformCapabilities::GetProfile(PlatformCapabilities::GetNativeDefaultTier()).maxAnisotropy};
    uint32_t m_tierMaxPointLights{PlatformCapabilities::GetProfile(PlatformCapabilities::GetNativeDefaultTier()).maxActivePointLights};
    TextureFilterMode m_activeFilterMode{TextureFilterMode::Aniso4x};
    TextureWrapMode m_activeWrapMode{TextureWrapMode::Wrap};
    TextureMipFilterMode m_activeMipFilterMode{TextureMipFilterMode::Linear};

    // Matrices por cuadro
    Point3D m_camPos{0.0f, 0.0f, 0.0f};
    Matrix4x4 m_viewMatrix{};
    Matrix4x4 m_projMatrix{};
    Matrix4x4 m_vpMatrix{};

    // Estado de sombras direccionales para PBR (Suite G3 + CSM RTR4 Ola 2)
    Matrix4x4 m_shadowLightVP{Matrix4x4::Identity()};
    Matrix4x4 m_shadowLightVP1{Matrix4x4::Identity()};
    uint32_t m_shadowMode{0u};
    bool m_csmEnabled{false};
    float m_csmSplitDist{25.0f};
    float m_csmTexelSizeX{1.0f / 1024.0f};
    float m_csmTexelSizeY{1.0f / 512.0f};
    float m_shadowDepthBias{0.002f};
    float m_shadowTexelSize{1.0f / 1024.0f};
    float m_shadowMinLit{0.14f};
    float m_shaderTime{0.0f};

    // Telemetría
    uint32_t m_drawCallsCount{0};
    uint32_t m_trianglesCount{0};
    uint32_t m_instancedDrawCalls{0};
    uint32_t m_instancedCount{0};

    // Cola de renderizado Zero-Alloc compartida Wii U / PC [OPT-459] + Frustum Culling [OPT-460] + Z-Prepass [OPT-462] + Auto-Batch [OPT-464]
    RenderQueuePBR m_renderQueue{};
    ViewFrustum m_activeFrustum{};
    bool m_frustumCullingEnabled{true};
    bool m_depthPrePassEnabled{false};
    bool m_autoBatchingEnabled{true};
    uint32_t m_frustumCulledCount{0u};
    uint32_t m_autoBatchedDraws{0u};
    SHProbeUniformBlock m_activeShProbe{};
    const ClusteredLightCuller* m_activeClusteredCuller{nullptr};
    GX2Texture m_brdfLutTex{};
    bool m_brdfLutCreated{false};

#if defined(__WIIU__) || defined(__wiiu__)
    // 1. Pipeline Skydome
    GX2VertexShader* m_skyVs{nullptr};
    void* m_skyVsProgram{nullptr};
    GX2PixelShader* m_skyPs{nullptr};
    void* m_skyPsProgram{nullptr};
    GX2FetchShader m_skyFs{};
    void* m_skyFsProgram{nullptr};
    GX2Sampler m_skySampler{};
    bool m_skyShaderLoaded{false};

    // 2. Pipeline Mallas Avanzadas
    GX2VertexShader* m_meshVs{nullptr};
    void* m_meshVsProgram{nullptr};
    GX2PixelShader* m_meshPs{nullptr};
    void* m_meshPsProgram{nullptr};
    GX2FetchShader m_meshFs{};
    void* m_meshFsProgram{nullptr};
    GX2Sampler m_meshSampler{};
    GX2Sampler m_meshNoMipSampler{};
    bool m_meshShaderLoaded{false};

    // 3. Pipeline Animación Esquelética LBS
    GX2VertexShader* m_skelVs{nullptr};
    void* m_skelVsProgram{nullptr};
    GX2PixelShader* m_skelPs{nullptr};
    void* m_skelPsProgram{nullptr};
    GX2FetchShader m_skelFs{};
    void* m_skelFsProgram{nullptr};
    uint32_t m_skelMvpRegOffset{0u};
    uint32_t m_skelModelRegOffset{16u};
    uint32_t m_skelBonesRegOffset{32u};
    uint32_t m_skelDiffuseSlot{0u};
    bool m_skelShaderLoaded{false};

    // Sampler para CubeMaps ambientales
    GX2Sampler m_cubeSampler{};
    bool m_cubeSamplerCreated{false};

    // Textura neutra fallback (0,0,0,0) para activar vertex coloring en mallas sin textura difusa
    GX2Texture m_defaultNeutralTex{};
    bool m_defaultTexCreated{false};

    // Textura blanca 4x4 estatica (255,255,255,255) como fallback seguro para uLightmap
    GX2Texture m_defaultWhiteTex{};
    bool m_defaultWhiteTexCreated{false};

    // CubeMap neutro fallback 1x1 (6 caras) para garantizar slot 1 valido en shaders branchless
    GX2Texture m_defaultNeutralCubeMap{};
    bool m_defaultCubeCreated{false};

    // 4. [OPT-20 / OPT-319] Pipeline Hardware Geometry Instancing (Multi-Frame Ring Buffer, divisor=1)
    GX2VertexShader* m_instVs{nullptr};
    void* m_instVsProgram{nullptr};
    GX2PixelShader* m_instPs{nullptr};
    void* m_instPsProgram{nullptr};
    GX2FetchShader m_instFs{};
    void* m_instFsProgram{nullptr};
    GX2RBuffer m_instanceMatrixBuffer{};
    uint32_t m_instanceFrameSlice{0};
    uint32_t m_instanceWriteCursor{0};
    bool m_instanceBufferCreated{false};
    bool m_instShaderLoaded{false};

    // 5. [OPT-26 / OPT-161 / OPT-462] Pipeline Hardware Early-Z Depth Pre-Pass (Dummy PS seguro para Cemu + Latte)
    GX2VertexShader* m_depthPreVs{nullptr};
    void* m_depthPreVsProgram{nullptr};
    GX2PixelShader* m_depthPrePs{nullptr};
    void* m_depthPrePsProgram{nullptr};
    GX2FetchShader m_depthPreFs{};
    void* m_depthPreFsProgram{nullptr};
    bool m_depthPreShaderLoaded{false};
    bool m_inDepthPrePass{false};

    // 6. [Suite G2] Pipeline PBR Cook-Torrance (GGX) + Multi-Luz (Dir + 4 Point + 1 Spot) + TBN
    GX2VertexShader* m_pbrVs{nullptr};
    void* m_pbrVsProgram{nullptr};
    GX2PixelShader* m_pbrPs{nullptr};
    void* m_pbrPsProgram{nullptr};
    GX2FetchShader m_pbrFs{};
    void* m_pbrFsProgram{nullptr};
    int32_t m_pbrDiffuseSlot{0};
    int32_t m_pbrSkyboxSlot{-1};
    int32_t m_pbrShadowSlot{1};
    bool m_pbrShaderLoaded{false};

    // 7. [OPT-457] Tabla de Permutaciones PBR compiladas (DirOnly, DirBump, MultiLight, MultiBump, Shadow)
    struct PBRShaderPipeline {
        GX2VertexShader* vs{nullptr};
        void* vsProgram{nullptr};
        GX2PixelShader* ps{nullptr};
        void* psProgram{nullptr};
        GX2FetchShader fs{};
        void* fsProgram{nullptr};
        int32_t diffuseSlot{0};
        int32_t skyboxSlot{-1};
        int32_t shadowSlot{-1};
        int32_t brdfLutSlot{-1};
        int32_t lightmapSlot{-1};
        bool loaded{false};
    };
    bool InitPBRVariants();
    PBRShaderPipeline m_pbrVariants[static_cast<size_t>(PBRVariantIndex::Count)]{};

    // 8. [OPT-454] Pipeline Water/Glass/Skybox especializado (modos 4..6 — 24 floats uPsData[6], sin PBR/sombras/terreno)
    bool InitWaterGlassShader();
    GX2VertexShader* m_waterGlassVs{nullptr};
    void* m_waterGlassVsProgram{nullptr};
    GX2PixelShader* m_waterGlassPs{nullptr};
    void* m_waterGlassPsProgram{nullptr};
    GX2FetchShader m_waterGlassFs{};
    void* m_waterGlassFsProgram{nullptr};
    int32_t m_waterGlassDiffuseSlot{0};
    int32_t m_waterGlassSkyboxSlot{-1};
    bool m_waterGlassShaderLoaded{false};

    // 9. [OPT-458] Pipeline HDR Lineal + Niebla especializado (modo 7 — 56 floats uPsData[14], 7 PS_GPR)
    bool InitHDRFogShader();
    PBRShaderPipeline m_hdrFogPipe{};

    // 11. [OPT-467] Pipeline NPR Procedural especializado (modo 8 — 44 floats uPsData[11], 17 PS_GPR)
    bool InitNPRProcShader();
    PBRShaderPipeline m_nprProcPipe{};

    // 12. Variantes PBR Especializadas RTR4 (POM, Clearcoat, Cloth/SSS, BakedLightmap — 40 floats uPsData[10])
    bool InitPBRSpecializedShaders();
    PBRShaderPipeline m_pbrPomPipe{};
    PBRShaderPipeline m_pbrClearcoatPipe{};
    PBRShaderPipeline m_pbrClothSssPipe{};
    PBRShaderPipeline m_pbrLightmapPipe{};

    // 13. [RTR4 Ola 3] Cielo Atmosférico Rayleigh+Mie y Soft Particles
    bool InitAtmosphericAndParticleShaders();
    PBRShaderPipeline m_atmoSkyPipe{};
    PBRShaderPipeline m_softParticlePipe{};
    GX2Sampler m_depthPointSampler{};
    bool m_depthPointSamplerCreated{false};

    // 14. [RTR4 Ola 4 - Cap. 4.5] Pipeline Morph Targets GPU (stream 0 base + stream 1 deltas 96B)
    bool InitMorphTargetShader();
    PBRShaderPipeline m_morphPipe{};

    // 15. [RTR4 Ola 4 - Cap. 20.2] Pipeline Projected Box Decals
    bool InitDecalShader();
    PBRShaderPipeline m_decalPipe{};

    // 16. [RTR4 Ola 5 - Cap. 20.4] Pipeline Clustered Forward PBR (64x12 ClusterGrid + 64x2 LightData UNORM8, triple-buffering)
    static constexpr uint32_t CLUSTER_TEX_SLOTS = 3u;
    bool InitClusteredPBRShader();
    PBRShaderPipeline m_clusteredPipe{};
    GX2Texture m_clusterGridTex[CLUSTER_TEX_SLOTS]{};
    GX2Texture m_lightDataTex[CLUSTER_TEX_SLOTS]{};
    void* m_clusterGridTexData[CLUSTER_TEX_SLOTS]{nullptr, nullptr, nullptr};
    void* m_lightDataTexData[CLUSTER_TEX_SLOTS]{nullptr, nullptr, nullptr};
    uint32_t m_clusterTexSlot{0u};
    bool m_clusteredTexCreated{false};
    uint32_t m_uploadedClusterGen{0u};
    const ClusteredLightCuller* m_uploadedClusterPtr{nullptr};

    // 10. [OPT-464] Pipeline PBR Direccional Instanciado (paridad 1:1 Cook-Torrance GGX + ACES para Auto-Batching)
    bool InitPBRInstancedShader();
    GX2VertexShader* m_pbrInstVs{nullptr};
    void* m_pbrInstVsProgram{nullptr};
    GX2PixelShader* m_pbrInstPs{nullptr};
    void* m_pbrInstPsProgram{nullptr};
    int32_t m_pbrInstDiffuseSlot{0};
    int32_t m_pbrInstSkyboxSlot{-1};
    int32_t m_pbrInstBrdfLutSlot{-1};
    bool m_pbrInstShaderLoaded{false};

    enum class BoundShaderKind : uint8_t {
        None = 0,
        Sky,
        Mesh,
        PBRUber,
        PBRVariant,
        WaterGlass,
        HDRFog,
        NPRProc,
        PBRPom,
        PBRClearcoat,
        PBRClothSSS,
        PBRLightmap,
        AtmoSky,
        SoftParticle,
        MorphPBR,
        Decal,
        ClusteredPBR
    };
    BoundShaderKind m_boundShaderKind{BoundShaderKind::None};
    uint8_t m_boundPbrVariantIndex{0xFFu};
#endif
};

} // namespace Neleo
