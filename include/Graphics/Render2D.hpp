#pragma once

/**
 * @file Render2D.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de Render2D.
 */

#include "Graphics/Color.hpp"
#include <string_view>
#include <cstdint>

namespace Neleo {

class Render2D {
public:
    static void Begin();
    static void End();
    static void GetFont5x7(char c, uint8_t out[5]);
    static void DrawRect(int x, int y, int w, int h, const ColorRGBA& color);
    static void DrawLine(int x0, int y0, int x1, int y1, const ColorRGBA& color, float width = 1.5f);
    static void DrawPixelChar(char c, int x, int y, int scale, const ColorRGBA& color);
    static void DrawPixelString(std::string_view text, int x, int y, int scale, const ColorRGBA& color);
    // [RTR4 Ola 3 - Cap. 15.5] Texto vectorial SDF con suavizado fwidth() y borde configurable
    static void DrawTextSDF(std::string_view text,
                            float x,
                            float y,
                            float scale,
                            const ColorRGBA& color,
                            const ColorRGBA& outlineColor = ColorRGBA{0, 0, 0, 0},
                            float outlineWidth = 0.0f);
    // Construye en inicialización el atlas SDF RGBA8 512x256 (16x8 celdas de 32x32) desde la fuente 5x7
    static constexpr uint32_t SDF_ATLAS_WIDTH  = 512u;
    static constexpr uint32_t SDF_ATLAS_HEIGHT = 256u;
    static void BuildFontSDFAtlasRGBA(uint8_t* dstRgba, uint32_t pitchBytes) noexcept;
    [[nodiscard]] static uint8_t EvaluateFontSDFByte(char c, uint32_t localX, uint32_t localY) noexcept;
    static void DrawShrinkingRing(int cx, int cy, float radius, const ColorRGBA& color);
    static void DrawBox(int x, int y, int w, int h, const ColorRGBA& fillColor, const ColorRGBA& borderColor);

    /**
     * @brief Apila un rectángulo de recorte por hardware en coordenadas virtuales 1280x720.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     */
    static void PushClipRect(int x, int y, int w, int h);

    /**
     * @brief Desapila el rectángulo de recorte activo y restaura el anterior o el lienzo completo.
     */
    static void PopClipRect();

    /**
     * @brief Dibuja un círculo relleno en coordenadas virtuales 1280x720.
     * @param cx Coordenada X del centro.
     * @param cy Coordenada Y del centro.
     * @param radius Radio en píxeles virtuales.
     * @param color Color RGBA de relleno.
     * @param segments Número de segmentos de aproximación poligonal.
     */
    static void DrawCircle(float cx, float cy, float radius, const ColorRGBA& color, int segments = 16);

    // Aliases camelCase unificados
    static void getFont5x7(char c, uint8_t out[5]) { GetFont5x7(c, out); }
    static void drawRect(int x, int y, int w, int h, const ColorRGBA& color) {
        DrawRect(x, y, w, h, color);
    }
    static void drawLine(int x0, int y0, int x1, int y1, const ColorRGBA& color, float width = 1.5f) {
        DrawLine(x0, y0, x1, y1, color, width);
    }
    static void drawPixelChar(char c, int x, int y, int scale, const ColorRGBA& color) {
        DrawPixelChar(c, x, y, scale, color);
    }
    static void drawPixelString(std::string_view text, int x, int y, int scale, const ColorRGBA& color) {
        DrawPixelString(text, x, y, scale, color);
    }
    static void drawShrinkingRing(int cx, int cy, float radius, const ColorRGBA& color) {
        DrawShrinkingRing(cx, cy, radius, color);
    }
    static void drawBox(int x, int y, int w, int h, const ColorRGBA& fillColor, const ColorRGBA& borderColor) {
        DrawBox(x, y, w, h, fillColor, borderColor);
    }
};

} // namespace Neleo
