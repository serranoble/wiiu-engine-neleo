#pragma once

/**
 * @file TextureLoaderGX2.hpp
 * @ingroup engine_graphics
 * @brief Cargador de texturas cocinadas (.wtex, .wcube) y generadores procedurales para GX2.
 */

#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <string_view>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/texture.h>
#else
/**
 * @brief Representación opaca de textura GPU en plataformas de escritorio (OpenGL 3.3).
 */
struct GX2Texture {
    uint32_t glTextureId{0u}; ///< Identificador de textura OpenGL.
    uint32_t width{0u};       ///< Ancho en píxeles.
    uint32_t height{0u};      ///< Alto en píxeles.
    uint32_t mipLevels{1u};   ///< Niveles de mipmap asignados.
    bool isCubeAtlas{false};  ///< Indica si la textura almacena un atlas cúbico.
};
#endif

namespace Neleo::Graphics {

/**
 * @brief Presets de gradación cromática (Color LUT 3D 16x16x16).
 */
enum class ColorLUTPreset : uint8_t {
    Neutral       = 0u, ///< Identidad sin alteración cromática.
    WarmCinematic = 1u, ///< Tonos cálidos cinematográficos con contraste suave.
    CoolNoir      = 2u, ///< Desaturación parcial y sombras frías.
    Vivid         = 3u  ///< Saturación y contraste realzados.
};

} // namespace Neleo::Graphics

namespace Neleo::Graphics::TextureLoaderGX2 {

/**
 * @brief Evalúa un píxel de la tabla de color 3D 16^3 (r,g,b en [0..15]) para un preset determinado.
 * @param rIdx Índice rojo en [0..15].
 * @param gIdx Índice verde en [0..15].
 * @param bIdx Índice azul en [0..15].
 * @param preset Preset de gradación de color.
 * @param outRGBA Arreglo de salida RGBA8 de 4 bytes.
 */
inline void EvaluateColorLUTPixel(uint32_t rIdx,
                                  uint32_t gIdx,
                                  uint32_t bIdx,
                                  ColorLUTPreset preset,
                                  uint8_t outRGBA[4]) noexcept {
    constexpr float kInv15 = 1.0f / 15.0f;
    float r = static_cast<float>(rIdx) * kInv15;
    float g = static_cast<float>(gIdx) * kInv15;
    float b = static_cast<float>(bIdx) * kInv15;

    auto clamp01 = [](float v) noexcept -> float {
        return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
    };
    auto sCurve = [&](float v, float strength) noexcept -> float {
        const float s = v * v * (3.0f - 2.0f * v);
        return clamp01(v + (s - v) * strength);
    };

    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;

    switch (preset) {
    case ColorLUTPreset::WarmCinematic: {
        r = sCurve(r, 0.25f);
        g = sCurve(g, 0.22f);
        b = sCurve(b, 0.20f);
        const float shadow = 1.0f - clamp01(luma * 2.0f);
        const float high   = clamp01((luma - 0.35f) * 1.5f);
        r = clamp01(r + high * 0.08f - shadow * 0.02f);
        g = clamp01(g + high * 0.03f);
        b = clamp01(b + shadow * 0.05f - high * 0.07f);
        break;
    }
    case ColorLUTPreset::CoolNoir: {
        const float sat = 0.72f;
        r = luma + (r - luma) * sat;
        g = luma + (g - luma) * sat;
        b = luma + (b - luma) * sat;
        r = sCurve(r, 0.42f);
        g = sCurve(g, 0.42f);
        b = sCurve(b, 0.42f);
        const float mid = 1.0f - (2.0f * ((luma > 0.5f) ? (luma - 0.5f) : (0.5f - luma)));
        r = clamp01(r - mid * 0.03f);
        g = clamp01(g + mid * 0.02f);
        b = clamp01(b + mid * 0.06f);
        break;
    }
    case ColorLUTPreset::Vivid: {
        const float sat = 1.24f;
        r = clamp01(luma + (r - luma) * sat);
        g = clamp01(luma + (g - luma) * sat);
        b = clamp01(luma + (b - luma) * sat);
        r = sCurve(r, 0.16f);
        g = sCurve(g, 0.16f);
        b = sCurve(b, 0.16f);
        break;
    }
    case ColorLUTPreset::Neutral:
    default:
        break;
    }

    outRGBA[0] = static_cast<uint8_t>(clamp01(r) * 255.0f + 0.5f);
    outRGBA[1] = static_cast<uint8_t>(clamp01(g) * 255.0f + 0.5f);
    outRGBA[2] = static_cast<uint8_t>(clamp01(b) * 255.0f + 0.5f);
    outRGBA[3] = 255u;
}

/**
 * @brief Carga una textura 2D cocinada (.wtex: RGBA8, BC1, BC3 o BC5) desde memoria alineada en MEM2.
 *
 * Configura la superficie Latte GX2, alinea en MemoryManager(MemoryTag::Texture),
 * realiza flush DMA con GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE) e inicializa registros HW.
 * @param data Puntero al payload binario .wtex en memoria.
 * @param size Tamaño en bytes del payload.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la textura se cargó e inicializó correctamente.
 */
[[nodiscard]] bool LoadCookedTextureFromMemory(const uint8_t* data,
                                               size_t size,
                                               GX2Texture& outTex,
                                               const char* debugLabel = "CookedTex") noexcept;

/**
 * @brief Carga una textura 2D cocinada (.wtex) desde archivo via AssetManager.
 * @param filepath Ruta del archivo .wtex.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el archivo se leyó y la textura se inicializó correctamente.
 */
[[nodiscard]] bool LoadCookedTextureFromFile(std::string_view filepath,
                                             GX2Texture& outTex,
                                             const char* debugLabel = "CookedTex") noexcept;

/**
 * @brief Decodifica un bloque BC5 (16 bytes: 8B canal X + 8B canal Y) a 16 píxeles RGBA8 reconstruyendo Z (RTR4 Cap. 6.2).
 * @param blk Bloque BC5 comprimido de 16 bytes.
 * @param outBlockRGBA Búfer de salida de 64 bytes (4x4 píxeles RGBA8).
 */
inline void DecodeBC5BlockToRGBA8(const uint8_t blk[16], uint8_t outBlockRGBA[64]) noexcept {
    auto decodeBC4 = [](const uint8_t sub[8], uint8_t outVals[16]) noexcept {
        const uint8_t a0 = sub[0];
        const uint8_t a1 = sub[1];
        uint8_t lut[8]{};
        lut[0] = a0;
        lut[1] = a1;
        if (a0 > a1) {
            lut[2] = static_cast<uint8_t>((6u * a0 + 1u * a1 + 3u) / 7u);
            lut[3] = static_cast<uint8_t>((5u * a0 + 2u * a1 + 3u) / 7u);
            lut[4] = static_cast<uint8_t>((4u * a0 + 3u * a1 + 3u) / 7u);
            lut[5] = static_cast<uint8_t>((3u * a0 + 4u * a1 + 3u) / 7u);
            lut[6] = static_cast<uint8_t>((2u * a0 + 5u * a1 + 3u) / 7u);
            lut[7] = static_cast<uint8_t>((1u * a0 + 6u * a1 + 3u) / 7u);
        } else {
            lut[2] = static_cast<uint8_t>((4u * a0 + 1u * a1 + 2u) / 5u);
            lut[3] = static_cast<uint8_t>((3u * a0 + 2u * a1 + 2u) / 5u);
            lut[4] = static_cast<uint8_t>((2u * a0 + 3u * a1 + 2u) / 5u);
            lut[5] = static_cast<uint8_t>((1u * a0 + 4u * a1 + 2u) / 5u);
            lut[6] = 0u;
            lut[7] = 255u;
        }
        uint64_t bits = 0u;
        for (uint32_t i = 0u; i < 6u; ++i) {
            bits |= (static_cast<uint64_t>(sub[2u + i]) << (8u * i));
        }
        for (uint32_t i = 0u; i < 16u; ++i) {
            outVals[i] = lut[static_cast<uint32_t>((bits >> (3u * i)) & 0x7ULL)];
        }
    };

    uint8_t xVals[16]{};
    uint8_t yVals[16]{};
    decodeBC4(blk, xVals);
    decodeBC4(blk + 8, yVals);

    for (uint32_t i = 0u; i < 16u; ++i) {
        const float nx = (static_cast<float>(xVals[i]) / 255.0f) * 2.0f - 1.0f;
        const float ny = (static_cast<float>(yVals[i]) / 255.0f) * 2.0f - 1.0f;
        const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
        const float zEnc = std::clamp(nz * 0.5f + 0.5f, 0.0f, 1.0f);
        outBlockRGBA[i * 4u + 0u] = xVals[i];
        outBlockRGBA[i * 4u + 1u] = yVals[i];
        outBlockRGBA[i * 4u + 2u] = static_cast<uint8_t>(zEnc * 255.0f + 0.5f);
        outBlockRGBA[i * 4u + 3u] = 255u;
    }
}

/**
 * @brief Decodifica un nivel completo de .wtex (fmtCode: 1=RGBA8, 2=BC1, 3=BC3, 4=BC5) a buffer RGBA8 con pitch dado.
 * @param srcCursor Puntero al inicio de los datos del nivel en .wtex.
 * @param width Ancho del nivel en píxeles.
 * @param height Alto del nivel en píxeles.
 * @param fmtCode Código de formato .wtex (1=RGBA8, 2=BC1, 3=BC3, 4=BC5).
 * @param dstImage Búfer destino RGBA8.
 * @param pitchBytes Paso entre filas en bytes del búfer destino.
 */
inline void DecodeWtexLevelToRGBA8(const uint8_t* srcCursor,
                                   uint32_t width,
                                   uint32_t height,
                                   uint32_t fmtCode,
                                   uint8_t* dstImage,
                                   uint32_t pitchBytes) noexcept {
    if (!srcCursor || !dstImage || width == 0u || height == 0u) return;

    if (fmtCode <= 1u) {
        const uint32_t rowBytes = width * 4u;
        for (uint32_t y = 0u; y < height; ++y) {
            std::memcpy(dstImage + static_cast<size_t>(y) * pitchBytes,
                        srcCursor + static_cast<size_t>(y) * rowBytes,
                        rowBytes);
        }
        return;
    }

    const uint32_t bw = (width + 3u) >> 2u;
    const uint32_t bh = (height + 3u) >> 2u;
    const uint32_t blockBytes = (fmtCode == 2u) ? 8u : 16u;
    const uint8_t* blkPtr = srcCursor;

    if (fmtCode == 4u) {
        uint8_t blkRGBA[64]{};
        for (uint32_t by = 0u; by < bh; ++by) {
            const uint32_t y0 = by * 4u;
            for (uint32_t bx = 0u; bx < bw; ++bx) {
                const uint32_t x0 = bx * 4u;
                DecodeBC5BlockToRGBA8(blkPtr, blkRGBA);
                for (uint32_t dy = 0u; dy < 4u; ++dy) {
                    const uint32_t py = y0 + dy;
                    if (py >= height) break;
                    uint8_t* dstRow = dstImage + static_cast<size_t>(py) * pitchBytes;
                    for (uint32_t dx = 0u; dx < 4u; ++dx) {
                        const uint32_t px = x0 + dx;
                        if (px >= width) break;
                        std::memcpy(dstRow + static_cast<size_t>(px) * 4u,
                                    &blkRGBA[(dy * 4u + dx) * 4u], 4u);
                    }
                }
                blkPtr += 16u;
            }
        }
        return;
    }

    const bool isBC3 = (fmtCode == 3u);
    for (uint32_t by = 0u; by < bh; ++by) {
        const uint32_t y0 = by * 4u;
        for (uint32_t bx = 0u; bx < bw; ++bx) {
            const uint32_t x0 = bx * 4u;

            uint8_t aLut[8] = {255u, 255u, 255u, 255u, 255u, 255u, 255u, 255u};
            uint64_t alphaBits = 0u;
            const uint8_t* colorBlk = blkPtr;

            if (isBC3) {
                const uint8_t a0 = blkPtr[0];
                const uint8_t a1 = blkPtr[1];
                aLut[0] = a0;
                aLut[1] = a1;
                if (a0 > a1) {
                    aLut[2] = static_cast<uint8_t>((6u * a0 + 1u * a1 + 3u) / 7u);
                    aLut[3] = static_cast<uint8_t>((5u * a0 + 2u * a1 + 3u) / 7u);
                    aLut[4] = static_cast<uint8_t>((4u * a0 + 3u * a1 + 3u) / 7u);
                    aLut[5] = static_cast<uint8_t>((3u * a0 + 4u * a1 + 3u) / 7u);
                    aLut[6] = static_cast<uint8_t>((2u * a0 + 5u * a1 + 3u) / 7u);
                    aLut[7] = static_cast<uint8_t>((1u * a0 + 6u * a1 + 3u) / 7u);
                } else {
                    aLut[2] = static_cast<uint8_t>((4u * a0 + 1u * a1 + 2u) / 5u);
                    aLut[3] = static_cast<uint8_t>((3u * a0 + 2u * a1 + 2u) / 5u);
                    aLut[4] = static_cast<uint8_t>((2u * a0 + 3u * a1 + 2u) / 5u);
                    aLut[5] = static_cast<uint8_t>((1u * a0 + 4u * a1 + 2u) / 5u);
                    aLut[6] = 0u;
                    aLut[7] = 255u;
                }
                for (uint32_t ab = 0u; ab < 6u; ++ab) {
                    alphaBits |= (static_cast<uint64_t>(blkPtr[2u + ab]) << (8u * ab));
                }
                colorBlk = blkPtr + 8u;
            }

            const uint16_t c0 = static_cast<uint16_t>(colorBlk[0]) |
                                static_cast<uint16_t>(static_cast<uint16_t>(colorBlk[1]) << 8u);
            const uint16_t c1 = static_cast<uint16_t>(colorBlk[2]) |
                                static_cast<uint16_t>(static_cast<uint16_t>(colorBlk[3]) << 8u);

            const uint32_t r0 = (((c0 >> 11u) & 0x1Fu) * 527u + 23u) >> 6u;
            const uint32_t g0 = (((c0 >>  5u) & 0x3Fu) * 259u + 33u) >> 6u;
            const uint32_t b0 = (( c0         & 0x1Fu) * 527u + 23u) >> 6u;

            const uint32_t r1 = (((c1 >> 11u) & 0x1Fu) * 527u + 23u) >> 6u;
            const uint32_t g1 = (((c1 >>  5u) & 0x3Fu) * 259u + 33u) >> 6u;
            const uint32_t b1 = (( c1         & 0x1Fu) * 527u + 23u) >> 6u;

            uint8_t pal[4][4]{};
            pal[0][0] = static_cast<uint8_t>(r0); pal[0][1] = static_cast<uint8_t>(g0);
            pal[0][2] = static_cast<uint8_t>(b0); pal[0][3] = 255u;

            pal[1][0] = static_cast<uint8_t>(r1); pal[1][1] = static_cast<uint8_t>(g1);
            pal[1][2] = static_cast<uint8_t>(b1); pal[1][3] = 255u;

            if (c0 > c1 || isBC3) {
                pal[2][0] = static_cast<uint8_t>((2u * r0 + r1 + 1u) / 3u);
                pal[2][1] = static_cast<uint8_t>((2u * g0 + g1 + 1u) / 3u);
                pal[2][2] = static_cast<uint8_t>((2u * b0 + b1 + 1u) / 3u);
                pal[2][3] = 255u;

                pal[3][0] = static_cast<uint8_t>((r0 + 2u * r1 + 1u) / 3u);
                pal[3][1] = static_cast<uint8_t>((g0 + 2u * g1 + 1u) / 3u);
                pal[3][2] = static_cast<uint8_t>((b0 + 2u * b1 + 1u) / 3u);
                pal[3][3] = 255u;
            } else {
                pal[2][0] = static_cast<uint8_t>((r0 + r1) >> 1u);
                pal[2][1] = static_cast<uint8_t>((g0 + g1) >> 1u);
                pal[2][2] = static_cast<uint8_t>((b0 + b1) >> 1u);
                pal[2][3] = 255u;

                pal[3][0] = 0u; pal[3][1] = 0u; pal[3][2] = 0u; pal[3][3] = 0u;
            }

            const uint32_t cBits = static_cast<uint32_t>(colorBlk[4]) |
                                  (static_cast<uint32_t>(colorBlk[5]) << 8u) |
                                  (static_cast<uint32_t>(colorBlk[6]) << 16u) |
                                  (static_cast<uint32_t>(colorBlk[7]) << 24u);

            for (uint32_t dy = 0u; dy < 4u; ++dy) {
                const uint32_t py = y0 + dy;
                if (py >= height) break;
                uint8_t* dstRow = dstImage + static_cast<size_t>(py) * pitchBytes;
                for (uint32_t dx = 0u; dx < 4u; ++dx) {
                    const uint32_t px = x0 + dx;
                    if (px >= width) break;
                    const uint32_t idx = dy * 4u + dx;
                    const uint32_t cCode = (cBits >> (2u * idx)) & 0x3u;
                    uint8_t* outPx = dstRow + static_cast<size_t>(px) * 4u;
                    outPx[0] = pal[cCode][0];
                    outPx[1] = pal[cCode][1];
                    outPx[2] = pal[cCode][2];
                    outPx[3] = isBC3
                        ? aLut[static_cast<uint32_t>((alphaBits >> (3u * idx)) & 0x7ULL)]
                        : pal[cCode][3];
                }
            }

            blkPtr += blockBytes;
        }
    }
}

/**
 * @brief Genera en memoria un payload .wtex BC5 (fmtCode=4) con cadena de mipmaps hasta 4x4 y lo carga via LoadCookedTextureFromMemory.
 * @param outTex Textura GX2 destino a inicializar.
 * @param size Dimensión cuadrada potencia de 2 (16..256).
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la textura normal BC5 se generó y cargó correctamente.
 */
[[nodiscard]] inline bool CreateProceduralBC5NormalTexture(GX2Texture& outTex,
                                                           uint32_t size = 64u,
                                                           const char* debugLabel = "ProcBC5NormTex") noexcept {
    if (size < 16u || size > 256u || (size & (size - 1u)) != 0u) {
        return false;
    }

    uint32_t mipCount = 0u;
    size_t payloadBytes = 0u;
    for (uint32_t dim = size; dim >= 4u && mipCount < 10u; dim >>= 1u) {
        const uint32_t bw = (dim + 3u) >> 2u;
        payloadBytes += static_cast<size_t>(bw) * static_cast<size_t>(bw) * 16u;
        ++mipCount;
    }
    if (mipCount < 2u || payloadBytes == 0u) {
        return false;
    }

    const size_t totalBytes = 16u + payloadBytes;
    std::unique_ptr<uint8_t[]> wtexBuf(new (std::nothrow) uint8_t[totalBytes]());
    if (!wtexBuf) {
        return false;
    }

    auto writeBE32 = [](uint8_t* p, uint32_t v) noexcept {
        p[0] = static_cast<uint8_t>((v >> 24u) & 0xFFu);
        p[1] = static_cast<uint8_t>((v >> 16u) & 0xFFu);
        p[2] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
        p[3] = static_cast<uint8_t>(v & 0xFFu);
    };

    writeBE32(wtexBuf.get() + 0u, 0x57544558u); // 'WTEX'
    writeBE32(wtexBuf.get() + 4u, size);
    writeBE32(wtexBuf.get() + 8u, size);
    writeBE32(wtexBuf.get() + 12u, (4u << 16u) | mipCount); // fmtCode = 4 (BC5)

    auto encodeBC4SubBlock = [](const uint8_t vals[16], uint8_t outSub[8]) noexcept {
        uint8_t minV = 255u;
        uint8_t maxV = 0u;
        for (uint32_t i = 0u; i < 16u; ++i) {
            if (vals[i] < minV) minV = vals[i];
            if (vals[i] > maxV) maxV = vals[i];
        }
        outSub[0] = maxV;
        outSub[1] = minV;
        uint64_t bits = 0u;
        if (maxV > minV) {
            uint8_t lut[8]{};
            lut[0] = maxV;
            lut[1] = minV;
            for (uint32_t k = 2u; k < 8u; ++k) {
                lut[k] = static_cast<uint8_t>(((8u - k) * maxV + (k - 1u) * minV + 3u) / 7u);
            }
            for (uint32_t i = 0u; i < 16u; ++i) {
                uint32_t bestIdx = 0u;
                uint32_t bestErr = 256u;
                for (uint32_t k = 0u; k < 8u; ++k) {
                    const uint32_t err = (vals[i] > lut[k]) ? (vals[i] - lut[k]) : (lut[k] - vals[i]);
                    if (err < bestErr) {
                        bestErr = err;
                        bestIdx = k;
                    }
                }
                bits |= (static_cast<uint64_t>(bestIdx) << (3u * i));
            }
        }
        for (uint32_t i = 0u; i < 6u; ++i) {
            outSub[2u + i] = static_cast<uint8_t>((bits >> (8u * i)) & 0xFFu);
        }
    };

    size_t cursor = 16u;
    uint32_t dim = size;
    for (uint32_t m = 0u; m < mipCount; ++m) {
        const uint32_t bw = (dim + 3u) >> 2u;
        const float invDim = 1.0f / static_cast<float>(dim);
        for (uint32_t by = 0u; by < bw; ++by) {
            for (uint32_t bx = 0u; bx < bw; ++bx) {
                uint8_t xVals[16]{};
                uint8_t yVals[16]{};
                for (uint32_t dy = 0u; dy < 4u; ++dy) {
                    for (uint32_t dx = 0u; dx < 4u; ++dx) {
                        const float u = (static_cast<float>(bx * 4u + dx) + 0.5f) * invDim;
                        const float v = (static_cast<float>(by * 4u + dy) + 0.5f) * invDim;
                        const float nx = 0.48f * std::sin(u * 25.132741f);
                        const float ny = 0.48f * std::cos(v * 25.132741f);
                        xVals[dy * 4u + dx] = static_cast<uint8_t>(std::clamp(nx * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
                        yVals[dy * 4u + dx] = static_cast<uint8_t>(std::clamp(ny * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f);
                    }
                }
                encodeBC4SubBlock(xVals, wtexBuf.get() + cursor);
                encodeBC4SubBlock(yVals, wtexBuf.get() + cursor + 8u);
                cursor += 16u;
            }
        }
        dim >>= 1u;
    }

    return LoadCookedTextureFromMemory(wtexBuf.get(), totalBytes, outTex, debugLabel);
}

/**
 * @brief Crea una textura 2D sólida 4x4 (por defecto blanco 0xFFFFFFFF) como fallback neutral o tintado.
 * @param outTex Textura GX2 destino a inicializar.
 * @param rgba8Color Color sólido empaquetado en RGBA8.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la textura se creó correctamente.
 */
[[nodiscard]] bool CreateSolidColorTexture(GX2Texture& outTex,
                                           uint32_t rgba8Color = 0xFFFFFFFFu,
                                           const char* debugLabel = "SolidColorTex") noexcept;

/**
 * @brief Crea una textura 2D procedural de tablero (checkerboard) RGBA8 con cadena completa de Mipmaps en GX2.
 * @param outTex Textura destino inicializada en MEM2 (image + mipmaps alineados a >= 256B).
 * @param size Dimension potencia de 2 (ej. 64, 128, 256, 512).
 * @param checkerCells Cantidad de celdas por eje en el nivel base (ej. 8 o 16).
 * @param colorCodeMips Si es true, cada nivel de mipmap usa un tinte distinto para inspeccion visual de LOD/Trilinear/Aniso.
 * @param debugLabel Etiqueta de diagnostico en MemoryManager.
 * @return true si la textura procedural se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralMipmapCheckerTexture(GX2Texture& outTex,
                                                        uint32_t size = 256u,
                                                        uint32_t checkerCells = 8u,
                                                        bool colorCodeMips = false,
                                                        const char* debugLabel = "MipCheckerTex");

/**
 * @brief Crea una textura 2D procedural de relieve biselado (ladrillos/mampostería) RGBA8 con cadena completa de Mipmaps.
 * Ideal para validar Normal/Bump Mapping en espacio tangente (TBN) con luz rasante.
 * @param outTex Textura GX2 destino a inicializar.
 * @param size Dimensión cuadrada potencia de 2.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la textura de relieve se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralReliefTexture(GX2Texture& outTex,
                                                 uint32_t size = 256u,
                                                 const char* debugLabel = "ReliefBrickTex");

/**
 * @brief Carga un CubeMap ambiental de 6 caras (.wcube RGBA8) desde memoria.
 * @param data Puntero al payload binario .wcube en memoria.
 * @param size Tamaño en bytes del payload.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el cubemap se cargó correctamente.
 */
[[nodiscard]] bool LoadCookedCubeMapFromMemory(const uint8_t* data,
                                               size_t size,
                                               GX2Texture& outTex,
                                               const char* debugLabel = "CookedCubeMap") noexcept;

/**
 * @brief Carga un CubeMap ambiental (.wcube) desde archivo via AssetManager.
 * @param filepath Ruta del archivo .wcube.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el cubemap se cargó correctamente.
 */
[[nodiscard]] bool LoadCookedCubeMapFromFile(std::string_view filepath,
                                             GX2Texture& outTex,
                                             const char* debugLabel = "CookedCubeMap") noexcept;

/**
 * @brief Crea un CubeMap procedural de 6 caras (cielo azul, disco solar, horizonte cálido y mar/suelo)
 *        en memoria alineada GX2 para Skybox, IBL y pruebas autocontenidas (Suite G4 / Self-Test T13).
 * @param outTex Textura GX2 destino a inicializar.
 * @param faceSize Dimensión cuadrada de cada cara en píxeles.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el cubemap procedural se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralSkyCubeMap(GX2Texture& outTex,
                                              uint32_t faceSize = 128u,
                                              const char* debugLabel = "ProcSkyCube");

/**
 * @brief Crea un Atlas 2D 3x2 de 6 caras (+X,-X,+Y / -Y,+Z,-Z) en GX2_SURFACE_DIM_TEXTURE_2D
 *        para muestreo analítico SampleCubeAtlas() sin instrucción hardware R600 CUBE.
 * @param outTex Textura GX2 destino a inicializar.
 * @param faceSize Dimensión cuadrada de cada cara en píxeles.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el atlas 2D se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralSkyCubeAtlas(GX2Texture& outTex,
                                                uint32_t faceSize = 128u,
                                                const char* debugLabel = "ProcSkyAtlas");

/**
 * @brief Carga un .wcube de 6 caras desde memoria y lo empaqueta como Atlas 2D 3x2 (TEXTURE_2D).
 * @param data Puntero al payload binario .wcube en memoria.
 * @param size Tamaño en bytes del payload.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el atlas se cargó correctamente.
 */
[[nodiscard]] bool LoadCookedCubeMapAsAtlasFromMemory(const uint8_t* data,
                                                      size_t size,
                                                      GX2Texture& outTex,
                                                      const char* debugLabel = "CookedCubeAtlas") noexcept;

/**
 * @brief Carga un .wcube de 6 caras desde archivo via AssetManager y lo empaqueta como Atlas 2D 3x2.
 * @param filepath Ruta del archivo .wcube.
 * @param outTex Textura GX2 destino a inicializar.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el atlas se cargó correctamente.
 */
[[nodiscard]] bool LoadCookedCubeMapAsAtlasFromFile(std::string_view filepath,
                                                    GX2Texture& outTex,
                                                    const char* debugLabel = "CookedCubeAtlas") noexcept;

/**
 * @brief Crea una textura 2D procedural de celosía / follaje con canal Alpha binario (0/255)
 *        para validar Alpha-Cutout (discard) en GX2 (Suite G5 / Self-Test T17).
 * @param outTex Textura GX2 destino a inicializar.
 * @param size Dimensión cuadrada potencia de 2.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la textura alpha-cutout se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralAlphaCutoutTexture(GX2Texture& outTex,
                                                      uint32_t size = 128u,
                                                      const char* debugLabel = "AlphaCutoutTex");

/**
 * @brief Evalúa un texel (scale, bias) de la BRDF Integration LUT Split-Sum (GGX + Smith-Schlick IBL, RTR4 Cap. 10.5).
 * @param nDotV Producto punto normal-vista en (0..1].
 * @param roughness Rugosidad superficial en [0.02..1].
 * @param sampleCount Número de muestras de integración Monte Carlo.
 * @param outScale Factor de escala resultante para F0.
 * @param outBias Término de sesgo resultante.
 */
inline void EvaluateBRDFLUTTexel(float nDotV,
                                 float roughness,
                                 uint32_t sampleCount,
                                 float& outScale,
                                 float& outBias) noexcept {
    nDotV = std::clamp(nDotV, 0.001f, 1.0f);
    roughness = std::clamp(roughness, 0.02f, 1.0f);
    const uint32_t nSamples = (sampleCount > 0u) ? sampleCount : 1u;

    const float vX = std::sqrt(std::max(0.0f, 1.0f - nDotV * nDotV));
    const float vZ = nDotV;

    const float a = roughness * roughness;
    const float a2 = a * a;
    const float k = (roughness * roughness) * 0.5f;
    const float inv1mK = 1.0f - k;
    const float gV = nDotV / (nDotV * inv1mK + k);

    auto radicalInverseVdC = [](uint32_t bits) noexcept -> float {
        bits = (bits << 16u) | (bits >> 16u);
        bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
        bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
        bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
        bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
        return static_cast<float>(bits) * 2.3283064365386963e-10f;
    };

    float sumA = 0.0f;
    float sumB = 0.0f;
    const float invSamples = 1.0f / static_cast<float>(nSamples);

    for (uint32_t i = 0u; i < nSamples; ++i) {
        const float xiX = static_cast<float>(i) * invSamples;
        const float xiY = radicalInverseVdC(i);

        const float phi = 6.28318530718f * xiX;
        const float cosTheta = std::sqrt(std::max(0.0f, (1.0f - xiY) / (1.0f + (a2 - 1.0f) * xiY)));
        const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));

        const float hX = std::cos(phi) * sinTheta;
        const float hY = std::sin(phi) * sinTheta;
        const float hZ = cosTheta;

        const float vDotH = vX * hX + vZ * hZ;
        const float lZ = 2.0f * vDotH * hZ - vZ;

        if (lZ > 0.0f) {
            const float nDotH = std::max(hZ, 0.0f);
            const float vDotHPos = std::max(vDotH, 0.0f);
            const float gL = lZ / (lZ * inv1mK + k);
            const float g = gV * gL;
            const float gVis = (g * vDotHPos) / std::max(nDotH * nDotV, 1e-5f);
            const float oneMinusVH = 1.0f - vDotHPos;
            const float fc2 = oneMinusVH * oneMinusVH;
            const float fc = fc2 * fc2 * oneMinusVH;

            sumA += (1.0f - fc) * gVis;
            sumB += fc * gVis;
        }
    }

    outScale = std::clamp(sumA * invSamples, 0.0f, 1.0f);
    outBias  = std::clamp(sumB * invSamples, 0.0f, 1.0f);
}

/**
 * @brief Crea una textura 2D LUT 256x16 RGBA8 (16 slices de 16x16 desenrollados en X) para Color Grading 3D (RTR4 Cap. 8.2).
 * @param outTex Textura GX2 destino a inicializar.
 * @param preset Preset de gradación de color.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la LUT de color se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralColorLUT(GX2Texture& outTex,
                                            ColorLUTPreset preset = ColorLUTPreset::Neutral,
                                            const char* debugLabel = "ColorLUT256x16") noexcept;

/**
 * @brief Crea una textura 2D BRDF Integration LUT (R=scale, G=bias) para Specular IBL Split-Sum (RTR4 Cap. 10.5).
 * @param outTex Textura GX2 destino a inicializar.
 * @param size Dimensión cuadrada de la LUT en píxeles.
 * @param sampleCount Número de muestras por texel.
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si la BRDF LUT se creó correctamente.
 */
[[nodiscard]] bool CreateProceduralBRDFLUT(GX2Texture& outTex,
                                           uint32_t size = 64u,
                                           uint32_t sampleCount = 64u,
                                           const char* debugLabel = "BRDFLUT") noexcept;

/**
 * @brief Parámetros del cielo dinámico para actualización del atlas cúbico IBL 3x2.
 */
struct DynamicSkyAtlasParams {
    Point3D sunDir{0.4f, 0.6f, 0.7f};       ///< Dirección unitaria hacia el sol o luna.
    Point3D zenithColor{0.20f, 0.45f, 0.85f};///< Color RGB lineal del cenit.
    Point3D horizonColor{0.70f, 0.82f, 0.96f};///< Color RGB lineal del horizonte.
    Point3D groundColor{0.22f, 0.24f, 0.22f};///< Color RGB lineal del suelo/hemisferio inferior.
    float sunIntensity{1.4f};               ///< Intensidad del disco y halo solar.
    float cloudAmount{0.2f};                ///< Factor de cobertura nubosa/difusión [0..1].
};

/**
 * @brief Crea un atlas 2D 3x2 RGBA8 dinámico para actualización rápida de reflejos IBL en tiempo real.
 * @param outTex Textura GX2 destino a inicializar.
 * @param faceSize Dimensión cuadrada de cada cara en píxeles (ej. 32).
 * @param debugLabel Etiqueta de diagnóstico para MemoryManager.
 * @return true si el atlas se creó correctamente.
 */
[[nodiscard]] bool CreateDynamicSkyCubeAtlas(GX2Texture& outTex,
                                             uint32_t faceSize = 32u,
                                             const char* debugLabel = "DynSkyAtlas") noexcept;

/**
 * @brief Actualiza una sola cara (0..5) del atlas dinámico de cielo sin asignaciones en heap.
 * @param atlasTex Textura atlas 3x2 previamente creada con CreateDynamicSkyCubeAtlas.
 * @param faceIndex Índice de cara en [0, 5].
 * @param params Parámetros de iluminación y gradiente atmosférico actual.
 * @return true si la cara fue actualizada correctamente.
 */
bool UpdateDynamicSkyCubeAtlasFace(GX2Texture& atlasTex,
                                   uint32_t faceIndex,
                                   const DynamicSkyAtlasParams& params) noexcept;

/**
 * @brief Actualiza las 6 caras del atlas dinámico de cielo (útil en init o teletransporte de bioma).
 * @param atlasTex Textura atlas 3x2 previamente creada.
 * @param params Parámetros atmosféricos.
 * @return true si todas las caras se actualizaron.
 */
inline bool UpdateDynamicSkyCubeAtlasAll(GX2Texture& atlasTex,
                                         const DynamicSkyAtlasParams& params) noexcept {
    bool ok = true;
    for (uint32_t f = 0u; f < 6u; ++f) {
        ok = UpdateDynamicSkyCubeAtlasFace(atlasTex, f, params) && ok;
    }
    return ok;
}

/**
 * @brief Libera de forma segura los búferes image/mipmaps de una GX2Texture asignada en MemoryManager.
 * @param tex Textura GX2 cuyos recursos se liberarán.
 * @note El llamador debe asegurar que la GPU terminó su uso (p. ej. tras GX2DrawDone()).
 */
void DestroyTexture(GX2Texture& tex) noexcept;

} // namespace Neleo::Graphics::TextureLoaderGX2
