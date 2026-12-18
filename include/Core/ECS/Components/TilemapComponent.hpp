#pragma once

/**
 * @file TilemapComponent.hpp
 * @ingroup engine_core
 * @brief Estructuras de datos y componente ECS ligero para mapas de tiles 2D.
 */

#include <array>
#include <cstdint>

namespace Neleo {

class TextureAtlas2D;

/**
 * @brief Banderas de comportamiento y colisión por celda de un mapa de tiles 2D.
 */
enum TileFlags2D : uint8_t {
    TILE_NONE     = 0u,      ///< Celda transitable sin colisión ni efectos.
    TILE_SOLID    = 1u << 0, ///< Celda sólida bloqueante en las 4 direcciones.
    TILE_ONE_WAY  = 1u << 1, ///< Plataforma atravesable desde abajo.
    TILE_HAZARD   = 1u << 2, ///< Celda peligrosa (daño o reinicio).
    TILE_ANIMATED = 1u << 3  ///< Celda con animación cíclica de fotogramas.
};

/**
 * @brief Almacenamiento fijo Zero-Alloc de un mapa de tiles 2D (hasta 64x32 celdas).
 *
 * Separado de TilemapComponent para mantener el pool ECS ligero.
 */
struct Tilemap2DData {
    static constexpr uint32_t MAX_TILEMAP_WIDTH  = 64u;  ///< Ancho máximo en celdas.
    static constexpr uint32_t MAX_TILEMAP_HEIGHT = 32u;  ///< Alto máximo en celdas.
    static constexpr uint32_t MAX_TILES          = MAX_TILEMAP_WIDTH * MAX_TILEMAP_HEIGHT; ///< Capacidad total de celdas.
    static constexpr uint16_t EMPTY_TILE         = 0xFFFFu; ///< Índice centinela para celda vacía.

    const TextureAtlas2D* atlas{nullptr}; ///< Atlas de texturas del tileset.
    uint32_t width{0u};                   ///< Ancho activo del mapa en celdas.
    uint32_t height{0u};                  ///< Alto activo del mapa en celdas.
    float tileWidth{32.0f};               ///< Ancho de cada celda en unidades de mundo.
    float tileHeight{32.0f};              ///< Alto de cada celda en unidades de mundo.
    float originX{0.0f};                  ///< Coordenada X de origen del mapa en mundo.
    float originY{0.0f};                  ///< Coordenada Y de origen del mapa en mundo.
    int8_t sortingLayer{-10};             ///< Capa de ordenamiento de renderizado.
    int16_t orderInLayer{0};              ///< Orden relativo dentro de la capa.
    uint32_t animFrameOffset{0u};         ///< Desplazamiento actual de fotograma para tiles animados.
    float animTimer{0.0f};                ///< Temporizador acumulado para animación de tiles.
    float animFps{6.0f};                  ///< Velocidad de animación de tiles en FPS.
    uint32_t animFrameCount{2u};          ///< Número de fotogramas de los tiles animados.
    std::array<uint16_t, MAX_TILES> tiles{}; ///< Índices de región en el atlas por celda.
    std::array<uint8_t, MAX_TILES> flags{};  ///< Banderas TileFlags2D por celda.

    /**
     * @brief Inicializa el mapa de tiles con dimensiones y tileset.
     * @param w Ancho en celdas (acotado a MAX_TILEMAP_WIDTH).
     * @param h Alto en celdas (acotado a MAX_TILEMAP_HEIGHT).
     * @param tileW Ancho de cada celda en unidades de mundo.
     * @param tileH Alto de cada celda en unidades de mundo.
     * @param tileset Atlas de texturas asociado.
     */
    void Init(uint32_t w,
              uint32_t h,
              float tileW,
              float tileH,
              const TextureAtlas2D* tileset) noexcept {
        width = (w <= MAX_TILEMAP_WIDTH) ? w : MAX_TILEMAP_WIDTH;
        height = (h <= MAX_TILEMAP_HEIGHT) ? h : MAX_TILEMAP_HEIGHT;
        tileWidth = (tileW > 1.0f) ? tileW : 32.0f;
        tileHeight = (tileH > 1.0f) ? tileH : 32.0f;
        atlas = tileset;
        animFrameOffset = 0u;
        animTimer = 0.0f;
        tiles.fill(EMPTY_TILE);
        flags.fill(TILE_NONE);
    }

    /**
     * @brief Asigna un tile y sus banderas en la celda (tx, ty).
     * @param tx Coordenada X de la celda.
     * @param ty Coordenada Y de la celda.
     * @param regionIdx Índice de región del atlas o EMPTY_TILE.
     * @param tileFlags Banderas de propiedades del tile.
     */
    void SetTile(uint32_t tx, uint32_t ty, uint16_t regionIdx, uint8_t tileFlags = TILE_NONE) noexcept {
        if (tx >= width || ty >= height) {
            return;
        }
        const uint32_t idx = ty * width + tx;
        tiles[idx] = regionIdx;
        flags[idx] = tileFlags;
    }

    /**
     * @brief Obtiene el índice de región de la celda (tx, ty) o EMPTY_TILE si está fuera/vacía.
     * @param tx Coordenada X de la celda.
     * @param ty Coordenada Y de la celda.
     * @return Índice de región o EMPTY_TILE.
     */
    [[nodiscard]] uint16_t GetTile(uint32_t tx, uint32_t ty) const noexcept {
        if (tx >= width || ty >= height) {
            return EMPTY_TILE;
        }
        return tiles[ty * width + tx];
    }

    /**
     * @brief Obtiene las banderas de la celda (tx, ty).
     * @param tx Coordenada X de la celda.
     * @param ty Coordenada Y de la celda.
     * @return Máscara de banderas del tile o TILE_NONE si está fuera de rango.
     */
    [[nodiscard]] uint8_t GetFlags(uint32_t tx, uint32_t ty) const noexcept {
        if (tx >= width || ty >= height) {
            return TILE_NONE;
        }
        return flags[ty * width + tx];
    }

    /**
     * @brief Convierte coordenadas de mundo a coordenadas de celda (tx, ty).
     * @param wx Coordenada X en espacio de mundo.
     * @param wy Coordenada Y en espacio de mundo.
     * @param outTx Coordenada X de celda resultante.
     * @param outTy Coordenada Y de celda resultante.
     */
    void WorldToTile(float wx, float wy, int32_t& outTx, int32_t& outTy) const noexcept {
        const float lx = (wx - originX) / tileWidth;
        const float ly = (wy - originY) / tileHeight;
        outTx = static_cast<int32_t>((lx < 0.0f) ? (lx - 1.0f) : lx);
        outTy = static_cast<int32_t>((ly < 0.0f) ? (ly - 1.0f) : ly);
    }
};

/**
 * @brief Componente ECS ligero que referencia un Tilemap2DData.
 */
struct TilemapComponent {
    Tilemap2DData* data{nullptr}; ///< Puntero a los datos fijos del mapa de tiles.
    bool visible{true};           ///< true si el tilemap es visible para renderizado.
};

} // namespace Neleo
