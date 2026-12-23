#pragma once

/**
 * @file ForwardRendererGX2.hpp
 * @ingroup engine_graphics
 * @brief Renderizador 3D Forward PBR sobre GX2 (Wii U) y OpenGL 3.3 Core (Windows).
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include "Graphics/RHI/RHIPipelineState.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/ShaderVariantKey.hpp"
#include "Graphics/RenderQueuePBR.hpp"
#include "Graphics/ParticleBatchRenderer3D.hpp"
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
    Wrap = 0,  ///< Repite las coordenadas UV de forma periódica.
    Clamp = 1, ///< Sujeta las coordenadas UV al borde [0, 1].
    Mirror = 2 ///< Refleja las coordenadas UV en cada repetición.
};

/**
 * @brief Modos de filtrado entre niveles de Mipmap en hardware GX2.
 */
enum class TextureMipFilterMode : uint8_t {
    None = 0,   ///< Fuerza el nivel Mip 0 (ideal para contrastar bilinear sin mipmaps).
    Point = 1,  ///< Selección discreta del nivel de mipmap más cercano.
    Linear = 2  ///< Interpolación trilinear suave entre dos niveles de mipmap.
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
    /** @brief Obtiene la instancia singleton del renderizador forward. @return Referencia única a ForwardRendererGX2. */
    static ForwardRendererGX2& Instance() noexcept;

    /** @brief Inicializa todos los shaders, fetch shaders y samplers de hardware. @return true si la inicialización fue exitosa. */
    bool Initialize();

    /** @brief Indica si el renderizador está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

    /** @brief Indica si el shader PBR principal está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsPBRShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrShaderLoaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si las variantes PBR ligeras están cargadas. @return true si están listas. */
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

    /** @brief Indica si la variante PBR con sombras está cargada. @return true si está lista. */
    [[nodiscard]] bool IsPBRShadowShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrVariants[static_cast<size_t>(PBRVariantIndex::Shadow)].loaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si todas las variantes PBR están listas. @return true si están disponibles. */
    [[nodiscard]] bool IsPBRVariantsReady() const noexcept {
        return IsPBRLiteShaderLoaded() && IsPBRShadowShaderLoaded();
    }

    /** @brief Indica si el shader especializado de agua y vidrio está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsWaterGlassShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_waterGlassShaderLoaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si el shader de niebla HDR está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsHDRFogShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_hdrFogPipe.loaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si el shader NPR procedural está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsNPRProcShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_nprProcPipe.loaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si los shaders PBR especializados (POM, Clearcoat, ClothSSS) están listos. @return true si están disponibles. */
    [[nodiscard]] bool IsPBRSpecializedReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrPomPipe.loaded && m_pbrClearcoatPipe.loaded && m_pbrClothSssPipe.loaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si el shader PBR con lightmap horneado está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsPBRLightmapShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrLightmapPipe.loaded;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si todos los slots de samplers PBR fueron resueltos. @return true si están disponibles. */
    [[nodiscard]] bool HasAllPBRSamplerSlots() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_pbrShaderLoaded && (m_pbrDiffuseSlot >= 0) && (m_pbrSkyboxSlot >= 0) && (m_pbrShadowSlot >= 0);
#else
        return m_initialized;
#endif
    }

    /** @brief Actualiza el tiempo acumulado para shaders animados. @param elapsedSec Tiempo transcurrido en segundos. */
    void SetShaderTime(float elapsedSec) noexcept { m_shaderTime = elapsedSec; }

    /** @brief Activa o desactiva la salida HDR lineal sin tone-mapping interno para encadenar con PostProcessHDRGX2. @param enabled true para salida lineal sin clamp. */
    void SetLinearHDROutput(bool enabled) noexcept { m_linearHdrOutput = enabled; }
    /** @brief Indica si el renderizador emite radiancia lineal HDR sin ACES/gamma interno. @return true si el modo lineal HDR está activo. */
    [[nodiscard]] bool IsLinearHDROutput() const noexcept { return m_linearHdrOutput; }

    /** @brief Establece el factor global de humedad superficial para carreteras/terrenos PBR [0..1]. @param wetness Humedad normalizada. */
    void SetGlobalWetness(float wetness) noexcept {
        m_globalWetness = (wetness < 0.0f) ? 0.0f : ((wetness > 1.0f) ? 1.0f : wetness);
    }
    /** @brief Obtiene el factor global de humedad superficial actual. @return Humedad en [0..1]. */
    [[nodiscard]] float GetGlobalWetness() const noexcept { return m_globalWetness; }

    /** @brief Actualiza dinámicamente el modo de filtrado de textura en hardware GX2. @param mode Modo de filtrado. */
    void SetTextureFilterMode(TextureFilterMode mode);

    /** @brief Actualiza dinámicamente el modo de direccionamiento UV en hardware GX2. @param mode Modo de envoltura UV. */
    void SetTextureWrapMode(TextureWrapMode mode);

    /** @brief Actualiza dinámicamente el modo de filtrado de mipmaps en hardware GX2. @param mode Modo de filtrado de mipmap. */
    void SetTextureMipFilter(TextureMipFilterMode mode);

    /** @brief Restaura el sampler de mallas a la configuración global del motor. */
    void ResetMeshSamplerDefaults();

    /** @brief Aplica presupuestos de silicio por Tier (anisotropía y luces activas). @param profile Perfil de presupuesto. */
    void ApplyTierBudget(const TierBudgetProfile& profile) noexcept;
    /** @brief Obtiene el tier de calidad gráfico activo. @return Enumerador QualityTier. */
    [[nodiscard]] QualityTier GetActiveQualityTier() const noexcept { return m_activeQualityTier; }
    /** @brief Obtiene el nivel máximo de filtrado anisotrópico efectivo. @return Factor de anisotropía. */
    [[nodiscard]] uint32_t GetEffectiveMaxAnisotropy() const noexcept { return m_tierMaxAnisotropy; }
    /** @brief Obtiene el máximo de luces puntuales activas permitido por el tier. @return Número máximo de luces. */
    [[nodiscard]] uint32_t GetEffectiveMaxPointLights() const noexcept { return m_tierMaxPointLights; }

    /** @brief Libera todos los recursos gráficos asignados por el renderizador. */
    void Shutdown();

    /** @brief Inicia el pase de renderizado 3D configurando cámara y matrices de vista/proyección. @param camPos Posición de cámara. @param viewMatrix Matriz de vista. @param projMatrix Matriz de proyección. */
    void BeginFrame(const Point3D& camPos, const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix);

    /** @brief Dibuja el domo hemisférico infinito en el fondo. @param skydomeMesh Malla del domo. @param skyTexture Textura del cielo. */
    void RenderSkydome(StaticMesh& skydomeMesh, GX2Texture* skyTexture);

    /**
     * @brief Parámetros del cielo atmosférico físico Rayleigh + Mie.
     */
    struct AtmosphericSkyParams {
        Point3D sunDir{0.42f, 0.52f, -0.74f}; ///< Dirección hacia el sol en espacio mundo.
        float turbidity{2.4f};                 ///< Turbidez atmosférica.
        float rayleighStrength{1.0f};          ///< Intensidad de dispersión Rayleigh.
        float mieStrength{1.0f};               ///< Intensidad de dispersión Mie.
        float sunIntensity{10.0f};             ///< Intensidad del disco solar.
        float exposure{1.05f};                 ///< Exposición aplicada al cielo.
    };

    /**
     * @brief Parámetros de renderizado para Soft Particles contra profundidad D32F.
     */
    struct SoftParticleRenderParams {
        Point3D tint{1.0f, 0.55f, 0.14f};  ///< Color tinte RGB de la partícula.
        float alpha{0.92f};                ///< Opacidad base.
        float nearPlane{0.20f};            ///< Plano cercano de cámara en metros.
        float farPlane{120.0f};            ///< Plano lejano de cámara en metros.
        float softRange{0.85f};            ///< Rango de desvanecimiento suave en metros.
        uint32_t viewportWidth{1280u};     ///< Ancho del viewport en píxeles.
        uint32_t viewportHeight{720u};     ///< Alto del viewport en píxeles.
        bool additiveBlend{true};          ///< Usa mezcla aditiva en lugar de alfa estándar.
        bool isSmoke{false};               ///< Indica si la partícula representa humo.
        bool useSoftFade{true};            ///< Habilita atenuación suave por profundidad.
    };

    /** @brief Renderiza el cielo atmosférico físico Rayleigh + Mie. @param skydomeMesh Malla del domo. @param params Parámetros atmosféricos. */
    void RenderAtmosphericSky(StaticMesh& skydomeMesh, const AtmosphericSkyParams& params);
    /** @brief Prepara la textura de profundidad muestrable para Soft Particles. @param sceneDepthTex Textura de profundidad de escena. @param width Ancho. @param height Alto. @return Textura de profundidad lista. */
    [[nodiscard]] GX2Texture* PrepareSoftParticleDepth(GX2Texture* sceneDepthTex,
                                                       uint32_t width,
                                                       uint32_t height);
    /** @brief Renderiza un quad de partícula suave contra el buffer de profundidad. @param quadMesh Malla quad. @param modelMatrix Matriz modelo. @param params Parámetros de partícula. @param sceneDepthTex Profundidad de escena. @param spriteTex Textura sprite opcional. */
    void RenderSoftParticleQuad(const StaticMesh& quadMesh,
                                const Matrix4x4& modelMatrix,
                                const SoftParticleRenderParams& params,
                                GX2Texture* sceneDepthTex = nullptr,
                                GX2Texture* spriteTex = nullptr);
    /**
     * @brief Renderiza un lote de hasta 1024 partículas suaves o estelas estiradas en 1 draw call instanciado.
     * @param quadMesh Malla quad unitaria ([-0.5, 0.5] en XY).
     * @param instances Arreglo contiguo de descriptores de instancia (48 B c/u).
     * @param instanceCount Cantidad de partículas en el lote.
     * @param sceneDepthTex Textura de profundidad opcional para desvanecimiento suave.
     * @param blendMode Modo de mezcla (AlphaBlend o Additive).
     * @param nearPlane Plano cercano de cámara en metros.
     * @param farPlane Plano lejano de cámara en metros.
     */
    void RenderSoftParticleBatch(const StaticMesh& quadMesh,
                                 const Graphics::SoftParticleInstance* instances,
                                 uint32_t instanceCount,
                                 GX2Texture* sceneDepthTex = nullptr,
                                 BlendMode blendMode = BlendMode::AlphaBlend,
                                 float nearPlane = 0.25f,
                                 float farPlane = 1100.0f);
    /** @brief Indica si el shader de cielo atmosférico está listo. @return true si está listo. */
    [[nodiscard]] bool IsAtmosphericSkyReady() const noexcept;
    /** @brief Indica si el shader de partículas suaves está listo. @return true si está listo. */
    [[nodiscard]] bool IsSoftParticleReady() const noexcept;

    /** @brief Renderiza una malla con Morph Targets en GPU (0..4 blend shapes). @param mesh Malla con morph targets. @param modelMatrix Matriz modelo. @param material Material PBR. */
    void RenderMorphTargetMesh(const MorphTargetMesh& mesh,
                               const Matrix4x4& modelMatrix,
                               const MaterialPropertyBlock& material);
    /** @brief Indica si el shader de Morph Targets está listo. @return true si está listo. */
    [[nodiscard]] bool IsMorphTargetReady() const noexcept;

    /** @brief Renderiza un decal proyectado mediante caja OBB contra profundidad D32F. @param unitCubeMesh Cubo unitario. @param decal Datos del decal. @param sceneDepthTex Profundidad de escena. @param viewportWidth Ancho viewport. @param viewportHeight Alto viewport. */
    void RenderProjectedDecal(const StaticMesh& unitCubeMesh,
                              const ProjectedDecal& decal,
                              GX2Texture* sceneDepthTex,
                              uint32_t viewportWidth = 1280u,
                              uint32_t viewportHeight = 720u);
    /** @brief Renderiza todos los decals activos de un `DecalSystem`. @param unitCubeMesh Cubo unitario. @param decals Sistema de decals. @param sceneDepthTex Profundidad de escena. @param viewportWidth Ancho viewport. @param viewportHeight Alto viewport. */
    void RenderDecalSystem(const StaticMesh& unitCubeMesh,
                           const DecalSystem& decals,
                           GX2Texture* sceneDepthTex,
                           uint32_t viewportWidth = 1280u,
                           uint32_t viewportHeight = 720u);
    /** @brief Indica si el shader de decals proyectados está listo. @return true si está listo. */
    [[nodiscard]] bool IsDecalShaderReady() const noexcept;

    /** @brief Asigna el culler de luces Clustered Forward activo. @param culler Puntero al culler. */
    void SetClusteredLightCuller(const ClusteredLightCuller* culler) noexcept { m_activeClusteredCuller = culler; }
    /** @brief Obtiene el culler de luces Clustered Forward activo. @return Puntero constante al culler. */
    [[nodiscard]] const ClusteredLightCuller* GetClusteredLightCuller() const noexcept { return m_activeClusteredCuller; }
    /** @brief Renderiza una malla estática usando iluminación Clustered Forward (hasta 64 luces). @param mesh Malla estática. @param modelMatrix Matriz modelo. @param material Material PBR. */
    void RenderStaticMeshClustered(const StaticMesh& mesh,
                                   const Matrix4x4& modelMatrix,
                                   const MaterialPropertyBlock& material);
    /** @brief Indica si el pipeline Clustered Forward PBR está listo. @return true si está listo. */
    [[nodiscard]] bool IsClusteredPBRReady() const noexcept;
    /** @brief Emite una caja proxy para consultas de oclusión en GPU. @param unitCubeMesh Cubo unitario. @param modelMatrix Matriz modelo de la caja. */
    void RenderOcclusionProxyBox(const StaticMesh& unitCubeMesh, const Matrix4x4& modelMatrix);

    /** @brief Dibuja una malla estática con transformación, textura difusa y normal mapping. @param mesh Malla. @param modelMatrix Matriz modelo. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap entorno. @param reflectionIntensity Intensidad de reflexión. @param normalMapEnabled Habilita normal map. @param bumpScale Escala de relieve. @param ambientIntensity Luz ambiental. */
    void RenderStaticMesh(const StaticMesh& mesh, 
                         const Matrix4x4& modelMatrix, 
                         GX2Texture* diffuseTexture,
                         GX2Texture* envCubeMap = nullptr,
                         float reflectionIntensity = 0.0f,
                         bool normalMapEnabled = true,
                         float bumpScale = 2.0f,
                         float ambientIntensity = 0.38f);

    /** @brief Dibuja una malla estática consumiendo un `MaterialPropertyBlock` UBO de 256 B. @param mesh Malla estática. @param modelMatrix Matriz modelo. @param material Bloque de propiedades de material. */
    void RenderStaticMeshWithMaterial(const StaticMesh& mesh,
                                      const Matrix4x4& modelMatrix,
                                      const MaterialPropertyBlock& material);

    /**
     * @brief Dibuja una malla estática con shader PBR Cook-Torrance (GGX) + Multi-Luz + TBN.
     * @param mesh Malla estática.
     * @param modelMatrix Matriz modelo.
     * @param material Bloque de propiedades de material.
     * @param shadingMode Modo: 0=PBR Cook-Torrance, 1=Blinn-Phong, 2=Debug Normales, 3=Debug Roughness/Metallic.
     */
    void RenderStaticMeshPBR(const StaticMesh& mesh,
                             const Matrix4x4& modelMatrix,
                             const MaterialPropertyBlock& material,
                             uint32_t shadingMode = 0u);

    /**
     * @brief Encola un draw call PBR en la `RenderQueue` del motor para ordenamiento Front-to-Back / Back-to-Front.
     * @param mesh Malla estática.
     * @param modelMatrix Matriz modelo.
     * @param material Bloque de propiedades de material.
     * @param shadingMode Modo de sombreado.
     */
    void SubmitStaticMeshPBR(const StaticMesh& mesh,
                             const Matrix4x4& modelMatrix,
                             const MaterialPropertyBlock& material,
                             uint32_t shadingMode = 0u);

    /** @brief Ordena y ejecuta todos los comandos PBR encolados. */
    void FlushRenderQueue();

    /** @brief Habilita o deshabilita el Frustum Culling automático en `SubmitStaticMeshPBR`. @param enabled Estado. */
    void SetFrustumCullingEnabled(bool enabled) noexcept { m_frustumCullingEnabled = enabled; }
    /** @brief Indica si el Frustum Culling automático está habilitado. @return true si está activo. */
    [[nodiscard]] bool IsFrustumCullingEnabled() const noexcept { return m_frustumCullingEnabled; }
    /** @brief Obtiene el número de mallas descartadas por Frustum Culling en el cuadro. @return Cantidad descartada. */
    [[nodiscard]] uint32_t GetFrustumCulledCount() const noexcept { return m_frustumCulledCount; }

    /** @brief Habilita o deshabilita el Z-Prepass automático sobre la cubeta Opaque en `FlushRenderQueue()`. @param enabled Estado. */
    void SetDepthPrePassEnabled(bool enabled) noexcept { m_depthPrePassEnabled = enabled; }
    /** @brief Indica si el Z-Prepass automático está habilitado. @return true si está activo. */
    [[nodiscard]] bool IsDepthPrePassEnabled() const noexcept { return m_depthPrePassEnabled; }
    /** @brief Indica si el shader de Depth Pre-Pass está cargado. @return true si está disponible. */
    [[nodiscard]] bool IsDepthPrePassShaderLoaded() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_depthPreShaderLoaded && (m_depthPrePs != nullptr);
#else
        return m_initialized;
#endif
    }

    /** @brief Habilita o deshabilita el Auto-Batching / Instancing automático en `FlushRenderQueue()`. @param enabled Estado. */
    void SetAutoBatchingEnabled(bool enabled) noexcept { m_autoBatchingEnabled = enabled; }
    /** @brief Indica si el Auto-Batching automático está habilitado. @return true si está activo. */
    [[nodiscard]] bool IsAutoBatchingEnabled() const noexcept { return m_autoBatchingEnabled; }
    /** @brief Obtiene el número de draw calls agrupados por Auto-Batching en el cuadro. @return Cantidad de draws agrupados. */
    [[nodiscard]] uint32_t GetAutoBatchedDrawsCount() const noexcept { return m_autoBatchedDraws; }

    /**
     * @brief Configura el estado de Shadow Mapping direccional para `RenderStaticMeshPBR`.
     * @param lightVP Matriz View-Projection de la luz.
     * @param shadowMode Modo: 0=OFF, 1=Hard, 2=PCF 4-tap, 3=PCF 3x3, 4=Debug Shadow, 5=PCF Poisson IGN, 6=Debug CSM.
     * @param depthBias Sesgo de profundidad.
     * @param texelSize Tamaño de texel del shadow map.
     * @param minLitFactor Factor mínimo de iluminación en sombra.
     */
    void SetDirectionalShadowState(const Matrix4x4& lightVP,
                                   uint32_t shadowMode,
                                   float depthBias,
                                   float texelSize,
                                   float minLitFactor = 0.14f) noexcept;

    /**
     * @brief Configura el estado CSM de 2 cascadas en atlas horizontal.
     * @param lightVP0 Matriz LightVP de la cascada 0.
     * @param lightVP1 Matriz LightVP de la cascada 1.
     * @param splitDist Distancia de corte entre cascadas.
     * @param shadowMode Modo de filtrado de sombras.
     * @param depthBias Sesgo de profundidad.
     * @param texelSizeX Tamaño horizontal del texel en el atlas.
     * @param texelSizeY Tamaño vertical del texel en el atlas.
     * @param minLitFactor Factor mínimo de iluminación en sombra.
     */
    void SetDirectionalCSMState(const Matrix4x4& lightVP0,
                                const Matrix4x4& lightVP1,
                                float splitDist,
                                uint32_t shadowMode,
                                float depthBias,
                                float texelSizeX,
                                float texelSizeY,
                                float minLitFactor = 0.14f) noexcept;

    /** @brief Activa un bloque de sonda de luz SH L2 para irradiancia indirecta difusa. @param block Bloque SH L2 empaquetado. */
    void SetActiveSHProbe(const SHProbeUniformBlock& block) noexcept;
    /** @brief Desactiva la sonda de luz SH L2 activa. */
    void ClearActiveSHProbe() noexcept;
    /** @brief Indica si hay una sonda SH L2 activa con peso mayor a cero. @return true si está activa. */
    [[nodiscard]] bool HasActiveSHProbe() const noexcept { return m_activeShProbe.shC[3] > 0.001f; }
    /** @brief Obtiene el bloque uniforme SH L2 activo. @return Referencia constante a SHProbeUniformBlock. */
    [[nodiscard]] const SHProbeUniformBlock& GetActiveSHProbe() const noexcept { return m_activeShProbe; }

    static constexpr uint32_t MAX_FRAMES_IN_FLIGHT     = 3;    ///< Frames en vuelo en el ring buffer de instancias.
    static constexpr uint32_t MAX_INSTANCES_PER_FRAME  = 4096; ///< Máximo de instancias por frame.
    static constexpr uint32_t MAX_INSTANCES_PER_DRAW   = 512;  ///< Máximo de instancias por llamada de dibujo.
    static constexpr uint32_t INSTANCE_RING_CAPACITY   = MAX_FRAMES_IN_FLIGHT * MAX_INSTANCES_PER_FRAME; ///< Capacidad total del ring buffer de instancias.
    static constexpr uint32_t MAX_PARTICLE_BATCH       = 1024; ///< Máximo de partículas suaves por lote instanciado.

    /** @brief Renderiza múltiples instancias de una malla estática por hardware. @param mesh Malla. @param modelMatrices Arreglo de matrices. @param instanceCount Cantidad de instancias. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap opcional. @param material Material opcional. @param usePbrShading Usa sombreado PBR. */
    void RenderStaticMeshInstanced(const StaticMesh& mesh,
                                   const Matrix4x4* modelMatrices,
                                   uint32_t instanceCount,
                                   GX2Texture* diffuseTexture,
                                   GX2Texture* envCubeMap = nullptr,
                                   const MaterialPropertyBlock* material = nullptr,
                                   bool usePbrShading = false);

    /** @brief Renderiza un lote instanciado de mallas esqueléticas con enlace de pipeline único. @param skinnedMesh Malla esquelética. @param modelMatrices Matrices de modelo. @param bonePalettes Paletas de huesos por instancia. @param boneCount Huesos por instancia. @param instanceCount Cantidad de instancias. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap opcional. @param reflectionIntensity Intensidad de reflexión. @param clayMode Modo arcilla. */
    void RenderSkinnedMeshInstanced(const StaticMesh& skinnedMesh,
                                    const Matrix4x4* modelMatrices,
                                    const Matrix4x4* const* bonePalettes,
                                    uint32_t boneCount,
                                    uint32_t instanceCount,
                                    GX2Texture* diffuseTexture,
                                    GX2Texture* envCubeMap = nullptr,
                                    float reflectionIntensity = 0.0f,
                                    bool clayMode = false);

    /** @brief Inicia el pase hardware Early-Z Depth Pre-Pass con escritura de color deshabilitada. */
    void BeginDepthPrePass();
    /** @brief Dibuja buffers en el pase Depth Pre-Pass. @param vbo Vertex buffer. @param ibo Index buffer. @param indexCount Cantidad de índices. @param vertexStride Stride de vértice. @param modelMatrix Matriz modelo. @param use32BitIndices Índices de 32 bits. */
    void RenderDepthPrePassBuffers(GX2RBuffer& vbo,
                                   GX2RBuffer& ibo,
                                   uint32_t indexCount,
                                   uint32_t vertexStride,
                                   const Matrix4x4& modelMatrix,
                                   bool use32BitIndices = false);
    /** @brief Finaliza el pase Depth Pre-Pass y restaura la escritura de color. */
    void EndDepthPrePass();

    /** @brief Obtiene la posición de la cámara del frame actual. @return Referencia constante a Point3D. */
    [[nodiscard]] const Point3D& GetCameraPosition() const noexcept { return m_camPos; }
    /** @brief Obtiene la matriz de vista del frame actual. @return Referencia constante a Matrix4x4. */
    [[nodiscard]] const Matrix4x4& GetViewMatrix() const noexcept { return m_viewMatrix; }
    /** @brief Obtiene la matriz combinada View-Projection del frame actual. @return Referencia constante a Matrix4x4. */
    [[nodiscard]] const Matrix4x4& GetViewProjMatrix() const noexcept { return m_vpMatrix; }

    /** @brief Dibuja un componente de malla estático directamente desde sus buffers de hardware. @param vbo VBO. @param ibo IBO. @param indexCount Índices. @param vertexStride Stride. @param modelMatrix Matriz modelo. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap. @param reflectionIntensity Reflexión. @param normalMapEnabled Normal map. @param bumpScale Escala de relieve. @param ambientIntensity Luz ambiental. @param use32BitIndices Índices 32-bit. @param blendMode Mezcla alfa. @param depthTest Prueba de profundidad. @param depthWrite Escritura de profundidad. @param depthCompare Función de comparación. */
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

    /** @brief Dibuja una malla con skinning LBS acelerado por hardware desde `StaticMesh`. @param skinnedMesh Malla esquelética. @param modelMatrix Matriz modelo. @param boneMatrices Matrices de huesos. @param boneCount Cantidad de huesos. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap opcional. @param reflectionIntensity Intensidad de reflexión. @param clayMode Modo arcilla. */
    void RenderSkinnedMesh(const StaticMesh& skinnedMesh,
                          const Matrix4x4& modelMatrix,
                          const Matrix4x4* boneMatrices,
                          uint32_t boneCount,
                          GX2Texture* diffuseTexture,
                          GX2Texture* envCubeMap = nullptr,
                          float reflectionIntensity = 0.0f,
                          bool clayMode = false);

    /** @brief Dibuja una malla con skinning LBS acelerado por hardware desde buffers directos. @param vbo VBO. @param ibo IBO. @param indexCount Índices. @param vertexStride Stride. @param modelMatrix Matriz modelo. @param boneMatrices Matrices de huesos. @param boneCount Cantidad de huesos. @param diffuseTexture Textura difusa. @param envCubeMap Cubemap opcional. @param reflectionIntensity Intensidad de reflexión. @param clayMode Modo arcilla. @param use32BitIndices Índices 32-bit. */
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

    /** @brief Concluye el frame 3D y vacía la cola de renderizado si hay comandos pendientes. */
    void EndFrame();

    /** @brief Obtiene el número de draw calls emitidos en el frame actual. @return Cantidad de draw calls. */
    [[nodiscard]] uint32_t GetDrawCallsCount() const noexcept { return m_drawCallsCount; }
    /** @brief Obtiene el número de triángulos procesados en el frame actual. @return Cantidad de triángulos. */
    [[nodiscard]] uint32_t GetTrianglesCount() const noexcept { return m_trianglesCount; }
    /** @brief Obtiene el número de draw calls instanciados emitidos en el frame. @return Cantidad de draws instanciados. */
    [[nodiscard]] uint32_t GetInstancedDrawCalls() const noexcept { return m_instancedDrawCalls; }
    /** @brief Obtiene el número total de instancias dibujadas en el frame. @return Cantidad de instancias. */
    [[nodiscard]] uint32_t GetInstancedCount() const noexcept { return m_instancedCount; }
    /** @brief Indica si la textura BRDF LUT fue generada correctamente. @return true si está disponible. */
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
    bool m_linearHdrOutput{false};
    float m_globalWetness{0.0f};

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

    // 13. [RTR4 Ola 3] Cielo Atmosférico Rayleigh+Mie y Soft Particles (single + batched instancing)
    bool InitAtmosphericAndParticleShaders();
    PBRShaderPipeline m_atmoSkyPipe{};
    PBRShaderPipeline m_softParticlePipe{};
    PBRShaderPipeline m_softPartBatchPipe{};
    void* m_softParticleRingBuffer{nullptr};
    uint32_t m_softParticleFrameSlice{0u};
    uint32_t m_softParticleWriteCursor{0u};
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

    // 10b. [v1.1.0] Pipeline PBR Direccional Instanciado + CSM Shadows
    GX2VertexShader* m_pbrInstShadowVs{nullptr};
    void* m_pbrInstShadowVsProgram{nullptr};
    GX2PixelShader* m_pbrInstShadowPs{nullptr};
    void* m_pbrInstShadowPsProgram{nullptr};
    int32_t m_pbrInstShadowDiffuseSlot{0};
    int32_t m_pbrInstShadowSkyboxSlot{-1};
    int32_t m_pbrInstShadowBrdfLutSlot{-1};
    int32_t m_pbrInstShadowMapSlot{-1};
    bool m_pbrInstShadowLoaded{false};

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
        SoftParticleBatch,
        MorphPBR,
        Decal,
        ClusteredPBR
    };
    BoundShaderKind m_boundShaderKind{BoundShaderKind::None};
    uint8_t m_boundPbrVariantIndex{0xFFu};
#endif
};

} // namespace Neleo
