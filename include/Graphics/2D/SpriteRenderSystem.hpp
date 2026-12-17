#pragma once

/**
 * @file SpriteRenderSystem.hpp
 * @ingroup engine_graphics
 * @brief Sistemas de renderizado 2D con frustum culling para sprites y capas de paralaje.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/Transform2DComponent.hpp"
#include "Core/ECS/Components/SpriteComponent.hpp"
#include "Core/ECS/Components/ParallaxLayerComponent.hpp"
#include "Graphics/2D/Camera2D.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Sistema Zero-Alloc para emisión de sprites ECS y fondos de paralaje en SpriteBatch2D.
 */
class SpriteRenderSystem {
public:
    /**
     * @brief Emite los sprites visibles dentro del frustum 2D de la cámara.
     * @param world Mundo ECS.
     * @param camera Cámara 2D activa.
     * @param batch Lote de sprites destino.
     * @return Número de sprites emitidos.
     */
    static uint32_t RenderSprites(ECSWorld& world,
                                  const Camera2D& camera,
                                  SpriteBatch2D& batch) noexcept {
        const Rect2D vis = camera.GetVisibleWorldBounds();
        uint32_t emitted = 0u;

        world.ForEach<Transform2DComponent, SpriteComponent>(
            [&](Entity, const Transform2DComponent& xf, const SpriteComponent& sp) noexcept {
                if (!sp.visible) {
                    return;
                }

                const float w = sp.width * std::abs(xf.scaleX);
                const float h = sp.height * std::abs(xf.scaleY);
                const float halfDiag = 0.5f * std::sqrt(w * w + h * h);
                const Rect2D spriteBounds{
                    xf.x - halfDiag,
                    xf.y - halfDiag,
                    halfDiag * 2.0f,
                    halfDiag * 2.0f
                };
                if (!vis.Intersects(spriteBounds)) {
                    return;
                }

                const BlendMode2D blend = static_cast<BlendMode2D>(sp.blendMode & 0x03u);
                if (sp.atlas != nullptr) {
                    batch.DrawRegion(*sp.atlas,
                                     sp.regionIndex,
                                     xf.x,
                                     xf.y,
                                     w,
                                     h,
                                     xf.rotationRad,
                                     sp.tint,
                                     sp.sortingLayer,
                                     sp.orderInLayer,
                                     blend,
                                     sp.flipX,
                                     sp.flipY);
                } else {
                    SpriteDrawDesc desc{};
                    desc.texture = sp.texture;
                    desc.x = xf.x;
                    desc.y = xf.y;
                    desc.w = w;
                    desc.h = h;
                    desc.pivotX = sp.pivotX;
                    desc.pivotY = sp.pivotY;
                    desc.rotationRad = xf.rotationRad;
                    desc.color = sp.tint;
                    desc.sortingLayer = sp.sortingLayer;
                    desc.orderInLayer = sp.orderInLayer;
                    desc.blendMode = blend;
                    desc.flipX = sp.flipX;
                    desc.flipY = sp.flipY;
                    batch.Draw(desc);
                }
                ++emitted;
            });

        return emitted;
    }

    /**
     * @brief Emite todas las capas de paralaje visibles cubriendo el viewport de la cámara.
     * @param world Mundo ECS.
     * @param camera Cámara 2D activa.
     * @param batch Lote de sprites destino.
     * @return Número de quads de paralaje emitidos.
     */
    static uint32_t RenderParallax(ECSWorld& world,
                                   const Camera2D& camera,
                                   SpriteBatch2D& batch) noexcept {
        const Rect2D vis = camera.GetVisibleWorldBounds();
        const float camX = camera.GetPositionX();
        const float camY = camera.GetPositionY();
        uint32_t emitted = 0u;

        world.ForEach<ParallaxLayerComponent>(
            [&](Entity, const ParallaxLayerComponent& layer) noexcept {
                if (!layer.visible || !layer.atlas || layer.tileWidth <= 1.0f || layer.tileHeight <= 1.0f) {
                    return;
                }

                const float baseX = layer.offsetX + camX * (1.0f - layer.scrollFactorX);
                const float baseY = layer.offsetY + camY * (1.0f - layer.scrollFactorY);

                const int32_t startCol = layer.repeatX
                    ? static_cast<int32_t>(std::floor((vis.x - baseX) / layer.tileWidth))
                    : 0;
                const int32_t endCol = layer.repeatX
                    ? static_cast<int32_t>(std::floor((vis.x + vis.w - baseX) / layer.tileWidth))
                    : 0;

                const int32_t startRow = layer.repeatY
                    ? static_cast<int32_t>(std::floor((vis.y - baseY) / layer.tileHeight))
                    : 0;
                const int32_t endRow = layer.repeatY
                    ? static_cast<int32_t>(std::floor((vis.y + vis.h - baseY) / layer.tileHeight))
                    : 0;

                for (int32_t r = startRow; r <= endRow; ++r) {
                    const float qy = baseY + (static_cast<float>(r) + 0.5f) * layer.tileHeight;
                    for (int32_t c = startCol; c <= endCol; ++c) {
                        const float qx = baseX + (static_cast<float>(c) + 0.5f) * layer.tileWidth;
                        batch.DrawRegion(*layer.atlas,
                                         layer.regionIndex,
                                         qx,
                                         qy,
                                         layer.tileWidth,
                                         layer.tileHeight,
                                         0.0f,
                                         layer.tint,
                                         layer.sortingLayer,
                                         layer.orderInLayer);
                        ++emitted;
                    }
                }
            });

        return emitted;
    }
};

} // namespace Neleo
