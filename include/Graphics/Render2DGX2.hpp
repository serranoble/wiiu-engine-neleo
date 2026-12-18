#pragma once

/**
 * @file Render2DGX2.hpp
 * @ingroup engine_graphics
 * @brief Backend de renderizado 2D por lotes sobre GX2 (Wii U) y OpenGL 3.3 Core.
 */

#include "Graphics/Color.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <string_view>
#include <vector>
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/shaders.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2/sampler.h>
#include <gx2/state.h>
#include <gx2/draw.h>
#include <gx2/registers.h>
#include <gx2/mem.h>
#include <gx2/context.h>
#include <gx2/enum.h>
#include <gx2r/buffer.h>
#include <gx2r/draw.h>
#include <gfd.h>
#endif

namespace Neleo {

/**
 * @brief Formato de vértice compacto (32 B = 1 línea L1D Espresso) para renderizado 2D GX2.
 * Coincide 1:1 con el shader CafeGLSL `ui2d_gx2.gsh` y el atlas de fuente bitmap 5x7.
 */
struct Render2DVertexGX2 {
    float pos[2];   ///< Atributo 0: posición 2D (x, y) en espacio virtual 1280x720.
    float uv[2];    ///< Atributo 1: coordenadas UV en el atlas de fuente o celda blanca sólida.
    float color[4]; ///< Atributo 2: color RGBA normalizado en el rango [0, 1].
};
static_assert(sizeof(Render2DVertexGX2) == 32u, "Render2DVertexGX2 must be 32 bytes (1 Espresso L1D line)");

/**
 * @brief Subsistema de renderizado 2D nativo sobre la GPU AMD Latte (GX2).
 *
 * Diseñado específicamente para UI y HUD en escenas nativas libres de librerías externas:
 * - Dibuja rectángulos, bordes, botones y texto bitmap 5x7 directamente en silicio GX2.
 * - Proyección ortográfica automática en coordenadas de pantalla (1280x720).
 * - Agrupamiento por lotes (Batching) con emisión en una sola llamada GPU (`GX2DrawEx`).
 * - Cero asignaciones de memoria en el bucle caliente a 60 FPS.
 */
class Render2DGX2 {
public:
    /**
     * @brief Obtiene la instancia singleton del renderizador 2D.
     * @return Referencia única a Render2DGX2.
     */
    static Render2DGX2& Instance() {
        static Render2DGX2 instance;
        return instance;
    }

    /** @brief Inicializa shaders, buffers en anillo y atlas de fuentes. @return true si tuvo éxito. */
    bool Init();
    /** @brief Libera todos los recursos gráficos del renderizador 2D. */
    void Shutdown();

    /** @brief Inicia un nuevo lote de dibujo 2D configurando proyección ortográfica, shaders y estados. */
    void Begin();

    /**
     * @brief Dibuja un rectángulo sólido.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     * @param color Color RGBA de relleno.
     */
    void DrawRect(float x, float y, float w, float h, const ColorRGBA& color);

    /**
     * @brief Dibuja una caja con relleno y borde configurable.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     * @param fillColor Color RGBA de relleno.
     * @param borderColor Color RGBA del borde.
     * @param borderWidth Grosor del borde en píxeles.
     */
    void DrawBox(float x, float y, float w, float h, const ColorRGBA& fillColor, 
                 const ColorRGBA& borderColor, float borderWidth = 2.0f);

    /**
     * @brief Dibuja texto pixel art 5x7 escalado.
     * @param text Cadena de texto a dibujar.
     * @param x Coordenada X inicial.
     * @param y Coordenada Y superior.
     * @param scale Factor de escala.
     * @param color Color RGBA del texto.
     */
    void DrawText(std::string_view text, float x, float y, float scale, const ColorRGBA& color);

    /**
     * @brief Dibuja texto vectorial SDF suavizado con borde opcional.
     * @param text Cadena de texto a dibujar.
     * @param x Coordenada X inicial.
     * @param y Coordenada Y superior.
     * @param scale Factor de escala.
     * @param color Color RGBA principal del texto.
     * @param outlineColor Color RGBA del contorno exterior.
     * @param outlineWidth Grosor del contorno en espacio normalizado SDF.
     */
    void DrawTextSDF(std::string_view text,
                     float x,
                     float y,
                     float scale,
                     const ColorRGBA& color,
                     const ColorRGBA& outlineColor = ColorRGBA{0, 0, 0, 0},
                     float outlineWidth = 0.0f);

    /**
     * @brief Dibuja un botón interactivo estilizado.
     * @param label Texto centrado en el botón.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     * @param isHovered Indica si el botón está resaltado.
     * @param normalFill Color de relleno normal.
     * @param hoverFill Color de relleno resaltado.
     * @param normalBorder Color de borde normal.
     * @param hoverBorder Color de borde resaltado.
     * @param textColor Color del texto.
     * @param textScale Escala de la fuente.
     */
    void DrawButton(std::string_view label, float x, float y, float w, float h, bool isHovered,
                    const ColorRGBA& normalFill, const ColorRGBA& hoverFill,
                    const ColorRGBA& normalBorder, const ColorRGBA& hoverBorder,
                    const ColorRGBA& textColor, float textScale = 2.0f);

    /**
     * @brief Dibuja un triángulo con colores individuales por vértice.
     * @param x0 Coordenada X del primer vértice.
     * @param y0 Coordenada Y del primer vértice.
     * @param c0 Color del primer vértice.
     * @param x1 Coordenada X del segundo vértice.
     * @param y1 Coordenada Y del segundo vértice.
     * @param c1 Color del segundo vértice.
     * @param x2 Coordenada X del tercer vértice.
     * @param y2 Coordenada Y del tercer vértice.
     * @param c2 Color del tercer vértice.
     */
    void DrawTriangle(float x0, float y0, const ColorRGBA& c0,
                      float x1, float y1, const ColorRGBA& c1,
                      float x2, float y2, const ColorRGBA& c2);

    /**
     * @brief Dibuja un cuadrilátero con colores individuales por vértice.
     * @param x0 Coordenada X del vértice 0.
     * @param y0 Coordenada Y del vértice 0.
     * @param c0 Color del vértice 0.
     * @param x1 Coordenada X del vértice 1.
     * @param y1 Coordenada Y del vértice 1.
     * @param c1 Color del vértice 1.
     * @param x2 Coordenada X del vértice 2.
     * @param y2 Coordenada Y del vértice 2.
     * @param c2 Color del vértice 2.
     * @param x3 Coordenada X del vértice 3.
     * @param y3 Coordenada Y del vértice 3.
     * @param c3 Color del vértice 3.
     */
    void DrawQuad(float x0, float y0, const ColorRGBA& c0,
                  float x1, float y1, const ColorRGBA& c1,
                  float x2, float y2, const ColorRGBA& c2,
                  float x3, float y3, const ColorRGBA& c3);

    /**
     * @brief Dibuja un disco o círculo con gradiente radial del centro hacia el borde.
     * @param cx Coordenada X del centro.
     * @param cy Coordenada Y del centro.
     * @param radius Radio en píxeles virtuales.
     * @param centerColor Color en el centro del círculo.
     * @param edgeColor Color en el perímetro del círculo.
     * @param segments Número de segmentos de aproximación poligonal.
     */
    void DrawCircle(float cx, float cy, float radius, const ColorRGBA& centerColor,
                    const ColorRGBA& edgeColor, int segments = 12);

    /**
     * @brief Dibuja una línea con grosor en espacio 2D.
     * @param x0 Coordenada X inicial.
     * @param y0 Coordenada Y inicial.
     * @param x1 Coordenada X final.
     * @param y1 Coordenada Y final.
     * @param width Grosor de la línea en píxeles.
     * @param color Color RGBA de la línea.
     */
    void DrawLine(float x0, float y0, float x1, float y1, float width, const ColorRGBA& color);

    /**
     * @brief Apila un rectángulo de recorte por hardware en coordenadas 1280x720.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles.
     * @param h Alto en píxeles.
     */
    void PushClipRect(int x, int y, int w, int h);

    /** @brief Desapila el rectángulo de recorte activo y restaura el anterior. */
    void PopClipRect();

    /** @brief Emite el lote completo de vértices acumulados a la GPU Latte. */
    void End();

    /** @brief Avanza el anillo de búferes VRAM al finalizar el fotograma completo. */
    void NextFrame() noexcept;

    /** @brief Indica si el renderizador 2D está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

    /** @brief Indica si el atlas de fuente bitmap 5x7 está listo. @return true si está disponible. */
    [[nodiscard]] bool IsFontAtlasReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_initialized && m_fontAtlasCreated;
#else
        return m_initialized;
#endif
    }

    /** @brief Indica si el shader y atlas de texto SDF están listos. @return true si están disponibles. */
    [[nodiscard]] bool IsSDFTextReady() const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
        return m_initialized && m_sdfShaderLoaded && m_sdfAtlasCreated;
#else
        return m_initialized;
#endif
    }

    /** @brief Obtiene la cantidad de vértices actualmente en cola en el lote. @return Número de vértices. */
    [[nodiscard]] size_t GetQueuedVertices() const noexcept { return m_vertexBatch.size(); }

private:
    Render2DGX2() = default;
    ~Render2DGX2() = default;

    Render2DGX2(const Render2DGX2&) = delete;
    Render2DGX2& operator=(const Render2DGX2&) = delete;
    Render2DGX2(Render2DGX2&&) = delete;
    Render2DGX2& operator=(Render2DGX2&&) = delete;

    void FlushBatchToRing(const std::vector<Render2DVertexGX2>& batch);
    void FlushSDFBatch();

    static constexpr size_t MAX_VERTICES = 48000;
    static constexpr size_t MAX_SDF_VERTICES = 8192;
    static constexpr size_t BUFFER_SLOTS = 3;
    std::vector<Render2DVertexGX2> m_vertexBatch;
    std::vector<Render2DVertexGX2> m_sdfBatch;
    ColorRGBA m_sdfOutlineColor{0, 0, 0, 0};
    float m_sdfOutlineWidth{0.0f};
    bool m_initialized{false};

    struct ClipRect {
        int x{0};
        int y{0};
        int w{0};
        int h{0};
    };
    static constexpr uint32_t MAX_CLIP_STACK = 16u;
    std::array<ClipRect, MAX_CLIP_STACK> m_clipStack{};
    uint32_t m_clipDepth{0u};
    bool m_clipEmpty{false};

#if defined(__WIIU__) || defined(__wiiu__)
    GX2RBuffer m_vertexBuffers[BUFFER_SLOTS]{};
    bool m_bufferSlotCreated[BUFFER_SLOTS]{};
    uint32_t m_currentBufferSlot{0};
    uint32_t m_bufferVertexOffset{0};
    bool m_shaderLoaded{false};
    bool m_bufferCreated{false};
    bool m_useDirectGFD{false};

    GX2VertexShader* m_directVs{nullptr};
    void* m_directVsProgram{nullptr};
    GX2PixelShader* m_directPs{nullptr};
    void* m_directPsProgram{nullptr};
    GX2PixelShader* m_sdfPs{nullptr};
    void* m_sdfPsProgram{nullptr};
    GX2FetchShader m_directFetchShader{};
    void* m_directFsProgram{nullptr};

    GX2Texture m_fontAtlas{};
    GX2Sampler m_fontSampler{};
    int32_t m_fontSamplerSlot{0};
    bool m_fontAtlasCreated{false};

    GX2Texture m_sdfAtlas{};
    GX2Sampler m_sdfSampler{};
    int32_t m_sdfSamplerSlot{0};
    bool m_sdfShaderLoaded{false};
    bool m_sdfAtlasCreated{false};
#endif
};

} // namespace Neleo
