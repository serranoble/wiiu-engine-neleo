#pragma once

/**
 * @file TilemapRenderSystem.hpp
 * @ingroup engine_graphics
 * @brief Sistema de renderizado de mapas de tiles 2D con frustum culling O(visible).
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TilemapComponent.hpp"
#include "Graphics/2D/Camera2D.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Sistema Zero-Alloc que recorta y emite los tiles visibles contra Camera2D.
 */
class TilemapRenderSystem {
public:
    /**
     * @brief Emite únicamente los tiles visibles dentro del frustum 2D de la cámara.
     * @param map Datos del mapa de tiles.
     * @param camera Cámara 2D activa.
     * @param batch Lote de sprites destino.
     * @return Número de tiles emitidos.
     */
    static uint32_t Render(const Tilemap2DData& map,
                           const Camera2D& camera,
                           SpriteBatch2D& batch) noexcept {
        if (!map.atlas || map.width == 0u || map.height == 0u) {
            return 0u;
        }

        const Rect2D vis = camera.GetVisibleWorldBounds();
        const int32_t minTx = std::max<int32_t>(
            0, static_cast<int32_t>(std::floor((vis.x - map.originX) / map.tileWidth)));
        const int32_t minTy = std::max<int32_t>(
            0, static_cast<int32_t>(std::floor((vis.y - map.originY) / map.tileHeight)));
        const int32_t maxTx = std::min<int32_t>(
            static_cast<int32_t>(map.width) - 1,
            static_cast<int32_t>(std::floor((vis.x + vis.w - map.originX) / map.tileWidth)));
        const int32_t maxTy = std::min<int32_t>(
            static_cast<int32_t>(map.height) - 1,
            static_cast<int32_t>(std::floor((vis.y + vis.h - map.originY) / map.tileHeight)));

        if (minTx > maxTx || minTy > maxTy) {
            return 0u;
        }

        uint32_t emitted = 0u;
        for (int32_t ty = minTy; ty <= maxTy; ++ty) {
            const float worldY = map.originY + (static_cast<float>(ty) + 0.5f) * map.tileHeight;
            for (int32_t tx = minTx; tx <= maxTx; ++tx) {
                const uint32_t idx = static_cast<uint32_t>(ty) * map.width + static_cast<uint32_t>(tx);
                uint16_t regionIdx = map.tiles[idx];
                if (regionIdx == Tilemap2DData::EMPTY_TILE) {
                    continue;
                }
                if ((map.flags[idx] & TILE_ANIMATED) != 0u) {
                    regionIdx = static_cast<uint16_t>(regionIdx + map.animFrameOffset);
                }

                const float worldX = map.originX + (static_cast<float>(tx) + 0.5f) * map.tileWidth;
                batch.DrawRegion(*map.atlas,
                                 regionIdx,
                                 worldX,
                                 worldY,
                                 map.tileWidth,
                                 map.tileHeight,
                                 0.0f,
                                 ColorRGBA{255, 255, 255, 255},
                                 map.sortingLayer,
                                 map.orderInLayer);
                ++emitted;
            }
        }
        return emitted;
    }

    /**
     * @brief Renderiza todos los TilemapComponent visibles del mundo ECS.
     * @param world Mundo ECS.
     * @param camera Cámara 2D activa.
     * @param batch Lote de sprites destino.
     * @return Total de tiles emitidos.
     */
    static uint32_t RenderAll(ECSWorld& world,
                              const Camera2D& camera,
                              SpriteBatch2D& batch) noexcept {
        uint32_t total = 0u;
        world.ForEach<TilemapComponent>(
            [&](Entity, TilemapComponent& tm) noexcept {
                if (tm.visible && tm.data != nullptr) {
                    total += Render(*tm.data, camera, batch);
                }
            });
        return total;
    }
};

} // namespace Neleo
