#pragma once

/**
 * @file ParticleSystem2D.hpp
 * @ingroup engine_graphics
 * @brief Sistema de partículas 2D Zero-Alloc con emisores configurables y envío batcheado.
 */

#include "Graphics/Color.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include "Graphics/2D/TextureAtlas2D.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Forma geométrica del emisor de partículas 2D.
 */
enum class EmitterShape2D : uint8_t {
    Point  = 0,
    Box    = 1,
    Circle = 2
};

/**
 * @brief Configuración de emisión de ráfagas para ParticleSystem2D.
 */
struct ParticleEmitter2DConfig {
    float x{0.0f};
    float y{0.0f};
    EmitterShape2D shape{EmitterShape2D::Point};
    float extentX{0.0f};
    float extentY{0.0f};
    float radius{16.0f};
    float minVelX{-60.0f};
    float maxVelX{60.0f};
    float minVelY{-120.0f};
    float maxVelY{-40.0f};
    float gravityX{0.0f};
    float gravityY{240.0f};
    float minLife{0.4f};
    float maxLife{1.0f};
    float startSize{10.0f};
    float endSize{2.0f};
    ColorRGBA startColor{255, 220, 100, 255};
    ColorRGBA endColor{255, 60, 10, 0};
    BlendMode2D blendMode{BlendMode2D::Additive};
    int8_t sortingLayer{5};
    int16_t orderInLayer{0};
    const TextureAtlas2D* atlas{nullptr};
    uint32_t regionIndex{0u};
};

/**
 * @brief Pool fijo Zero-Alloc de hasta 1024 partículas 2D.
 */
class ParticleSystem2D {
public:
    static constexpr uint32_t MAX_PARTICLES = 1024u;

    void Clear() noexcept {
        for (auto& p : m_particles) {
            p.active = false;
        }
        m_activeCount = 0u;
    }

    /**
     * @brief Emite una ráfaga de partículas usando un PRNG determinista sin asignaciones.
     * @return Cantidad de partículas emitidas.
     */
    uint32_t EmitBurst(const ParticleEmitter2DConfig& cfg, uint32_t count) noexcept {
        uint32_t emitted = 0u;
        for (uint32_t i = 0u; i < MAX_PARTICLES && emitted < count; ++i) {
            if (m_particles[i].active) {
                continue;
            }
            Particle2D& p = m_particles[i];
            p.active = true;
            p.age = 0.0f;
            p.life = Lerp(cfg.minLife, cfg.maxLife, NextRand01());
            if (p.life < 0.01f) p.life = 0.01f;

            float sx = cfg.x;
            float sy = cfg.y;
            if (cfg.shape == EmitterShape2D::Box) {
                sx += (NextRand01() * 2.0f - 1.0f) * cfg.extentX;
                sy += (NextRand01() * 2.0f - 1.0f) * cfg.extentY;
            } else if (cfg.shape == EmitterShape2D::Circle) {
                const float ang = NextRand01() * 6.28318530718f;
                const float r = std::sqrt(NextRand01()) * cfg.radius;
                sx += std::cos(ang) * r;
                sy += std::sin(ang) * r;
            }

            p.x = sx;
            p.y = sy;
            p.vx = Lerp(cfg.minVelX, cfg.maxVelX, NextRand01());
            p.vy = Lerp(cfg.minVelY, cfg.maxVelY, NextRand01());
            p.gx = cfg.gravityX;
            p.gy = cfg.gravityY;
            p.startSize = cfg.startSize;
            p.endSize = cfg.endSize;
            p.startColor = cfg.startColor;
            p.endColor = cfg.endColor;
            p.blendMode = cfg.blendMode;
            p.sortingLayer = cfg.sortingLayer;
            p.orderInLayer = cfg.orderInLayer;
            p.atlas = cfg.atlas;
            p.regionIndex = cfg.regionIndex;

            ++emitted;
            ++m_activeCount;
        }
        return emitted;
    }

    /**
     * @brief Actualiza todas las partículas activas en el paso dt.
     */
    void Update(float dt) noexcept {
        if (dt <= 0.0f) {
            return;
        }
        m_activeCount = 0u;
        for (auto& p : m_particles) {
            if (!p.active) {
                continue;
            }
            p.age += dt;
            if (p.age >= p.life) {
                p.active = false;
                continue;
            }
            p.vx += p.gx * dt;
            p.vy += p.gy * dt;
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            ++m_activeCount;
        }
    }

    /**
     * @brief Emite todas las partículas activas hacia SpriteBatch2D.
     * @return Cantidad de partículas enviadas al lote.
     */
    uint32_t Render(SpriteBatch2D& batch) const noexcept {
        uint32_t drawn = 0u;
        for (const auto& p : m_particles) {
            if (!p.active) {
                continue;
            }
            const float t = std::clamp(p.age / p.life, 0.0f, 1.0f);
            const float sz = Lerp(p.startSize, p.endSize, t);
            const ColorRGBA col{
                static_cast<uint8_t>(Lerp(static_cast<float>(p.startColor.r), static_cast<float>(p.endColor.r), t)),
                static_cast<uint8_t>(Lerp(static_cast<float>(p.startColor.g), static_cast<float>(p.endColor.g), t)),
                static_cast<uint8_t>(Lerp(static_cast<float>(p.startColor.b), static_cast<float>(p.endColor.b), t)),
                static_cast<uint8_t>(Lerp(static_cast<float>(p.startColor.a), static_cast<float>(p.endColor.a), t))
            };

            if (p.atlas != nullptr) {
                batch.DrawRegion(*p.atlas, p.regionIndex, p.x, p.y, sz, sz, 0.0f,
                                 col, p.sortingLayer, p.orderInLayer, p.blendMode);
            } else {
                SpriteDrawDesc desc{};
                desc.x = p.x;
                desc.y = p.y;
                desc.w = sz;
                desc.h = sz;
                desc.color = col;
                desc.sortingLayer = p.sortingLayer;
                desc.orderInLayer = p.orderInLayer;
                desc.blendMode = p.blendMode;
                batch.Draw(desc);
            }
            ++drawn;
        }
        return drawn;
    }

    [[nodiscard]] uint32_t GetActiveCount() const noexcept { return m_activeCount; }

private:
    struct Particle2D {
        bool active{false};
        float x{0.0f}, y{0.0f};
        float vx{0.0f}, vy{0.0f};
        float gx{0.0f}, gy{0.0f};
        float age{0.0f}, life{1.0f};
        float startSize{8.0f}, endSize{2.0f};
        ColorRGBA startColor{255, 255, 255, 255};
        ColorRGBA endColor{255, 255, 255, 0};
        BlendMode2D blendMode{BlendMode2D::Additive};
        int8_t sortingLayer{5};
        int16_t orderInLayer{0};
        const TextureAtlas2D* atlas{nullptr};
        uint32_t regionIndex{0u};
    };

    [[nodiscard]] static constexpr float Lerp(float a, float b, float t) noexcept {
        return a + (b - a) * t;
    }

    [[nodiscard]] float NextRand01() noexcept {
        uint32_t x = m_rngState;
        x ^= x << 13u;
        x ^= x >> 17u;
        x ^= x << 5u;
        m_rngState = x;
        return static_cast<float>(x & 0x00FFFFFFu) / 16777216.0f;
    }

    std::array<Particle2D, MAX_PARTICLES> m_particles{};
    uint32_t m_activeCount{0u};
    uint32_t m_rngState{0x13579BDFu};
};

} // namespace Neleo
