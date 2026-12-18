#pragma once

/**
 * @file TextureAtlas2D.hpp
 * @ingroup engine_graphics
 * @brief Atlas de texturas 2D con regiones UV, half-texel inset y soporte 9-slice.
 */

#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Modo de filtrado de textura para sprites 2D.
 */
enum class TextureFilter2D : uint8_t {
    Nearest  = 0, ///< Filtrado vecino más cercano (pixel art).
    Bilinear = 1  ///< Filtrado bilineal suave.
};

/**
 * @brief Descripción de una región rectangular dentro de un atlas de texturas 2D.
 */
struct SpriteRegion {
    float u0{0.0f};       ///< Coordenada U izquierda normalizada.
    float v0{0.0f};       ///< Coordenada V superior normalizada.
    float u1{1.0f};       ///< Coordenada U derecha normalizada.
    float v1{1.0f};       ///< Coordenada V inferior normalizada.
    uint16_t pixelW{0u};  ///< Ancho de la región en píxeles.
    uint16_t pixelH{0u};  ///< Alto de la región en píxeles.
    float pivotX{0.5f};   ///< Pivote horizontal normalizado [0..1].
    float pivotY{0.5f};   ///< Pivote vertical normalizado [0..1].
    uint32_t nameHash{0u};///< Hash FNV-1a del nombre de la región.
};

/**
 * @brief Márgenes en píxeles para renderizado escalable 9-slice (paneles, botones y plataformas).
 */
struct NineSliceBorders {
    float left{0.0f};   ///< Margen izquierdo en píxeles.
    float right{0.0f};  ///< Margen derecho en píxeles.
    float top{0.0f};    ///< Margen superior en píxeles.
    float bottom{0.0f}; ///< Margen inferior en píxeles.
};

/**
 * @brief Atlas de texturas 2D de capacidad fija y cero asignaciones en tiempo de ejecución.
 */
class TextureAtlas2D {
public:
    static constexpr uint32_t MAX_REGIONS = 256u; ///< Máximo de regiones por atlas.

    /**
     * @brief Inicializa el atlas con una textura base y sus dimensiones en píxeles.
     * @param tex Puntero a la textura GX2/GL.
     * @param texW Ancho de la textura en píxeles.
     * @param texH Alto de la textura en píxeles.
     * @param filter Modo de filtrado por defecto para las regiones del atlas.
     */
    void Init(const GX2Texture* tex,
              uint32_t texW,
              uint32_t texH,
              TextureFilter2D filter = TextureFilter2D::Nearest) noexcept {
        m_texture = tex;
        m_texWidth = (texW > 0u) ? texW : 1u;
        m_texHeight = (texH > 0u) ? texH : 1u;
        m_filter = filter;
        m_regionCount = 0u;
    }

    /**
     * @brief Registra una región rectangular en el atlas con soporte de half-texel inset anti-bleeding.
     * @param name Nombre identificador de la región.
     * @param px Coordenada X en píxeles dentro de la textura.
     * @param py Coordenada Y en píxeles dentro de la textura.
     * @param pw Ancho de la región en píxeles.
     * @param ph Alto de la región en píxeles.
     * @param halfTexelInset Si es true, aplica un recorte de 0.5 texel para evitar sangrado en bordes.
     * @param pivotX Pivote horizontal normalizado [0..1].
     * @param pivotY Pivote vertical normalizado [0..1].
     * @return Índice de la región registrada, o -1 si el atlas está lleno.
     */
    int32_t AddRegion(std::string_view name,
                      uint32_t px,
                      uint32_t py,
                      uint32_t pw,
                      uint32_t ph,
                      bool halfTexelInset = true,
                      float pivotX = 0.5f,
                      float pivotY = 0.5f) noexcept {
        if (m_regionCount >= MAX_REGIONS || pw == 0u || ph == 0u) {
            return -1;
        }

        const float invW = 1.0f / static_cast<float>(m_texWidth);
        const float invH = 1.0f / static_cast<float>(m_texHeight);
        const float inset = halfTexelInset ? 0.5f : 0.0f;

        SpriteRegion reg{};
        reg.u0 = (static_cast<float>(px) + inset) * invW;
        reg.v0 = (static_cast<float>(py) + inset) * invH;
        reg.u1 = (static_cast<float>(px + pw) - inset) * invW;
        reg.v1 = (static_cast<float>(py + ph) - inset) * invH;
        reg.pixelW = static_cast<uint16_t>(pw);
        reg.pixelH = static_cast<uint16_t>(ph);
        reg.pivotX = pivotX;
        reg.pivotY = pivotY;
        reg.nameHash = HashName(name);

        const uint32_t idx = m_regionCount++;
        m_regions[idx] = reg;
        return static_cast<int32_t>(idx);
    }

    /**
     * @brief Registra una cuadrícula uniforme de celdas (ideal para sprite sheets y tilesets).
     * @param cellW Ancho de cada celda en píxeles.
     * @param cellH Alto de cada celda en píxeles.
     * @param cols Número de columnas.
     * @param rows Número de filas.
     * @param paddingPx Separación en píxeles entre celdas.
     * @param halfTexelInset Si es true, aplica recorte de 0.5 texel.
     * @return Cantidad de regiones añadidas.
     */
    uint32_t AddUniformGrid(uint32_t cellW,
                            uint32_t cellH,
                            uint32_t cols,
                            uint32_t rows,
                            uint32_t paddingPx = 0u,
                            bool halfTexelInset = true) noexcept {
        uint32_t added = 0u;
        for (uint32_t r = 0u; r < rows; ++r) {
            for (uint32_t c = 0u; c < cols; ++c) {
                if (m_regionCount >= MAX_REGIONS) {
                    return added;
                }
                const uint32_t px = c * (cellW + paddingPx);
                const uint32_t py = r * (cellH + paddingPx);
                if (AddRegion({}, px, py, cellW, cellH, halfTexelInset, 0.5f, 0.5f) >= 0) {
                    ++added;
                }
            }
        }
        return added;
    }

    /**
     * @brief Obtiene una región por índice.
     * @param index Índice de la región.
     * @return Puntero a la región o nullptr si el índice es inválido.
     */
    [[nodiscard]] const SpriteRegion* GetRegion(uint32_t index) const noexcept {
        if (index >= m_regionCount) {
            return nullptr;
        }
        return &m_regions[index];
    }

    /**
     * @brief Busca una región por nombre mediante hash FNV-1a sin asignaciones dinámicas.
     * @param name Nombre de la región.
     * @return Índice de la región o -1 si no se encuentra.
     */
    [[nodiscard]] int32_t FindRegion(std::string_view name) const noexcept {
        if (name.empty()) {
            return -1;
        }
        const uint32_t targetHash = HashName(name);
        for (uint32_t i = 0u; i < m_regionCount; ++i) {
            if (m_regions[i].nameHash == targetHash) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }

    /** @brief Devuelve el puntero a la textura GX2 subyacente del atlas. @return Puntero constante a GX2Texture. */
    [[nodiscard]] const GX2Texture* GetTexture() const noexcept { return m_texture; }
    /** @brief Devuelve el ancho de la textura del atlas en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetTextureWidth() const noexcept { return m_texWidth; }
    /** @brief Devuelve el alto de la textura del atlas en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetTextureHeight() const noexcept { return m_texHeight; }
    /** @brief Devuelve el filtro de muestreo configurado para el atlas. @return Modo TextureFilter2D. */
    [[nodiscard]] TextureFilter2D GetFilter() const noexcept { return m_filter; }
    /** @brief Devuelve la cantidad de regiones registradas en el atlas. @return Número de regiones. */
    [[nodiscard]] uint32_t GetRegionCount() const noexcept { return m_regionCount; }

private:
    [[nodiscard]] static constexpr uint32_t HashName(std::string_view s) noexcept {
        uint32_t h = 2166136261u;
        for (char c : s) {
            h ^= static_cast<uint8_t>(c);
            h *= 16777619u;
        }
        return h;
    }

    const GX2Texture* m_texture{nullptr};
    uint32_t m_texWidth{1u};
    uint32_t m_texHeight{1u};
    TextureFilter2D m_filter{TextureFilter2D::Nearest};
    std::array<SpriteRegion, MAX_REGIONS> m_regions{};
    uint32_t m_regionCount{0u};
};

} // namespace Neleo
