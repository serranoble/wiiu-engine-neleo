#pragma once

/**
 * @file Physics2DSystem.hpp
 * @ingroup engine_physics
 * @brief Sistema de física y resolución de colisiones 2D Zero-Alloc sobre ECSWorld.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/Transform2DComponent.hpp"
#include "Core/ECS/Components/Collider2DComponent.hpp"
#include "Core/ECS/Components/RigidBody2DComponent.hpp"
#include "Core/ECS/Components/TilemapComponent.hpp"
#include "Core/Physics/Physics2DTypes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Configuración global del paso de simulación física 2D.
 */
struct Physics2DConfig {
    float gravityX{0.0f};          ///< Aceleración gravitacional en el eje X.
    float gravityY{980.0f};        ///< Aceleración gravitacional en el eje Y.
    float baumgarteSlop{0.01f};    ///< Margen de penetración tolerado antes de aplicar corrección posicional.
    float baumgartePercent{0.6f};  ///< Fracción de corrección posicional aplicada por paso (estabilización Baumgarte).
};

/**
 * @brief Sistema de física 2D a paso fijo con soporte de triggers, plataformas one-way y tilemaps.
 */
class Physics2DSystem {
public:
    static constexpr uint32_t MAX_BODIES = 256u; ///< Número máximo de cuerpos 2D procesados por paso.

    /**
     * @brief Ejecuta un paso de integración y resolución de colisiones 2D.
     * @param world Mundo ECS.
     * @param dt Paso de tiempo en segundos.
     * @param cfg Parámetros de gravedad y estabilización.
     * @param tilemap Mapa de tiles opcional para colisión contra terreno 2D.
     * @return Número de contactos resueltos en este paso.
     */
    static uint32_t Step(ECSWorld& world,
                         float dt,
                         const Physics2DConfig& cfg = {},
                         const Tilemap2DData* tilemap = nullptr) noexcept {
        if (dt <= 0.0f) {
            return 0u;
        }

        struct BodyRef {
            Transform2DComponent* xf{nullptr};
            Collider2DComponent* col{nullptr};
            RigidBody2DComponent* rb{nullptr};
            float prevBottom{0.0f};
        };

        std::array<BodyRef, MAX_BODIES> bodies{};
        uint32_t count = 0u;

        world.ForEach<Transform2DComponent, Collider2DComponent, RigidBody2DComponent>(
            [&](Entity, Transform2DComponent& xf, Collider2DComponent& col, RigidBody2DComponent& rb) noexcept {
                col.triggeredThisStep = false;
                if (count >= MAX_BODIES) return;

                const float halfH = (col.shape == Collider2DShape::Circle) ? col.radius : col.halfH;
                const float prevBottom = xf.y + col.offsetY + halfH;

                if (rb.type == Body2DType::Dynamic) {
                    rb.grounded = false;
                    rb.vx += (cfg.gravityX * rb.gravityScale + rb.forceX * rb.invMass) * dt;
                    rb.vy += (cfg.gravityY * rb.gravityScale + rb.forceY * rb.invMass) * dt;
                    const float damp = std::max(0.0f, 1.0f - rb.linearDamping * dt);
                    rb.vx *= damp;
                    rb.vy *= damp;
                    xf.x += rb.vx * dt;
                    xf.y += rb.vy * dt;
                    xf.isDirty = true;
                } else if (rb.type == Body2DType::Kinematic) {
                    xf.x += rb.vx * dt;
                    xf.y += rb.vy * dt;
                    xf.isDirty = true;
                }
                rb.forceX = 0.0f;
                rb.forceY = 0.0f;

                bodies[count++] = BodyRef{&xf, &col, &rb, prevBottom};
            });

        uint32_t contacts = 0u;

        for (uint32_t i = 0u; i < count; ++i) {
            for (uint32_t j = i + 1u; j < count; ++j) {
                BodyRef& A = bodies[i];
                BodyRef& B = bodies[j];

                if ((A.col->layerMask & B.col->collidesWithMask) == 0u ||
                    (B.col->layerMask & A.col->collidesWithMask) == 0u) {
                    continue;
                }
                if (A.rb->type != Body2DType::Dynamic && B.rb->type != Body2DType::Dynamic) {
                    continue;
                }

                const ContactManifold2D m = TestPair(*A.xf, *A.col, *B.xf, *B.col);
                if (!m.hit) {
                    continue;
                }

                if (A.col->isTrigger || B.col->isTrigger) {
                    A.col->triggeredThisStep = true;
                    B.col->triggeredThisStep = true;
                    ++contacts;
                    continue;
                }

                // Soporte plataforma one-way
                if (B.col->isOneWayPlatform && A.rb->type == Body2DType::Dynamic) {
                    const float platTop = (B.xf->y + B.col->offsetY) - B.col->halfH;
                    if (A.rb->vy < 0.0f || A.prevBottom > platTop + 4.0f) {
                        continue;
                    }
                }
                if (A.col->isOneWayPlatform && B.rb->type == Body2DType::Dynamic) {
                    const float platTop = (A.xf->y + A.col->offsetY) - A.col->halfH;
                    if (B.rb->vy < 0.0f || B.prevBottom > platTop + 4.0f) {
                        continue;
                    }
                }

                ResolveManifold(*A.xf, *A.rb, *B.xf, *B.rb, m, cfg);
                ++contacts;
            }
        }

        if (tilemap != nullptr) {
            for (uint32_t i = 0u; i < count; ++i) {
                BodyRef& B = bodies[i];
                if (B.rb->type != Body2DType::Dynamic || B.col->isTrigger) {
                    continue;
                }
                contacts += ResolveTilemap(*B.xf, *B.col, *B.rb, B.prevBottom, *tilemap);
            }
        }

        return contacts;
    }

private:
    [[nodiscard]] static ContactManifold2D TestPair(const Transform2DComponent& xfA,
                                                    const Collider2DComponent& colA,
                                                    const Transform2DComponent& xfB,
                                                    const Collider2DComponent& colB) noexcept {
        const float ax = xfA.x + colA.offsetX;
        const float ay = xfA.y + colA.offsetY;
        const float bx = xfB.x + colB.offsetX;
        const float by = xfB.y + colB.offsetY;

        if (colA.shape == Collider2DShape::Circle && colB.shape == Collider2DShape::Circle) {
            return TestCircle2D(Circle2D{ax, ay, colA.radius}, Circle2D{bx, by, colB.radius});
        }
        if (colA.shape == Collider2DShape::Circle && colB.shape == Collider2DShape::Box) {
            return TestCircleAABB2D(Circle2D{ax, ay, colA.radius},
                                    AABB2D::FromCenter(bx, by, colB.halfW, colB.halfH));
        }
        if (colA.shape == Collider2DShape::Box && colB.shape == Collider2DShape::Circle) {
            ContactManifold2D m = TestCircleAABB2D(Circle2D{bx, by, colB.radius},
                                                  AABB2D::FromCenter(ax, ay, colA.halfW, colA.halfH));
            m.normalX = -m.normalX;
            m.normalY = -m.normalY;
            return m;
        }
        if (colA.shape == Collider2DShape::OBB || colB.shape == Collider2DShape::OBB) {
            return TestOBB2DSAT(OBB2D{ax, ay, colA.halfW, colA.halfH, xfA.rotationRad},
                                OBB2D{bx, by, colB.halfW, colB.halfH, xfB.rotationRad});
        }
        return TestAABB2D(AABB2D::FromCenter(ax, ay, colA.halfW, colA.halfH),
                          AABB2D::FromCenter(bx, by, colB.halfW, colB.halfH));
    }

    static void ResolveManifold(Transform2DComponent& xfA,
                                RigidBody2DComponent& rbA,
                                Transform2DComponent& xfB,
                                RigidBody2DComponent& rbB,
                                const ContactManifold2D& m,
                                const Physics2DConfig& cfg) noexcept {
        const float invMassA = (rbA.type == Body2DType::Dynamic) ? rbA.invMass : 0.0f;
        const float invMassB = (rbB.type == Body2DType::Dynamic) ? rbB.invMass : 0.0f;
        const float invMassSum = invMassA + invMassB;
        if (invMassSum <= 0.0f) return;

        const float rvx = rbB.vx - rbA.vx;
        const float rvy = rbB.vy - rbA.vy;
        const float velAlongNormal = rvx * m.normalX + rvy * m.normalY;

        if (velAlongNormal < 0.0f) {
            const float e = std::min(rbA.restitution, rbB.restitution);
            const float j = -(1.0f + e) * velAlongNormal / invMassSum;
            const float impX = j * m.normalX;
            const float impY = j * m.normalY;
            rbA.vx -= impX * invMassA;
            rbA.vy -= impY * invMassA;
            rbB.vx += impX * invMassB;
            rbB.vy += impY * invMassB;
        }

        const float corrMag = std::max(m.penetration - cfg.baumgarteSlop, 0.0f) / invMassSum * cfg.baumgartePercent;
        xfA.x -= corrMag * m.normalX * invMassA;
        xfA.y -= corrMag * m.normalY * invMassA;
        xfB.x += corrMag * m.normalX * invMassB;
        xfB.y += corrMag * m.normalY * invMassB;

        if (m.normalY > 0.5f && rbA.type == Body2DType::Dynamic) rbA.grounded = true;
        if (m.normalY < -0.5f && rbB.type == Body2DType::Dynamic) rbB.grounded = true;
    }

    static uint32_t ResolveTilemap(Transform2DComponent& xf,
                                   const Collider2DComponent& col,
                                   RigidBody2DComponent& rb,
                                   float prevBottom,
                                   const Tilemap2DData& map) noexcept {
        const float hw = (col.shape == Collider2DShape::Circle) ? col.radius : col.halfW;
        const float hh = (col.shape == Collider2DShape::Circle) ? col.radius : col.halfH;
        const AABB2D box = AABB2D::FromCenter(xf.x + col.offsetX, xf.y + col.offsetY, hw, hh);

        int32_t minTx = 0, minTy = 0, maxTx = 0, maxTy = 0;
        map.WorldToTile(box.minX, box.minY, minTx, minTy);
        map.WorldToTile(box.maxX, box.maxY, maxTx, maxTy);

        minTx = std::max<int32_t>(0, minTx);
        minTy = std::max<int32_t>(0, minTy);
        maxTx = std::min<int32_t>(static_cast<int32_t>(map.width) - 1, maxTx);
        maxTy = std::min<int32_t>(static_cast<int32_t>(map.height) - 1, maxTy);

        uint32_t hits = 0u;
        for (int32_t ty = minTy; ty <= maxTy; ++ty) {
            for (int32_t tx = minTx; tx <= maxTx; ++tx) {
                const uint8_t f = map.GetFlags(static_cast<uint32_t>(tx), static_cast<uint32_t>(ty));
                const bool solid = (f & TILE_SOLID) != 0u;
                const bool oneWay = (f & TILE_ONE_WAY) != 0u;
                if (!solid && !oneWay) continue;

                const float tMinX = map.originX + static_cast<float>(tx) * map.tileWidth;
                const float tMinY = map.originY + static_cast<float>(ty) * map.tileHeight;
                const AABB2D tileBox{tMinX, tMinY, tMinX + map.tileWidth, tMinY + map.tileHeight};

                if (oneWay && !solid) {
                    if (rb.vy < 0.0f || prevBottom > tileBox.minY + 4.0f) continue;
                }

                const AABB2D curBox = AABB2D::FromCenter(xf.x + col.offsetX, xf.y + col.offsetY, hw, hh);
                const ContactManifold2D m = TestAABB2D(curBox, tileBox);
                if (!m.hit) continue;

                xf.x -= m.normalX * m.penetration;
                xf.y -= m.normalY * m.penetration;
                if (m.normalY > 0.5f && rb.vy > 0.0f) {
                    rb.vy = 0.0f;
                    rb.grounded = true;
                } else if (m.normalY < -0.5f && rb.vy < 0.0f) {
                    rb.vy = 0.0f;
                }
                if (std::abs(m.normalX) > 0.5f) {
                    rb.vx = 0.0f;
                }
                ++hits;
            }
        }
        return hits;
    }
};

} // namespace Neleo
