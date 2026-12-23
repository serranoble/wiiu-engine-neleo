#pragma once

/**
 * @file RenderTargetGX2.hpp
 * @ingroup engine_graphics
 * @brief Encapsulación de render targets offscreen de color y profundidad en GX2.
 */

#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/context.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#endif

namespace Neleo::Graphics {

/**
 * @brief Formato de píxel soportado para render targets off-screen.
 */
enum class RenderTargetFormat : uint8_t {
    RGBA8_UNorm     = 0u, ///< Color LDR de 8 bits por canal normalizado.
    RGBA16_Float    = 1u, ///< Color HDR de 16 bits en punto flotante por canal.
    R11G11B10_Float = 2u, ///< Color HDR empaquetado de 32 bits (ahorra 50% eDRAM MEM1).
    R8_UNorm        = 3u  ///< Búfer monocanal de 8 bits normalizado (máscaras/oclusión).
};

/**
 * @brief Render Target off-screen reutilizable para AMD Latte GX2 (RGBA8 / HDR RGBA16F + Depth D32F opcional + GX2Texture).
 *
 * Administra un GX2ContextState dedicado para operar a resoluciones independientes del
 * framebuffer principal (p. ej. 640x360 para Reflexión Planar en Suite G4, 1280x720 HDR RGBA16F
 * y 320x180 Bloom en Suite G5) sin conflictos de dimensiones en Cemu 2.6 ni en hardware real Wii U.
 */
class RenderTargetGX2 {
public:
    /** @brief Constructor por defecto. */
    RenderTargetGX2() noexcept = default;
    /** @brief Destructor que libera los recursos GPU si siguen activos. */
    ~RenderTargetGX2() { Shutdown(); }

    RenderTargetGX2(const RenderTargetGX2&) = delete;
    RenderTargetGX2& operator=(const RenderTargetGX2&) = delete;
    RenderTargetGX2(RenderTargetGX2&&) = delete;
    RenderTargetGX2& operator=(RenderTargetGX2&&) = delete;

    /**
     * @brief Inicializa el render target off-screen con sus superficies de color y profundidad.
     * @param width Ancho en píxeles.
     * @param height Alto en píxeles.
     * @param debugLabel Etiqueta de depuración para registro de memoria.
     * @param format Formato de píxel del búfer de color.
     * @param withDepth true para asignar un búfer de profundidad asociado.
     * @param sampleableDepth true para permitir muestreo del búfer de profundidad en shaders.
     * @return true si la asignación e inicialización tuvieron éxito.
     */
    [[nodiscard]] bool Initialize(uint32_t width,
                                  uint32_t height,
                                  const char* debugLabel = "RenderTargetGX2",
                                  RenderTargetFormat format = RenderTargetFormat::RGBA8_UNorm,
                                  bool withDepth = true,
                                  bool sampleableDepth = false);
    /** @brief Libera las superficies, texturas y contexto del render target. */
    void Shutdown();

    /** @brief Indica si el render target está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }
    /** @brief Devuelve el ancho del render target en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_width; }
    /** @brief Devuelve el alto del render target en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }
    /** @brief Devuelve el formato de píxel configurado. @return Formato RenderTargetFormat. */
    [[nodiscard]] RenderTargetFormat GetFormat() const noexcept { return m_format; }
    /** @brief Indica si el render target posee búfer de profundidad. @return true si tiene profundidad. */
    [[nodiscard]] bool HasDepthBuffer() const noexcept { return m_withDepth; }
    /** @brief Indica si el búfer de profundidad es muestrable como textura. @return true si es muestrable. */
    [[nodiscard]] bool HasSampleableDepth() const noexcept { return m_withDepth && m_sampleableDepth; }

#if defined(__WIIU__) || defined(__wiiu__)
    /**
     * @brief Activa el contexto dedicado del Render Target, enlaza Color (+ Depth opcional) y limpia.
     */
    [[nodiscard]] bool BeginPass(float clearR = 0.0f,
                                 float clearG = 0.0f,
                                 float clearB = 0.0f,
                                 float clearA = 1.0f,
                                 float clearDepth = 1.0f);

    /**
     * @brief Invalida cachés de color/textura para lectura inmediata en TMU y restaura el framebuffer principal.
     */
    void EndPass(GX2ContextState* restoreContext,
                 GX2ColorBuffer* restoreColor,
                 GX2DepthBuffer* restoreDepth,
                 uint32_t restoreWidth = 1280u,
                 uint32_t restoreHeight = 720u);

    /**
     * @brief Invalida cachés de color/textura al finalizar escritura para encadenar otro pase off-screen sin restaurar TV.
     */
    void FlushForSampling();

    [[nodiscard]] GX2Texture* GetColorTexture() noexcept { return m_initialized ? &m_colorTexture : nullptr; }
    /** @brief Devuelve la textura de profundidad muestrable si está habilitada. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetDepthTexture() noexcept { return (m_initialized && m_withDepth && m_sampleableDepth) ? &m_depthTexture : nullptr; }
    [[nodiscard]] GX2ColorBuffer* GetColorBuffer() noexcept { return m_initialized ? &m_colorBuffer : nullptr; }
    [[nodiscard]] GX2DepthBuffer* GetDepthBuffer() noexcept { return (m_initialized && m_withDepth) ? &m_depthBuffer : nullptr; }
    [[nodiscard]] const GX2ColorBuffer* GetColorBuffer() const noexcept { return m_initialized ? &m_colorBuffer : nullptr; }
    [[nodiscard]] const GX2DepthBuffer* GetDepthBuffer() const noexcept { return (m_initialized && m_withDepth) ? &m_depthBuffer : nullptr; }
#else
    /** @brief Activa el FBO del render target y limpia color/profundidad. @param clearR Rojo. @param clearG Verde. @param clearB Azul. @param clearA Alfa. @param clearDepth Profundidad. @return true si se activó correctamente. */
    [[nodiscard]] bool BeginPass(float clearR = 0.0f,
                                 float clearG = 0.0f,
                                 float clearB = 0.0f,
                                 float clearA = 1.0f,
                                 float clearDepth = 1.0f);
    /** @brief Finaliza el pase off-screen y restaura el framebuffer anterior. @param restoreContext Contexto a restaurar. @param restoreColor Color buffer a restaurar. @param restoreDepth Depth buffer a restaurar. @param restoreWidth Ancho del viewport a restaurar. @param restoreHeight Alto del viewport a restaurar. */
    void EndPass(void* restoreContext,
                 void* restoreColor,
                 void* restoreDepth,
                 uint32_t restoreWidth = 1280u,
                 uint32_t restoreHeight = 720u);
    /** @brief Sincroniza el render target para muestreo inmediato en otro pase off-screen. */
    void FlushForSampling();

    /** @brief Devuelve la textura de color resultante para muestreo. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetColorTexture() noexcept { return m_initialized ? &m_colorTexture : nullptr; }
    /** @brief Devuelve la textura de profundidad muestrable si está habilitada. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetDepthTexture() noexcept { return (m_initialized && m_withDepth && m_sampleableDepth) ? &m_depthTexture : nullptr; }
#endif

private:
    bool m_initialized{false};
    uint32_t m_width{0u};
    uint32_t m_height{0u};
    RenderTargetFormat m_format{RenderTargetFormat::RGBA8_UNorm};
    bool m_withDepth{true};
    bool m_sampleableDepth{false};

#if defined(__WIIU__) || defined(__wiiu__)
    GX2ColorBuffer m_colorBuffer{};
    GX2DepthBuffer m_depthBuffer{};
    GX2Texture m_colorTexture{};
    GX2Texture m_depthTexture{};
    GX2ContextState* m_contextState{nullptr};
    bool m_colorCreated{false};
    bool m_depthCreated{false};
#else
    GX2Texture m_colorTexture{};
    GX2Texture m_depthTexture{};
    uint32_t m_fbo{0u};
    uint32_t m_depthRbo{0u};
    int32_t m_savedViewport[4]{0, 0, 1280, 720};
    bool m_hasSavedViewport{false};
#endif
};

} // namespace Neleo::Graphics
