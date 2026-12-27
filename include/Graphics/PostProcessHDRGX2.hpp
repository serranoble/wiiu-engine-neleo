#pragma once

/**
 * @file PostProcessHDRGX2.hpp
 * @ingroup engine_graphics
 * @brief Pipeline de post-procesado HDR (Bloom, Tone Mapping, SSAO y efectos cinemáticos).
 */

#include "Core/Config/PlatformTier.hpp"
#include "Graphics/CinematicPostPassGX2.hpp"
#include "Graphics/Math3D.hpp"
#include "Graphics/RHI/RenderTargetGX2.hpp"
#include "Graphics/SSAOPassGX2.hpp"
#include <array>
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/surface.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo::Graphics {

/** @brief Operador de Tone Mapping HDR a LDR. */
enum class ToneMapOperator : uint8_t {
    NoneClamp = 0u, ///< Sin tone mapping (clamp directo).
    Reinhard  = 1u, ///< Operador clásico de Reinhard.
    ACES      = 2u  ///< Curva fílmica ACES.
};

/** @brief Parámetros configurables del pipeline de post-procesado HDR, SSAO y efectos cinemáticos. */
struct PostProcessHDRSettings {
    ToneMapOperator toneMap{ToneMapOperator::ACES}; ///< Operador de tone mapping activo.
    float exposure{1.05f}; ///< Exposición HDR.
    float bloomThreshold{1.05f}; ///< Umbral de luminancia para bloom.
    float bloomIntensity{0.85f}; ///< Intensidad del bloom compuesto.
    float vignetteStrength{0.35f}; ///< Intensidad de viñeta en bordes.
    bool bloomEnabled{true}; ///< Habilita el pase de bloom Dual-Kawase.
    bool gammaEnabled{true}; ///< Habilita corrección gamma sRGB.
    bool fxaaEnabled{false}; ///< Habilita antialiasing FXAA 3.11.
    bool lutEnabled{false}; ///< Habilita Color Grading mediante LUT 3D.
    float lutStrength{0.0f}; ///< Mezcla de la LUT 3D [0, 1].
    ColorLUTPreset lutPreset{ColorLUTPreset::Neutral}; ///< Preset de LUT 3D seleccionado.
    bool ssaoEnabled{false}; ///< Habilita oclusión ambiental SSAO.
    bool ssaoDebugView{false}; ///< Muestra el buffer SSAO sin componer.
    float ssaoIntensity{1.0f}; ///< Intensidad de SSAO.
    float ssaoRadius{0.55f}; ///< Radio de muestreo SSAO en metros.
    bool karisBloom{true}; ///< Aplica filtro anti-firefly de Karis en el primer downsample.
    bool dofEnabled{false}; ///< Habilita Depth of Field.
    float dofFocusDist{8.0f}; ///< Distancia focal en metros.
    float dofFocusRange{6.0f}; ///< Rango de nitidez alrededor del foco.
    float dofMaxBlur{1.5f}; ///< Desenfoque máximo de DoF.
    bool motionBlurEnabled{false}; ///< Habilita Camera Motion Blur.
    float motionBlurStrength{0.65f}; ///< Intensidad de Motion Blur.
    Matrix4x4 invViewProj{}; ///< Matriz inversa View-Projection del cuadro actual.
    Matrix4x4 prevViewProj{}; ///< Matriz View-Projection del cuadro anterior.
    bool hasPrevViewProj{false}; ///< Indica si `prevViewProj` es válida.
    bool godRaysEnabled{false}; ///< Habilita Screen-Space God Rays.
    float sunScreenX{0.5f}; ///< Coordenada X del sol en pantalla [0, 1].
    float sunScreenY{0.35f}; ///< Coordenada Y del sol en pantalla [0, 1].
    float godRaysDensity{0.85f}; ///< Densidad de rayos crepusculares.
    float godRaysIntensity{0.55f}; ///< Intensidad de rayos crepusculares.
    bool sunInFront{true}; ///< Indica si el sol está frente a la cámara.
    bool sobelOutlineEnabled{false}; ///< Habilita contornos Sobel NPR.
    float sobelStrength{0.85f}; ///< Intensidad de contornos Sobel.
    float sobelDepthThreshold{0.18f}; ///< Umbral de profundidad para bordes Sobel.
    float cameraNear{0.20f}; ///< Plano cercano de cámara.
    float cameraFar{120.0f}; ///< Plano lejano de cámara.
    float cameraFovYRad{1.04719755f}; ///< FOV vertical de cámara en radianes.
    bool atmosphericFogEnabled{false}; ///< Habilita niebla atmosférica y de altura por profundidad.
    Point3D fogColor{0.58f, 0.70f, 0.86f}; ///< Color base RGB lineal de la niebla.
    Point3D fogSunColor{1.00f, 0.76f, 0.46f}; ///< Tinte solar Mie RGB lineal.
    Point3D fogSunDir{0.0f, 0.35f, 0.93f}; ///< Dirección unitaria hacia el sol.
    Point3D fogCamPos{0.0f, 0.0f, 0.0f}; ///< Posición de la cámara en espacio mundo.
    float fogDensity{0.0038f}; ///< Densidad exponencial de niebla por distancia.
    float fogStartDist{20.0f}; ///< Distancia inicial de la niebla en metros.
    float fogBaseHeight{0.0f}; ///< Cota Y base de la niebla.
    float fogHeightFalloff{0.035f}; ///< Caída exponencial de densidad con la altura Y.
    float fogSunScatter{0.45f}; ///< Intensidad del halo solar Mie.
    float fogMaxOpacity{0.92f}; ///< Opacidad máxima de niebla [0..1].
    float aerialExtinction{0.0f}; ///< Extinción de perspectiva aérea independiente (>0 activa modo separado).
    float aerialStartDist{60.0f}; ///< Distancia inicial de la perspectiva aérea en metros.
    float aerialScaleHeight{1200.0f}; ///< Altura de escala atmosférica en metros (~1200 m).
    float mistDensity{0.0f}; ///< Densidad de niebla baja de valle independiente.
    float mistBaseHeight{0.0f}; ///< Cota Y base de la niebla de valle.
    float mistFalloff{0.08f}; ///< Caída vertical exponencial de la niebla de valle.
    bool ssrEnabled{false}; ///< Habilita Screen-Space Reflections a media resolución cuando esté soportado.
    float ssrIntensity{0.0f}; ///< Intensidad de mezcla de reflexiones SSR [0..1].
};

/**
 * @brief Pipeline reutilizable de Post-Procesado HDR + Bloom Multipase para AMD Latte GX2.
 *
 * Encadena:
 * 1. Escena HDR en RenderTargetGX2 (1280x720 RGBA16_Float + Depth D32F).
 * 2. Bright-Pass HDR (320x180 RGBA16_Float).
 * 3. Blur Gaussiano separable 9-tap H -> V (320x180 RGBA16_Float).
 * 4. Composite final en framebuffer TV (Tone Mapping ACES/Reinhard/OFF + Exposición + Vignette + sRGB Gamma).
 */
class PostProcessHDRGX2 {
public:
    /** @brief Constructor por defecto. */
    PostProcessHDRGX2() noexcept = default;
    /** @brief Destructor que libera los recursos gráficos del pipeline HDR. */
    ~PostProcessHDRGX2() { Shutdown(); }

    PostProcessHDRGX2(const PostProcessHDRGX2&) = delete;
    PostProcessHDRGX2& operator=(const PostProcessHDRGX2&) = delete;
    PostProcessHDRGX2(PostProcessHDRGX2&&) = delete;
    PostProcessHDRGX2& operator=(PostProcessHDRGX2&&) = delete;

    /**
     * @brief Inicializa los render targets HDR, Bloom, LDR, SSAO, Cinemático y LUTs.
     * @param width Ancho del render target HDR en píxeles.
     * @param height Alto del render target HDR en píxeles.
     * @param hdrColorFormat Formato del buffer de color HDR (RGBA16_Float o R11G11B10_Float).
     * @return `true` si todos los recursos se crearon correctamente.
     */
    [[nodiscard]] bool Initialize(uint32_t width = 1280u,
                                  uint32_t height = 720u,
                                  RenderTargetFormat hdrColorFormat = RenderTargetFormat::RGBA16_Float);

    /**
     * @brief Inicializa el pipeline usando el perfil del `PlatformTier` activo.
     * @return `true` si el pipeline se inicializo correctamente.
     */
    [[nodiscard]] bool InitializeForActiveTier();

    /**
     * @brief Aplica un perfil de presupuesto de tier gráfico.
     * @param profile Perfil de presupuesto objetivo.
     * @param initializeIfNeeded Inicializa el pipeline si aún no está listo.
     * @return `true` si se aplicó correctamente.
     */
    [[nodiscard]] bool ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded = false);

    /** @brief Libera todos los render targets, shaders y texturas del pipeline HDR. */
    void Shutdown();

    /** @name Consultas de estado y acceso a Render Targets
     *  @{ */
    /** @brief Indica si el pipeline HDR está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }
    /** @brief Indica si se resolvieron todos los slots de samplers de los shaders. @return true si están disponibles. */
    [[nodiscard]] bool HasAllSamplerSlots() const noexcept { return m_initialized && m_hasReflectedSamplers; }
    /** @brief Indica si el pase de antialiasing FXAA está listo. @return true si está listo. */
    [[nodiscard]] bool IsFXAAReady() const noexcept { return m_initialized && m_ldrRT.IsReady() && m_fxaaReady; }
    /** @brief Indica si el pase SSAO está listo para ejecutarse. @return true si está listo. */
    [[nodiscard]] bool IsSSAOReady() const noexcept { return m_initialized && m_ssaoPass.IsReady() && m_hdrRT.HasSampleableDepth(); }
    /** @brief Indica si el pase cinemático está listo para ejecutarse. @return true si está listo. */
    [[nodiscard]] bool IsCinematicPassReady() const noexcept { return m_initialized && m_cinematicPass.IsReady() && m_hdrRT.HasSampleableDepth(); }
    /** @brief Indica si las texturas LUT 3D fueron cargadas correctamente. @return true si están listas. */
    [[nodiscard]] bool HasColorLUTs() const noexcept { return m_initialized && m_lutReady; }
    /** @brief Obtiene el ancho del render target HDR en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_width; }
    /** @brief Obtiene el alto del render target HDR en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }
    /** @brief Obtiene el formato de color del render target HDR actual. @return Formato RenderTargetFormat. */
    [[nodiscard]] RenderTargetFormat GetHDRColorFormat() const noexcept { return m_hdrColorFormat; }
    /** @brief Obtiene referencia mutable al render target HDR principal. @return Referencia a RenderTargetGX2. */
    [[nodiscard]] RenderTargetGX2& GetHDRRenderTarget() noexcept { return m_hdrRT; }
    /** @brief Obtiene referencia constante al render target HDR principal. @return Referencia constante a RenderTargetGX2. */
    [[nodiscard]] const RenderTargetGX2& GetHDRRenderTarget() const noexcept { return m_hdrRT; }
    /** @brief Obtiene el primer render target auxiliar de bloom. @return Referencia constante a RenderTargetGX2. */
    [[nodiscard]] const RenderTargetGX2& GetBloomPingRenderTarget() const noexcept { return m_bloomPingRT; }
    /** @brief Obtiene el segundo render target auxiliar de bloom. @return Referencia constante a RenderTargetGX2. */
    [[nodiscard]] const RenderTargetGX2& GetBloomPongRenderTarget() const noexcept { return m_bloomPongRT; }
    /** @brief Obtiene el render target LDR intermedio previo a FXAA. @return Referencia constante a RenderTargetGX2. */
    [[nodiscard]] const RenderTargetGX2& GetLDRRenderTarget() const noexcept { return m_ldrRT; }
    /** @brief Obtiene el pase SSAO interno. @return Referencia constante a SSAOPassGX2. */
    [[nodiscard]] const SSAOPassGX2& GetSSAOPass() const noexcept { return m_ssaoPass; }
    /** @brief Obtiene el pase cinemático interno. @return Referencia constante a CinematicPostPassGX2. */
    [[nodiscard]] const CinematicPostPassGX2& GetCinematicPostPass() const noexcept { return m_cinematicPass; }
    /** @} */

#if defined(__WIIU__) || defined(__wiiu__)
    /**
     * @brief Inicia el pase de escena HDR limpiando color HDR y profundidad D32F.
     * @param clearR Componente rojo del color de limpieza.
     * @param clearG Componente verde del color de limpieza.
     * @param clearB Componente azul del color de limpieza.
     * @param clearA Componente alfa del color de limpieza.
     * @return `true` si el pase HDR se inicio correctamente.
     */
    [[nodiscard]] bool BeginHDRScenePass(float clearR = 0.02f,
                                         float clearG = 0.03f,
                                         float clearB = 0.05f,
                                         float clearA = 1.0f);

    /**
     * @brief Ejecuta SSAO, Bloom, Tone Mapping ACES, LUT 3D, efectos cinemáticos y FXAA hacia el framebuffer de salida.
     * @param settings Configuracion de efectos de posproceso HDR.
     * @param restoreContext Contexto grafico a restaurar tras la composicion.
     * @param restoreColor Buffer de color de salida a restaurar.
     * @param restoreDepth Buffer de profundidad de salida a restaurar.
     * @param restoreWidth Ancho en pixeles del viewport a restaurar.
     * @param restoreHeight Alto en pixeles del viewport a restaurar.
     */
    void EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                   GX2ContextState* restoreContext,
                                   GX2ColorBuffer* restoreColor,
                                   GX2DepthBuffer* restoreDepth,
                                   uint32_t restoreWidth = 1280u,
                                   uint32_t restoreHeight = 720u);
#else
    /**
     * @brief Inicia el pase de escena HDR limpiando color HDR y profundidad D32F.
     * @param clearR Componente rojo del color de limpieza.
     * @param clearG Componente verde del color de limpieza.
     * @param clearB Componente azul del color de limpieza.
     * @param clearA Componente alfa del color de limpieza.
     * @return `true` si el pase HDR se inicio correctamente.
     */
    [[nodiscard]] bool BeginHDRScenePass(float clearR = 0.02f,
                                         float clearG = 0.03f,
                                         float clearB = 0.05f,
                                         float clearA = 1.0f);

    /**
     * @brief Ejecuta SSAO, Bloom, Tone Mapping ACES, LUT 3D, efectos cinemáticos y FXAA hacia el framebuffer de salida.
     * @param settings Configuracion de efectos de posproceso HDR.
     * @param restoreContext Contexto grafico a restaurar tras la composicion.
     * @param restoreColor Buffer de color de salida a restaurar.
     * @param restoreDepth Buffer de profundidad de salida a restaurar.
     * @param restoreWidth Ancho en pixeles del viewport a restaurar.
     * @param restoreHeight Alto en pixeles del viewport a restaurar.
     */
    void EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                   void* restoreContext,
                                   void* restoreColor,
                                   void* restoreDepth,
                                   uint32_t restoreWidth = 1280u,
                                   uint32_t restoreHeight = 720u);
#endif

private:
    bool InitShaderAndQuad();
    bool InitColorLUTs();
#if defined(__WIIU__) || defined(__wiiu__)
    void DrawFullscreenPass(const float postData[16],
                            GX2Texture* sceneTex,
                            GX2Texture* bloomTex,
                            GX2Texture* ssaoTex = nullptr,
                            GX2Texture* godRaysTex = nullptr);
    void DrawFXAAPass(const float fxaaData[8],
                      GX2Texture* ldrTex,
                      GX2Texture* lutTex);
#endif

    bool m_initialized{false};
    bool m_hasReflectedSamplers{false};
    bool m_fxaaReady{false};
    bool m_lutReady{false};
    uint32_t m_width{1280u};
    uint32_t m_height{720u};
    RenderTargetFormat m_hdrColorFormat{RenderTargetFormat::RGBA16_Float};
    int32_t m_sceneTexSlot{-1};
    int32_t m_bloomTexSlot{-1};
    int32_t m_ssaoTexSlot{-1};
    int32_t m_godRaysTexSlot{-1};
    int32_t m_fxaaSceneSlot{-1};
    int32_t m_fxaaLutSlot{-1};

    RenderTargetGX2 m_hdrRT;
    RenderTargetGX2 m_bloomPingRT;
    RenderTargetGX2 m_bloomPongRT;
    RenderTargetGX2 m_ldrRT;
    SSAOPassGX2 m_ssaoPass;
    CinematicPostPassGX2 m_cinematicPass;
    std::array<GX2Texture, 4> m_lutTextures{};

#if defined(__WIIU__) || defined(__wiiu__)
    GX2VertexShader* m_vs{nullptr};
    void* m_vsProgram{nullptr};
    GX2PixelShader* m_ps{nullptr};
    void* m_psProgram{nullptr};
    GX2PixelShader* m_fxaaPs{nullptr};
    void* m_fxaaPsProgram{nullptr};
    GX2FetchShader m_fs{};
    void* m_fsProgram{nullptr};
    GX2Sampler m_linearClampSampler{};
    GX2RBuffer m_quadVBO{};
    bool m_quadCreated{false};
#else
    uint32_t m_postProgram{0u};
    uint32_t m_fxaaProgram{0u};
    uint32_t m_fullscreenVao{0u};
    int32_t m_sceneTexLoc{-1};
    int32_t m_bloomTexLoc{-1};
    int32_t m_ssaoTexLoc{-1};
    int32_t m_godRaysTexLoc{-1};
    int32_t m_postDataLoc{-1};
    int32_t m_fxaaSceneLoc{-1};
    int32_t m_fxaaLutLoc{-1};
    int32_t m_fxaaDataLoc{-1};
#endif
};

} // namespace Neleo::Graphics
