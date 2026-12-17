#pragma once

/**
 * @file SpriteAnimationSystem.hpp
 * @ingroup engine_core
 * @brief Sistema de actualización de animaciones flipbook 2D y tiles animados.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/SpriteAnimatorComponent.hpp"
#include "Core/ECS/Components/SpriteComponent.hpp"
#include "Core/ECS/Components/TilemapComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema Zero-Alloc que avanza animaciones de sprites y tilemaps a frecuencia fija.
 */
class SpriteAnimationSystem {
public:
    /**
     * @brief Actualiza todos los SpriteAnimatorComponent activos y sincroniza SpriteComponent::regionIndex.
     * @param world Mundo ECS.
     * @param dt Paso de tiempo en segundos.
     */
    static void Update(ECSWorld& world, float dt) noexcept {
        if (dt <= 0.0f) {
            return;
        }

        world.ForEach<SpriteAnimatorComponent, SpriteComponent>(
            [dt](Entity, SpriteAnimatorComponent& anim, SpriteComponent& sprite) noexcept {
                anim.eventTriggeredThisStep = false;
                if (!anim.playing || anim.activeClip >= anim.clipCount) {
                    return;
                }

                const SpriteAnimClip& clip = anim.clips[anim.activeClip];
                if (clip.frameCount == 0u || clip.fps <= 0.0f) {
                    return;
                }

                if (clip.frameCount == 1u) {
                    anim.currentFrame = 0u;
                    sprite.regionIndex = clip.startRegion;
                    return;
                }

                const float frameDuration = 1.0f / clip.fps;
                anim.timer += dt;

                while (anim.timer >= frameDuration) {
                    anim.timer -= frameDuration;

                    if (clip.mode == SpriteAnimPlaybackMode::Loop) {
                        anim.currentFrame = (anim.currentFrame + 1u) % clip.frameCount;
                    } else if (clip.mode == SpriteAnimPlaybackMode::Once) {
                        if (anim.currentFrame + 1u < clip.frameCount) {
                            ++anim.currentFrame;
                        } else {
                            anim.playing = false;
                            anim.finished = true;
                            anim.timer = 0.0f;
                            break;
                        }
                    } else { // PingPong
                        if (anim.direction >= 0) {
                            if (anim.currentFrame + 1u < clip.frameCount) {
                                ++anim.currentFrame;
                            } else {
                                anim.direction = -1;
                                if (anim.currentFrame > 0u) {
                                    --anim.currentFrame;
                                }
                            }
                        } else {
                            if (anim.currentFrame > 0u) {
                                --anim.currentFrame;
                            } else {
                                anim.direction = 1;
                                if (anim.currentFrame + 1u < clip.frameCount) {
                                    ++anim.currentFrame;
                                }
                            }
                        }
                    }

                    if (anim.currentFrame < 32u &&
                        (anim.eventFrameMask & (1u << anim.currentFrame)) != 0u) {
                        anim.eventTriggeredThisStep = true;
                    }
                }

                sprite.regionIndex = clip.startRegion + anim.currentFrame;
            });
    }

    /**
     * @brief Avanza el contador de fotogramas animados en todos los TilemapComponent activos.
     * @param world Mundo ECS.
     * @param dt Paso de tiempo en segundos.
     */
    static void UpdateTilemapAnimations(ECSWorld& world, float dt) noexcept {
        if (dt <= 0.0f) {
            return;
        }

        world.ForEach<TilemapComponent>(
            [dt](Entity, TilemapComponent& tm) noexcept {
                if (!tm.data || tm.data->animFps <= 0.0f || tm.data->animFrameCount <= 1u) {
                    return;
                }
                const float frameDur = 1.0f / tm.data->animFps;
                tm.data->animTimer += dt;
                while (tm.data->animTimer >= frameDur) {
                    tm.data->animTimer -= frameDur;
                    tm.data->animFrameOffset =
                        (tm.data->animFrameOffset + 1u) % tm.data->animFrameCount;
                }
            });
    }
};

} // namespace Neleo
