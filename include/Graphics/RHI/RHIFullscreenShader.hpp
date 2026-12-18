#pragma once

/**
 * @file RHIFullscreenShader.hpp
 * @ingroup engine_graphics
 * @brief Utilidades para pases de pantalla completa y post-procesado en RHI.
 */

#include <cstddef>
#include <cstdint>
#include <vector>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo {

/**
 * @brief Preset estándar 16:9 para escalado dinámico interno sobre `RHIFullscreenShader`.
 */
struct RHIResolutionPreset {
    uint32_t width{1280};        ///< Ancho del preset en píxeles.
    uint32_t height{720};        ///< Alto del preset en píxeles.
    const char* shortLabel{"720p"}; ///< Etiqueta corta descriptiva (ej. "720p").
};

/**
 * @brief Pase Fullscreen reutilizable sobre GPU AMD Latte (GX2) y OpenGL 3.3.
 *
 * Encapsula la carga de shaders `.gsh` (Direct GFD), creación del VBO de quad,
 * reflexión de offsets de uniformes de píxel, escalado bilineal por hardware desde resoluciones
 * internas 16:9 hacia el framebuffer nativo 1280x720, enlace vía `RHIPipelineCache` y `GX2DrawEx`.
 */
class RHIFullscreenShader {
public:
    /// Número de presets estándar 16:9 disponibles.
    static constexpr size_t STANDARD_16X9_PRESET_COUNT = 5;
    /// Tabla de presets estándar 16:9 para escalado dinámico.
    static constexpr RHIResolutionPreset STANDARD_16X9_PRESETS[STANDARD_16X9_PRESET_COUNT] = {
        {  640u, 360u, "360p" }, // 16:9 nHD (25.0% píxeles)
        {  854u, 480u, "480p" }, // 16:9 FWVGA GamePad (44.5% píxeles)
        {  960u, 540u, "540p" }, // 16:9 qHD (56.25% píxeles - por defecto)
        { 1152u, 648u, "648p" }, // 16:9 HD- (81.0% píxeles)
        { 1280u, 720u, "720p" }  // 16:9 HD nativo (100.0% píxeles)
    };

    /**
     * @brief Vinculación explícita de objetivos de color y profundidad de salida.
     */
    struct OutputTargetBinding {
#if defined(__WIIU__) || defined(__wiiu__)
        GX2ColorBuffer* colorBuffer{nullptr}; ///< Puntero al buffer de color GX2.
        GX2DepthBuffer* depthBuffer{nullptr}; ///< Puntero al buffer de profundidad GX2.
#else
        void* colorBuffer{nullptr};           ///< Puntero opaco al buffer de color.
        void* depthBuffer{nullptr};           ///< Puntero opaco al buffer de profundidad.
#endif
        uint32_t width{1280};                 ///< Ancho del objetivo en píxeles.
        uint32_t height{720};                 ///< Alto del objetivo en píxeles.
    };

    /**
     * @brief Guardia RAII para establecer y limpiar los objetivos activos del frame.
     */
    class ScopedActiveFrameTargets {
    public:
#if defined(__WIIU__) || defined(__wiiu__)
        /**
         * @brief Establece los objetivos activos del frame al construir la guardia.
         * @param colorBuffer Buffer de color GX2 activo.
         * @param depthBuffer Buffer de profundidad GX2 activo.
         */
        ScopedActiveFrameTargets(GX2ColorBuffer* colorBuffer, GX2DepthBuffer* depthBuffer) noexcept {
            RHIFullscreenShader::SetActiveFrameTargets(colorBuffer, depthBuffer);
        }
#else
        /**
         * @brief Establece los objetivos activos del frame al construir la guardia.
         * @param colorBuffer Puntero al buffer de color activo.
         * @param depthBuffer Puntero al buffer de profundidad activo.
         */
        ScopedActiveFrameTargets(void* colorBuffer, void* depthBuffer) noexcept {
            RHIFullscreenShader::SetActiveFrameTargets(colorBuffer, depthBuffer);
        }
#endif
        /// Restaura/limpia los objetivos activos del frame al destruir la guardia.
        ~ScopedActiveFrameTargets() noexcept {
            RHIFullscreenShader::ClearActiveFrameTargets();
        }
        ScopedActiveFrameTargets(const ScopedActiveFrameTargets&) = delete;
        ScopedActiveFrameTargets& operator=(const ScopedActiveFrameTargets&) = delete;
    };

    /// Constructor por defecto.
    RHIFullscreenShader() = default;
    /// Destructor que libera los recursos de shader y buffers.
    ~RHIFullscreenShader() { Shutdown(); }

    RHIFullscreenShader(const RHIFullscreenShader&) = delete;
    RHIFullscreenShader& operator=(const RHIFullscreenShader&) = delete;
    RHIFullscreenShader(RHIFullscreenShader&&) = delete;
    RHIFullscreenShader& operator=(RHIFullscreenShader&&) = delete;

#if defined(__WIIU__) || defined(__wiiu__)
    /**
     * @brief Establece los objetivos de color y profundidad activos del frame.
     * @param colorBuffer Buffer de color GX2.
     * @param depthBuffer Buffer de profundidad GX2.
     */
    static void SetActiveFrameTargets(GX2ColorBuffer* colorBuffer, GX2DepthBuffer* depthBuffer) noexcept;
#else
    /**
     * @brief Establece los objetivos de color y profundidad activos del frame.
     * @param colorBuffer Puntero al buffer de color.
     * @param depthBuffer Puntero al buffer de profundidad.
     */
    static void SetActiveFrameTargets(void* colorBuffer, void* depthBuffer) noexcept;
#endif
    /// Limpia los objetivos activos del frame.
    static void ClearActiveFrameTargets() noexcept;

    /**
     * @brief Asigna un objetivo de salida explícito para este pase.
     * @param target Configuración del objetivo de salida.
     */
    void SetOutputTarget(const OutputTargetBinding& target) noexcept;

    /// Limpia el objetivo de salida explícito.
    void ClearOutputTarget() noexcept;

    /**
     * @brief Precarga en memoria el binario del shader desde disco.
     * @param shaderAssetPath Ruta del archivo de shader.
     * @return true si la precarga fue exitosa.
     */
    [[nodiscard]] bool PreloadBinary(const char* shaderAssetPath);

    /**
     * @brief Inicializa el shader fullscreen desde archivo o datos de respaldo.
     * @param shaderAssetPath Ruta del archivo de shader.
     * @param fallbackData Puntero opcional a datos binarios de respaldo.
     * @param fallbackSize Tamaño en bytes de los datos de respaldo.
     * @return true si la inicialización fue exitosa.
     */
    [[nodiscard]] bool Initialize(const char* shaderAssetPath,
                                  const uint8_t* fallbackData = nullptr,
                                  size_t fallbackSize = 0);

    /**
     * @brief Habilita el escalador offscreen hasta la resolución máxima indicada.
     * @param maxWidth Ancho máximo en píxeles.
     * @param maxHeight Alto máximo en píxeles.
     * @return true si el escalador offscreen se inicializó correctamente.
     */
    [[nodiscard]] bool EnableOffscreenScaler(uint32_t maxWidth = 1280, uint32_t maxHeight = 720);

    /// Libera todos los recursos GPU asociados al pase fullscreen.
    void Shutdown();

    /**
     * @brief Indica si el shader está listo para renderizar.
     * @return true si está inicializado y listo.
     */
    [[nodiscard]] bool IsReady() const noexcept;

    /**
     * @brief Obtiene el offset de un uniforme de píxel por nombre.
     * @param uniformName Nombre del uniforme en el shader.
     * @return Offset del uniforme o -1 si no existe.
     */
    [[nodiscard]] int32_t GetPixelUniformOffset(const char* uniformName) const noexcept;

    /**
     * @brief Enlaza el pipeline con el viewport especificado.
     * @param viewportW Ancho del viewport en píxeles.
     * @param viewportH Alto del viewport en píxeles.
     */
    void BindPipeline(uint32_t viewportW = 1280, uint32_t viewportH = 720) noexcept;

    /**
     * @brief Enlaza el pipeline con el viewport y objetivo de salida especificados.
     * @param viewportW Ancho del viewport en píxeles.
     * @param viewportH Alto del viewport en píxeles.
     * @param outputTarget Objetivo de salida explícito (opcional).
     */
    void BindPipeline(uint32_t viewportW, uint32_t viewportH, const OutputTargetBinding* outputTarget) noexcept;

    /**
     * @brief Enlaza el pipeline usando un preset de resolución 16:9.
     * @param preset Preset de resolución 16:9.
     * @param outputTarget Objetivo de salida explícito (opcional).
     */
    void BindPipeline(const RHIResolutionPreset& preset, const OutputTargetBinding* outputTarget = nullptr) noexcept {
        BindPipeline(preset.width, preset.height, outputTarget);
    }

    /**
     * @brief Envía un arreglo de flotantes (vec4) a un uniforme de píxel.
     * @param offset Offset del uniforme obtenido con GetPixelUniformOffset.
     * @param floatCount Cantidad de valores float a escribir.
     * @param data Puntero a los datos flotantes.
     */
    void SetPixelUniform4fv(int32_t offset, uint32_t floatCount, const float* data) const noexcept;

    /// Dibuja el quad de pantalla completa.
    void DrawQuad() noexcept;

private:
#if defined(__WIIU__) || defined(__wiiu__)
    struct DirectShaderPair {
        GX2VertexShader* vs{nullptr};
        void* vsProgram{nullptr};
        GX2PixelShader* ps{nullptr};
        void* psProgram{nullptr};
    };

    [[nodiscard]] static bool LoadShaderPair(const uint8_t* data, DirectShaderPair& out, const char* tag);
    static void FreeShaderPair(DirectShaderPair& pair) noexcept;
    [[nodiscard]] static bool InitQuadFetchShader(const GX2VertexShader* vs,
                                                  GX2FetchShader& outFetch,
                                                  void*& outProgram,
                                                  const char* tag);
    [[nodiscard]] static int32_t FindPixelUniformOffset(const GX2PixelShader* ps, const char* uniformName) noexcept;
    [[nodiscard]] OutputTargetBinding ResolveOutputTarget(const OutputTargetBinding* explicitTarget) const noexcept;

    [[nodiscard]] bool TryLoadDirectGFD(const uint8_t* data);
    void FreeDirectGFD() noexcept;
    [[nodiscard]] bool InitOffscreenScaler(uint32_t maxWidth, uint32_t maxHeight);
    void ShutdownOffscreenScaler() noexcept;
    [[nodiscard]] bool CreateQuadBuffer();
    [[nodiscard]] const GX2PixelShader* GetActivePixelShader() const noexcept;

    static OutputTargetBinding s_frameTarget;
    OutputTargetBinding m_outputTarget{};
    OutputTargetBinding m_boundTarget{};

    DirectShaderPair m_mainShader{};
    GX2FetchShader m_directFetchShader{};
    void* m_directFsProgram{nullptr};

    DirectShaderPair m_blitShader{};
    GX2FetchShader m_blitFetchShader{};
    void* m_blitFsProgram{nullptr};
    GX2ColorBuffer m_offscreenColorBuffer{};
    GX2Texture m_offscreenTexture{};
    GX2Sampler m_blitSampler{};
    void* m_offscreenImagePtr{nullptr};
    int32_t m_blitTransformOffset{-1};
    int32_t m_blitClampOffset{-1};
    uint32_t m_blitSamplerLocation{0};
    uint32_t m_offscreenWidth{0};
    uint32_t m_offscreenHeight{0};
    uint32_t m_activeViewportW{1280};
    uint32_t m_activeViewportH{720};
    bool m_offscreenReady{false};
    bool m_renderingOffscreen{false};

    GX2RBuffer m_quadBuffer{};
    bool m_quadCreated{false};
#else
    static OutputTargetBinding s_frameTarget;
    OutputTargetBinding m_outputTarget{};
    uint32_t m_program{0u};
    uint32_t m_vao{0u};
    uint32_t m_scalerFbo{0u};
    uint32_t m_scalerTex{0u};
    uint32_t m_offscreenWidth{0u};
    uint32_t m_offscreenHeight{0u};
    uint32_t m_activeViewportW{1280u};
    uint32_t m_activeViewportH{720u};
    int32_t m_savedViewport[4]{0, 0, 1280, 720};
    bool m_hasSavedViewport{false};
    bool m_offscreenReady{false};
    bool m_renderingOffscreen{false};
#endif

    bool m_shaderLoaded{false};
    std::vector<uint8_t> m_stagedBinary;
};

} // namespace Neleo
