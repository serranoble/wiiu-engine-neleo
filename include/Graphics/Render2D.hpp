#pragma once

/**
 * @file Render2D.hpp
 * @ingroup engine_graphics
 * @brief Interfaz estática de dibujo 2D inmediato en coordenadas virtuales 1280x720.
 */

#include "Graphics/Color.hpp"
#include <string_view>
#include <cstdint>

namespace Neleo {

/**
 * @brief Interfaz estática de renderizado 2D en coordenadas virtuales 1280x720.
 */
class Render2D {
public:
    /** @brief Inicia un lote de dibujo 2D. */
    static void Begin();
    /** @brief Finaliza el lote de dibujo 2D y envía los vértices acumulados. */
    static void End();

    /**
     * @brief Obtiene el mapa de bits 5x7 de un carácter ASCII.
     * @param c Carácter a consultar.
     * @param out Arreglo de 5 bytes donde se escriben las columnas del glifo.
     */
    static void GetFont5x7(char c, uint8_t out[5]);

    /**
     * @brief Dibuja un rectángulo relleno.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     * @param color Color RGBA de relleno.
     */
    static void DrawRect(int x, int y, int w, int h, const ColorRGBA& color);

    /**
     * @brief Dibuja una línea entre dos puntos.
     * @param x0 Coordenada X inicial.
     * @param y0 Coordenada Y inicial.
     * @param x1 Coordenada X final.
     * @param y1 Coordenada Y final.
     * @param color Color RGBA de la línea.
     * @param width Grosor de la línea en píxeles.
     */
    static void DrawLine(int x0, int y0, int x1, int y1, const ColorRGBA& color, float width = 1.5f);

    /**
     * @brief Dibuja un carácter de la fuente bitmap 5x7.
     * @param c Carácter ASCII.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param scale Factor de escala entero.
     * @param color Color RGBA del texto.
     */
    static void DrawPixelChar(char c, int x, int y, int scale, const ColorRGBA& color);

    /**
     * @brief Dibuja una cadena de texto usando la fuente bitmap 5x7.
     * @param text Cadena de texto a dibujar.
     * @param x Coordenada X inicial.
     * @param y Coordenada Y superior.
     * @param scale Factor de escala entero.
     * @param color Color RGBA del texto.
     */
    static void DrawPixelString(std::string_view text, int x, int y, int scale, const ColorRGBA& color);

    /**
     * @brief Dibuja texto vectorial SDF con suavizado y contorno configurable.
     * @param text Cadena de texto a dibujar.
     * @param x Coordenada X inicial.
     * @param y Coordenada Y superior.
     * @param scale Factor de escala flotante.
     * @param color Color RGBA principal del texto.
     * @param outlineColor Color RGBA del contorno exterior.
     * @param outlineWidth Grosor del contorno en espacio normalizado SDF.
     */
    static void DrawTextSDF(std::string_view text,
                            float x,
                            float y,
                            float scale,
                            const ColorRGBA& color,
                            const ColorRGBA& outlineColor = ColorRGBA{0, 0, 0, 0},
                            float outlineWidth = 0.0f);

    static constexpr uint32_t SDF_ATLAS_WIDTH  = 512u; ///< Ancho del atlas SDF de fuente en píxeles.
    static constexpr uint32_t SDF_ATLAS_HEIGHT = 256u; ///< Alto del atlas SDF de fuente en píxeles.

    /**
     * @brief Construye el atlas SDF RGBA8 512x256 (16x8 celdas de 32x32) a partir de la fuente 5x7.
     * @param dstRgba Puntero al buffer RGBA8 de destino.
     * @param pitchBytes Tamaño en bytes de cada fila del buffer de destino.
     */
    static void BuildFontSDFAtlasRGBA(uint8_t* dstRgba, uint32_t pitchBytes) noexcept;

    /**
     * @brief Evalúa el valor de distancia con signo (SDF) de un píxel dentro de una celda de glifo.
     * @param c Carácter ASCII.
     * @param localX Coordenada X local dentro de la celda [0, 31].
     * @param localY Coordenada Y local dentro de la celda [0, 31].
     * @return Valor SDF cuantizado en [0, 255].
     */
    [[nodiscard]] static uint8_t EvaluateFontSDFByte(char c, uint32_t localX, uint32_t localY) noexcept;

    /**
     * @brief Dibuja un anillo circular concéntrico.
     * @param cx Coordenada X del centro.
     * @param cy Coordenada Y del centro.
     * @param radius Radio del anillo en píxeles virtuales.
     * @param color Color RGBA del anillo.
     */
    static void DrawShrinkingRing(int cx, int cy, float radius, const ColorRGBA& color);

    /**
     * @brief Dibuja una caja rellena con borde de 1 píxel.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles virtuales.
     * @param h Alto en píxeles virtuales.
     * @param fillColor Color RGBA de relleno.
     * @param borderColor Color RGBA del borde.
     */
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

    /** @brief Alias de GetFont5x7. @param c Carácter. @param out Mapa de bits de salida. */
    static void getFont5x7(char c, uint8_t out[5]) { GetFont5x7(c, out); }
    /** @brief Alias de DrawRect. @param x X. @param y Y. @param w Ancho. @param h Alto. @param color Color. */
    static void drawRect(int x, int y, int w, int h, const ColorRGBA& color) {
        DrawRect(x, y, w, h, color);
    }
    /** @brief Alias de DrawLine. @param x0 X0. @param y0 Y0. @param x1 X1. @param y1 Y1. @param color Color. @param width Grosor. */
    static void drawLine(int x0, int y0, int x1, int y1, const ColorRGBA& color, float width = 1.5f) {
        DrawLine(x0, y0, x1, y1, color, width);
    }
    /** @brief Alias de DrawPixelChar. @param c Carácter. @param x X. @param y Y. @param scale Escala. @param color Color. */
    static void drawPixelChar(char c, int x, int y, int scale, const ColorRGBA& color) {
        DrawPixelChar(c, x, y, scale, color);
    }
    /** @brief Alias de DrawPixelString. @param text Texto. @param x X. @param y Y. @param scale Escala. @param color Color. */
    static void drawPixelString(std::string_view text, int x, int y, int scale, const ColorRGBA& color) {
        DrawPixelString(text, x, y, scale, color);
    }
    /** @brief Alias de DrawShrinkingRing. @param cx Centro X. @param cy Centro Y. @param radius Radio. @param color Color. */
    static void drawShrinkingRing(int cx, int cy, float radius, const ColorRGBA& color) {
        DrawShrinkingRing(cx, cy, radius, color);
    }
    /** @brief Alias de DrawBox. @param x X. @param y Y. @param w Ancho. @param h Alto. @param fillColor Relleno. @param borderColor Borde. */
    static void drawBox(int x, int y, int w, int h, const ColorRGBA& fillColor, const ColorRGBA& borderColor) {
        DrawBox(x, y, w, h, fillColor, borderColor);
    }
};

} // namespace Neleo
