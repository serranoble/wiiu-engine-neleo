#pragma once

/**
 * @file ShadowMapRendererGX2.hpp
 * @ingroup engine_graphics
 * @brief Renderizador hardware de Shadow Map PCF 2x2 para AMD Latte GX2 y OpenGL.
 */

#include "Core/Config/PlatformTier.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/ShadowSystem.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/shaders.h>
#include <gx2/sampler.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo {

/**
 * @brief Renderizador hardware de Shadow Map PCF 2x2 para AMD Latte GX2.
 *
 * Administra:
 * - Superficie de profundidad dedicada (`D32_FLOAT`) con uso dual `DEPTH_BUFFER | TEXTURE`.
 * - Sampler hardware con comparación de profundidad PCF 2x2 (`GX2InitSamplerDepthCompare`).
 * - Shader depth-only compilado en CafeGLSL (`shadow_depth_gx2.gsh` + fallback ROM).
 * - Cero asignaciones dinámicas en el bucle de render a 60 FPS.
 */
class ShadowMapRendererGX2 {
public:
    static constexpr uint32_t DEFAULT_RESOLUTION = 1024; ///< Resolución por defecto del mapa de sombras.
    static constexpr uint32_t MAX_CSM_CASCADES = 2u;     ///< Máximo de cascadas CSM soportadas en el atlas.
    static constexpr uint32_t SHADOW_INST_RING_FRAMES = 3u;       ///< Frames en vuelo del ring buffer de instancias.
    static constexpr uint32_t SHADOW_INST_MAX_PER_FRAME = 2048u;  ///< Máximo de matrices por frame en el pase de sombra.
    static constexpr uint32_t SHADOW_INST_MAX_PER_DRAW = 512u;    ///< Máximo de instancias por draw call hardware.
    static constexpr uint32_t SHADOW_INST_RING_CAPACITY = SHADOW_INST_RING_FRAMES * SHADOW_INST_MAX_PER_FRAME; ///< Capacidad total del ring buffer.

    /**
     * @brief Obtiene la instancia singleton del renderizador de mapas de sombras.
     * @return Referencia única a ShadowMapRendererGX2.
     */
    static ShadowMapRendererGX2& Instance() noexcept;

    ShadowMapRendererGX2(const ShadowMapRendererGX2&) = delete;
    ShadowMapRendererGX2& operator=(const ShadowMapRendererGX2&) = delete;
    ShadowMapRendererGX2(ShadowMapRendererGX2&&) = delete;
    ShadowMapRendererGX2& operator=(ShadowMapRendererGX2&&) = delete;

    /**
     * @brief Inicializa un mapa de sombras simple con la resolución indicada.
     * @param resolution Resolución cuadrada en píxeles.
     * @return true si la inicialización fue exitosa; false en caso contrario.
     */
    bool Initialize(uint32_t resolution = DEFAULT_RESOLUTION);

    /**
     * @brief Inicializa un atlas horizontal de Cascaded Shadow Maps (CSM).
     * @param cascadeResolution Resolución de cada cascada en píxeles.
     * @param cascadeCount Número de cascadas en el atlas.
     * @return true si la inicialización fue exitosa; false en caso contrario.
     */
    bool InitializeCSM(uint32_t cascadeResolution = 512u, uint32_t cascadeCount = 2u);

    /**
     * @brief Inicializa el renderizador de sombras usando el perfil del `PlatformTier` activo.
     * @return true si la inicialización fue exitosa; false en caso contrario.
     */
    bool InitializeForActiveTier();

    /**
     * @brief Aplica un perfil de presupuesto de tier gráfico.
     * @param profile Perfil de presupuesto objetivo.
     * @param initializeIfNeeded Inicializa el renderizador si aún no está listo.
     * @return true si se aplicó correctamente.
     */
    bool ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded = false);

    /**
     * @brief Libera todos los buffers de profundidad, texturas y shaders de sombra.
     */
    void Shutdown();

    /** @brief Indica si el renderizador de sombras está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }

    /** @brief Indica si el shader de sombras para mallas con skinning está listo. @return true si está disponible. */
    [[nodiscard]] bool IsSkinnedShadowReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_initialized && m_skinShaderLoaded;
#else
        return m_initialized && (m_depthSkinProgram != 0u);
#endif
    }

    /** @brief Indica si el shader de sombras instanciado por hardware está listo. @return true si está disponible. */
    [[nodiscard]] bool IsInstancedShadowReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_initialized && m_instShaderLoaded;
#else
        return m_initialized && (m_depthInstProgram != 0u) && (m_instMatrixVbo != 0u);
#endif
    }

    /** @brief Obtiene la resolución base de cada mapa de sombras. @return Resolución en píxeles. */
    [[nodiscard]] uint32_t GetResolution() const noexcept { return m_resolution; }
    /** @brief Obtiene el ancho total del atlas de sombras. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_atlasWidth; }
    /** @brief Obtiene el alto total del atlas de sombras. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_atlasHeight; }
    /** @brief Indica si el buffer actual opera como atlas multi-cascada CSM. @return true si es atlas CSM. */
    [[nodiscard]] bool IsCSMAtlas() const noexcept { return m_isCsmAtlas; }
    /** @brief Obtiene el número de cascadas CSM activas. @return Cantidad de cascadas. */
    [[nodiscard]] uint32_t GetActiveCascadeCount() const noexcept { return m_activeCascadeCount; }
    /** @brief Obtiene la matriz Light View-Projection activa. @return Referencia constante a Matrix4x4. */
    [[nodiscard]] const Matrix4x4& GetLightViewProj() const noexcept { return m_lightViewProj; }

    /**
     * @brief Obtiene la matriz Light View-Projection de una cascada CSM específica.
     * @param index Índice de la cascada.
     * @return Referencia constante a Matrix4x4.
     */
    [[nodiscard]] const Matrix4x4& GetCascadeLightViewProj(uint32_t index) const noexcept {
        return m_cascadeLightVP[(index < MAX_CSM_CASCADES) ? index : 0u];
    }

    /**
     * @brief Obtiene la profundidad de corte lejana de una cascada CSM específica.
     * @param index Índice de la cascada.
     * @return Profundidad de corte lejana en metros.
     */
    [[nodiscard]] float GetCascadeSplitFar(uint32_t index) const noexcept {
        return m_cascadeSplitFar[(index < MAX_CSM_CASCADES) ? index : 0u];
    }

#if defined(__WIIU__) || defined(__wiiu__)
    /**
     * @brief Inicia el pase de profundidad hacia el Shadow Map (Null PS + color writes OFF + hardware slope bias).
     * @param lightViewProj Matriz View-Projection de la luz.
     * @param contextState Estado de contexto GX2 no nulo para restaurar tras GX2ClearDepthStencilEx.
     * @param cullFrontFaces true para descartar caras frontales y mitigar shadow acne.
     * @param depthBiasUnits Sesgo de profundidad constante.
     * @param depthBiasSlope Sesgo de profundidad proporcional a la pendiente.
     * @return true si el pase de sombras se inició correctamente.
     */
    bool BeginShadowPass(const Matrix4x4& lightViewProj, GX2ContextState* contextState,
                         bool cullFrontFaces = true,
                         float depthBiasUnits = 2.0f,
                         float depthBiasSlope = 1.5f);

    /**
     * @brief Inicia un pase multi-cascada CSM sobre un atlas horizontal D32F y selecciona la cascada 0.
     * @param cascades Arreglo de cascadas de sombra.
     * @param cascadeCount Número de cascadas activas.
     * @param contextState Estado de contexto GX2 no nulo.
     * @param cullFrontFaces true para descartar caras frontales.
     * @param depthBiasUnits Sesgo de profundidad constante.
     * @param depthBiasSlope Sesgo de profundidad proporcional a la pendiente.
     * @return true si el pase CSM se inició correctamente.
     */
    bool BeginShadowPassCSM(const ShadowCascade* cascades, uint32_t cascadeCount,
                            GX2ContextState* contextState,
                            bool cullFrontFaces = true,
                            float depthBiasUnits = 2.0f,
                            float depthBiasSlope = 1.5f);

    /**
     * @brief Selecciona la sub-región y matriz LightVP de la cascada indicada dentro del atlas CSM.
     * @param cascadeIndex Índice de la cascada a activar.
     */
    void SelectCascade(uint32_t cascadeIndex);

    /**
     * @brief Emite un caster estático hacia el mapa de sombras activo.
     * @param mesh Malla estática a renderizar.
     * @param modelMatrix Matriz de modelo a mundo.
     */
    void RenderCaster(const StaticMesh& mesh, const Matrix4x4& modelMatrix);

    /**
     * @brief Emite múltiples instancias de un caster estático con un solo enlace de buffers.
     * @param mesh Malla estática a proyectar en el shadow map.
     * @param modelMatrices Arreglo de matrices modelo.
     * @param instanceCount Número de instancias.
     */
    void RenderCasterInstanced(const StaticMesh& mesh,
                               const Matrix4x4* modelMatrices,
                               uint32_t instanceCount);

    /**
     * @brief Emite un caster animado con skinning por GPU hacia el mapa de sombras activo.
     * @param skinnedMesh Malla con atributos de huesos y pesos.
     * @param modelMatrix Matriz de modelo a mundo.
     * @param boneMatrices Arreglo de matrices de transformación de huesos.
     * @param boneCount Número de huesos en el arreglo.
     */
    void RenderSkinnedCaster(const StaticMesh& skinnedMesh,
                             const Matrix4x4& modelMatrix,
                             const Matrix4x4* boneMatrices,
                             uint32_t boneCount);

    /**
     * @brief Emite un caster directamente desde sus buffers GX2R.
     * @param vbo Buffer de vértices GX2R.
     * @param ibo Buffer de índices GX2R.
     * @param indexCount Cantidad de índices a dibujar.
     * @param vertexStride Tamaño de cada vértice en bytes.
     * @param modelMatrix Matriz de modelo a mundo.
     * @param use32BitIndices Indica si los índices son de 32 bits (true) o 16 bits (false).
     */
    void RenderCasterBuffers(GX2RBuffer& vbo, GX2RBuffer& ibo, uint32_t indexCount,
                             uint32_t vertexStride, const Matrix4x4& modelMatrix,
                             bool use32BitIndices = false);

    /**
     * @brief Finaliza el pase de sombra, invalida cache de textura y restaura targets principales.
     * @param contextState Estado de contexto principal a restaurar.
     * @param restoreColor Búfer de color principal a restaurar.
     * @param restoreDepth Búfer de profundidad principal a restaurar.
     * @param restoreWidth Ancho del viewport a restaurar en píxeles.
     * @param restoreHeight Alto del viewport a restaurar en píxeles.
     */
    void EndShadowPass(GX2ContextState* contextState,
                       GX2ColorBuffer* restoreColor,
                       GX2DepthBuffer* restoreDepth,
                       uint32_t restoreWidth = 1280,
                       uint32_t restoreHeight = 720);

    /**
     * @brief Enlaza la textura de profundidad y el sampler hardware PCF 2x2 al slot indicado.
     * @param texSlot Ranura de textura.
     * @param samplerSlot Ranura de sampler.
     */
    void BindShadowMap(uint32_t texSlot = 2, uint32_t samplerSlot = 2) const;

    /**
     * @brief Enlaza la textura de profundidad con muestreo puntual directo (sin DepthCompare) para PCF manual 3x3/5x5 y Debug.
     * @param texSlot Ranura de textura.
     * @param samplerSlot Ranura de sampler.
     */
    void BindShadowMapRaw(uint32_t texSlot = 2, uint32_t samplerSlot = 2) const;

    /** @brief Devuelve la textura de profundidad del mapa de sombras. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetShadowTexture() noexcept { return m_initialized ? &m_shadowTexture : nullptr; }
    /** @brief Devuelve el sampler hardware PCF del mapa de sombras. @return Puntero a GX2Sampler o nullptr. */
    [[nodiscard]] GX2Sampler* GetShadowSampler() noexcept { return m_initialized ? &m_shadowSampler : nullptr; }
    /** @brief Devuelve el búfer de profundidad nativo del mapa de sombras. @return Puntero a GX2DepthBuffer o nullptr. */
    [[nodiscard]] GX2DepthBuffer* GetShadowDepthBuffer() noexcept { return m_initialized ? &m_shadowDepthBuffer : nullptr; }
#else
    /**
     * @brief Inicia el pase de renderizado de sombras para una luz direccional única.
     * @param lightViewProj Matriz View-Projection de la luz.
     * @param contextState Estado de contexto gráfico activo.
     * @param cullFrontFaces true para descartar caras frontales y mitigar shadow acne.
     * @param depthBiasUnits Sesgo de profundidad constante.
     * @param depthBiasSlope Sesgo de profundidad proporcional a la pendiente.
     * @return true si el pase de sombras se inició correctamente.
     */
    bool BeginShadowPass(const Matrix4x4& lightViewProj, void* contextState,
                         bool cullFrontFaces = true,
                         float depthBiasUnits = 2.0f,
                         float depthBiasSlope = 1.5f);

    /**
     * @brief Inicia el pase de renderizado de sombras en cascada (CSM).
     * @param cascades Arreglo de cascadas de sombra.
     * @param cascadeCount Número de cascadas activas.
     * @param contextState Estado de contexto gráfico activo.
     * @param cullFrontFaces true para descartar caras frontales.
     * @param depthBiasUnits Sesgo de profundidad constante.
     * @param depthBiasSlope Sesgo de profundidad proporcional a la pendiente.
     * @return true si el pase CSM se inició correctamente.
     */
    bool BeginShadowPassCSM(const ShadowCascade* cascades, uint32_t cascadeCount,
                            void* contextState,
                            bool cullFrontFaces = true,
                            float depthBiasUnits = 2.0f,
                            float depthBiasSlope = 1.5f);

    /**
     * @brief Selecciona la cascada activa durante un pase CSM.
     * @param cascadeIndex Índice de la cascada a renderizar.
     */
    void SelectCascade(uint32_t cascadeIndex);

    /**
     * @brief Emite un caster estático hacia el mapa de sombras activo.
     * @param mesh Malla estática a renderizar.
     * @param modelMatrix Matriz de modelo a mundo.
     */
    void RenderCaster(const StaticMesh& mesh, const Matrix4x4& modelMatrix);

    /**
     * @brief Emite múltiples instancias de un caster estático con un solo enlace de buffers.
     * @param mesh Malla estática a proyectar en el shadow map.
     * @param modelMatrices Arreglo de matrices modelo.
     * @param instanceCount Número de instancias.
     */
    void RenderCasterInstanced(const StaticMesh& mesh,
                               const Matrix4x4* modelMatrices,
                               uint32_t instanceCount);

    /**
     * @brief Emite un caster animado con skinning por GPU hacia el mapa de sombras activo.
     * @param skinnedMesh Malla con atributos de huesos y pesos.
     * @param modelMatrix Matriz de modelo a mundo.
     * @param boneMatrices Arreglo de matrices de transformación de huesos.
     * @param boneCount Número de huesos en el arreglo.
     */
    void RenderSkinnedCaster(const StaticMesh& skinnedMesh,
                             const Matrix4x4& modelMatrix,
                             const Matrix4x4* boneMatrices,
                             uint32_t boneCount);

    /**
     * @brief Emite un caster directamente desde sus buffers GX2R.
     * @param vbo Buffer de vértices GX2R.
     * @param ibo Buffer de índices GX2R.
     * @param indexCount Cantidad de índices a dibujar.
     * @param vertexStride Tamaño de cada vértice en bytes.
     * @param modelMatrix Matriz de modelo a mundo.
     * @param use32BitIndices Indica si los índices son de 32 bits (true) o 16 bits (false).
     */
    void RenderCasterBuffers(GX2RBuffer& vbo, GX2RBuffer& ibo, uint32_t indexCount,
                             uint32_t vertexStride, const Matrix4x4& modelMatrix,
                             bool use32BitIndices = false);

    /**
     * @brief Finaliza el pase de sombras y restaura el framebuffer y contexto previos.
     * @param contextState Estado de contexto a restaurar.
     * @param restoreColor Buffer de color a restaurar.
     * @param restoreDepth Buffer de profundidad a restaurar.
     * @param restoreWidth Ancho del viewport a restaurar en píxeles.
     * @param restoreHeight Alto del viewport a restaurar en píxeles.
     */
    void EndShadowPass(void* contextState,
                       void* restoreColor,
                       void* restoreDepth,
                       uint32_t restoreWidth = 1280,
                       uint32_t restoreHeight = 720);

    /**
     * @brief Enlaza el mapa de sombras con comparación de profundidad por hardware.
     * @param texSlot Ranura de textura.
     * @param samplerSlot Ranura de sampler.
     */
    void BindShadowMap(uint32_t texSlot = 2, uint32_t samplerSlot = 2) const;

    /**
     * @brief Enlaza el mapa de sombras con muestreo puntual directo (sin DepthCompare).
     * @param texSlot Ranura de textura.
     * @param samplerSlot Ranura de sampler.
     */
    void BindShadowMapRaw(uint32_t texSlot = 2, uint32_t samplerSlot = 2) const;

    /** @brief Devuelve la textura de profundidad del mapa de sombras. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetShadowTexture() noexcept { return m_initialized ? &m_shadowTexture : nullptr; }
#endif

private:
    ShadowMapRendererGX2() noexcept = default;
    ~ShadowMapRendererGX2() = default; // Teardown explicito en Engine::Shutdown() (evita Static Destruction Order Fiasco)

    bool InitializeSurface(uint32_t width, uint32_t height);
    bool InitDepthShader();
    bool InitDepthInstShader();
    bool InitDepthSkinShader();

    enum class BoundShadowShader : uint8_t {
        DepthStatic = 0,
        DepthInst = 1,
        DepthSkin = 2
    };

    bool m_initialized{false};
    BoundShadowShader m_boundShader{BoundShadowShader::DepthStatic};
    uint32_t m_instFrameSlice{0u};
    uint32_t m_instWriteCursor{0u};
    uint32_t m_resolution{DEFAULT_RESOLUTION};
    uint32_t m_atlasWidth{DEFAULT_RESOLUTION};
    uint32_t m_atlasHeight{DEFAULT_RESOLUTION};
    bool m_isCsmAtlas{false};
    uint32_t m_activeCascadeCount{1u};
    uint64_t m_shadowPassStartTicks{0u};
    Matrix4x4 m_lightViewProj{};
    Matrix4x4 m_cascadeLightVP[MAX_CSM_CASCADES]{Matrix4x4::Identity(), Matrix4x4::Identity()};
    float m_cascadeSplitFar[MAX_CSM_CASCADES]{25.0f, 100.0f};

#if defined(__WIIU__) || defined(__wiiu__)
    GX2DepthBuffer m_shadowDepthBuffer{};
    GX2Texture m_shadowTexture{};
    GX2Sampler m_shadowSampler{};
    GX2Sampler m_rawDepthSampler{};
    GX2ContextState* m_shadowContextState{nullptr};
    bool m_surfaceCreated{false};

    GX2VertexShader* m_depthVs{nullptr};
    void* m_depthVsProgram{nullptr};
    GX2PixelShader* m_depthPs{nullptr};
    void* m_depthPsProgram{nullptr};
    GX2FetchShader m_depthFs{};
    void* m_depthFsProgram{nullptr};
    bool m_shaderLoaded{false};

    GX2VertexShader* m_depthInstVs{nullptr};
    void* m_depthInstVsProgram{nullptr};
    GX2PixelShader* m_depthInstPs{nullptr};
    void* m_depthInstPsProgram{nullptr};
    GX2FetchShader m_depthInstFs{};
    void* m_depthInstFsProgram{nullptr};
    GX2RBuffer m_instMatrixBuffer{};
    uint32_t m_depthInstVpReg{0u};
    bool m_instBufferCreated{false};
    bool m_instShaderLoaded{false};

    GX2VertexShader* m_depthSkinVs{nullptr};
    void* m_depthSkinVsProgram{nullptr};
    GX2PixelShader* m_depthSkinPs{nullptr};
    void* m_depthSkinPsProgram{nullptr};
    GX2FetchShader m_depthSkinFs{};
    void* m_depthSkinFsProgram{nullptr};
    uint32_t m_depthSkinMvpReg{0u};
    uint32_t m_depthSkinBonesReg{16u};
    bool m_skinShaderLoaded{false};
#else
    GX2Texture m_shadowTexture{};
    uint32_t m_shadowFbo{0u};
    uint32_t m_depthProgram{0u};
    uint32_t m_depthInstProgram{0u};
    uint32_t m_depthSkinProgram{0u};
    uint32_t m_shadowVao{0u};
    uint32_t m_shadowInstVao{0u};
    uint32_t m_shadowSkinVao{0u};
    uint32_t m_instMatrixVbo{0u};
    int32_t m_mvpLoc{-1};
    int32_t m_instVpLoc{-1};
    int32_t m_skinMvpLoc{-1};
    int32_t m_skinBonesLoc{-1};
    int32_t m_savedViewport[4]{0, 0, 1280, 720};
    bool m_hasSavedViewport{false};
    bool m_inShadowPass{false};
#endif
};

} // namespace Neleo
