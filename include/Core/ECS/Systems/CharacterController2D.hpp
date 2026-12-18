#pragma once

/**
 * @file CharacterController2D.hpp
 * @ingroup engine_physics
 * @brief Controlador cinemático de personaje 2D con coyote time, jump buffering y colisión en tilemaps.
 */

#include "Core/ECS/Components/TilemapComponent.hpp"
#include "Core/Physics/Physics2DTypes.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Parámetros de movimiento y salto para CharacterController2D.
 */
struct Character2DConfig {
    float moveSpeed{260.0f};      ///< Velocidad horizontal máxima en píxeles/segundo.
    float jumpSpeed{480.0f};      ///< Impulso vertical inicial de salto en píxeles/segundo.
    float gravity{1200.0f};       ///< Aceleración gravitacional en píxeles/segundo².
    float maxFallSpeed{750.0f};   ///< Velocidad terminal de caída.
    float coyoteTime{0.12f};      ///< Ventana de gracia tras dejar el suelo para permitir salto.
    float jumpBufferTime{0.12f};  ///< Ventana de pre-almacenamiento de entrada de salto antes de tocar suelo.
};

/**
 * @brief Estado cinemático mutable del personaje 2D.
 */
struct Character2DState {
    float x{0.0f};                ///< Posición X en espacio de mundo 2D.
    float y{0.0f};                ///< Posición Y en espacio de mundo 2D.
    float vx{0.0f};               ///< Velocidad horizontal actual.
    float vy{0.0f};               ///< Velocidad vertical actual.
    float halfW{12.0f};           ///< Semiancho de la caja de colisión del personaje.
    float halfH{16.0f};           ///< Semialto de la caja de colisión del personaje.
    bool grounded{false};         ///< true si el personaje está apoyado sobre una superficie.
    bool hitCeiling{false};       ///< true si impactó contra un techo en el último paso.
    bool hitWallLeft{false};      ///< true si impactó contra una pared a la izquierda.
    bool hitWallRight{false};     ///< true si impactó contra una pared a la derecha.
    float coyoteTimer{0.0f};      ///< Temporizador restante de coyote time.
    float jumpBufferTimer{0.0f};  ///< Temporizador restante de jump buffer.
};

/**
 * @brief Entradas de jugador para un paso del controlador 2D.
 */
struct Character2DInput {
    float moveX{0.0f};            ///< Eje horizontal de movimiento [-1.0, 1.0].
    bool jumpPressed{false};      ///< true en el frame en que se presiona el botón de salto.
    bool jumpHeld{false};         ///< true mientras se mantiene presionado el botón de salto.
    bool dropThroughOneWay{false}; ///< true para atravesar plataformas one-way hacia abajo.
};

/**
 * @brief Controlador 2D profesional para plataformas y acción sobre Tilemap2DData.
 */
class CharacterController2D {
public:
    /**
     * @brief Avanza el estado cinemático del personaje resolviendo ejes X e Y contra el tilemap.
     * @param st Estado del personaje.
     * @param in Entradas del jugador.
     * @param map Mapa de tiles opcional (puede ser nullptr).
     * @param cfg Configuración de velocidades y tiempos.
     * @param dt Paso de tiempo en segundos.
     */
    static void Update(Character2DState& st,
                       const Character2DInput& in,
                       const Tilemap2DData* map,
                       const Character2DConfig& cfg,
                       float dt) noexcept {
        if (dt <= 0.0f) {
            return;
        }

        if (st.grounded) {
            st.coyoteTimer = cfg.coyoteTime;
        } else {
            st.coyoteTimer = std::max(0.0f, st.coyoteTimer - dt);
        }

        if (in.jumpPressed) {
            st.jumpBufferTimer = cfg.jumpBufferTime;
        } else {
            st.jumpBufferTimer = std::max(0.0f, st.jumpBufferTimer - dt);
        }

        st.vx = std::clamp(in.moveX, -1.0f, 1.0f) * cfg.moveSpeed;

        if (st.jumpBufferTimer > 0.0f && st.coyoteTimer > 0.0f) {
            st.vy = -cfg.jumpSpeed;
            st.grounded = false;
            st.coyoteTimer = 0.0f;
            st.jumpBufferTimer = 0.0f;
        }

        if (!in.jumpHeld && st.vy < -cfg.jumpSpeed * 0.4f) {
            st.vy *= 0.5f;
        }

        st.vy = std::min(st.vy + cfg.gravity * dt, cfg.maxFallSpeed);

        st.hitWallLeft = false;
        st.hitWallRight = false;
        st.hitCeiling = false;

        // Eje X
        st.x += st.vx * dt;
        if (map != nullptr) {
            ResolveAxisX(st, *map);
        }

        // Eje Y
        const float prevBottom = st.y + st.halfH;
        st.y += st.vy * dt;
        st.grounded = false;
        if (map != nullptr) {
            ResolveAxisY(st, prevBottom, in.dropThroughOneWay, *map);
        }
    }

private:
    static void ResolveAxisX(Character2DState& st, const Tilemap2DData& map) noexcept {
        const AABB2D box = AABB2D::FromCenter(st.x, st.y, st.halfW, st.halfH - 1.0f);
        int32_t minTx = 0, minTy = 0, maxTx = 0, maxTy = 0;
        map.WorldToTile(box.minX, box.minY, minTx, minTy);
        map.WorldToTile(box.maxX, box.maxY, maxTx, maxTy);

        minTx = std::max<int32_t>(0, minTx);
        minTy = std::max<int32_t>(0, minTy);
        maxTx = std::min<int32_t>(static_cast<int32_t>(map.width) - 1, maxTx);
        maxTy = std::min<int32_t>(static_cast<int32_t>(map.height) - 1, maxTy);

        for (int32_t ty = minTy; ty <= maxTy; ++ty) {
            for (int32_t tx = minTx; tx <= maxTx; ++tx) {
                if ((map.GetFlags(static_cast<uint32_t>(tx), static_cast<uint32_t>(ty)) & TILE_SOLID) == 0u) {
                    continue;
                }
                const float tMinX = map.originX + static_cast<float>(tx) * map.tileWidth;
                if (st.vx > 0.0f) {
                    st.x = tMinX - st.halfW;
                    st.vx = 0.0f;
                    st.hitWallRight = true;
                } else if (st.vx < 0.0f) {
                    st.x = tMinX + map.tileWidth + st.halfW;
                    st.vx = 0.0f;
                    st.hitWallLeft = true;
                }
            }
        }
    }

    static void ResolveAxisY(Character2DState& st,
                             float prevBottom,
                             bool dropOneWay,
                             const Tilemap2DData& map) noexcept {
        const AABB2D box = AABB2D::FromCenter(st.x, st.y, st.halfW - 1.0f, st.halfH);
        int32_t minTx = 0, minTy = 0, maxTx = 0, maxTy = 0;
        map.WorldToTile(box.minX, box.minY, minTx, minTy);
        map.WorldToTile(box.maxX, box.maxY, maxTx, maxTy);

        minTx = std::max<int32_t>(0, minTx);
        minTy = std::max<int32_t>(0, minTy);
        maxTx = std::min<int32_t>(static_cast<int32_t>(map.width) - 1, maxTx);
        maxTy = std::min<int32_t>(static_cast<int32_t>(map.height) - 1, maxTy);

        for (int32_t ty = minTy; ty <= maxTy; ++ty) {
            for (int32_t tx = minTx; tx <= maxTx; ++tx) {
                const uint8_t f = map.GetFlags(static_cast<uint32_t>(tx), static_cast<uint32_t>(ty));
                const bool solid = (f & TILE_SOLID) != 0u;
                const bool oneWay = (f & TILE_ONE_WAY) != 0u;
                if (!solid && !oneWay) continue;

                const float tMinY = map.originY + static_cast<float>(ty) * map.tileHeight;
                if (oneWay && !solid) {
                    if (dropOneWay || st.vy < 0.0f || prevBottom > tMinY + 4.0f) continue;
                }

                if (st.vy >= 0.0f) {
                    st.y = tMinY - st.halfH;
                    st.vy = 0.0f;
                    st.grounded = true;
                } else if (solid) {
                    st.y = tMinY + map.tileHeight + st.halfH;
                    st.vy = 0.0f;
                    st.hitCeiling = true;
                }
            }
        }
    }
};

} // namespace Neleo
