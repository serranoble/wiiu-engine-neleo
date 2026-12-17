#pragma once

/**
 * @file Light2DSystem.hpp
 * @ingroup engine_graphics
 * @brief Gestor de iluminación 2D Zero-Alloc con normal mapping y culling por cámara.
 */

#include "Graphics/2D/Camera2D.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Luz puntual 2D con altura Z virtual para evaluación de normal maps.
 */
struct PointLight2D {
    float x{0.0f};
    float y{0.0f};
    float zHeight{48.0f};
    float radius{220.0f};
    float r{1.0f};
    float g{1.0f};
    float b{1.0f};
    float intensity{1.0f};
    bool enabled{true};
};

/**
 * @brief Bloque de uniformes empaquetados para el shader sprite2d_lit_gx2.
 */
struct Light2DUniformPack {
    float ambientAndCount[4]{0.2f, 0.22f, 0.28f, 0.0f};
    float posInvR2[8][4]{};
    float colorInt[8][4]{};
    uint32_t activeCount{0u};
};

/**
 * @brief Sistema de iluminación 2D de capacidad fija para escenas 2D.
 */
class Light2DSystem {
public:
    static constexpr uint32_t MAX_LIGHTS     = 64u;
    static constexpr uint32_t MAX_GPU_LIGHTS = 8u;

    void Clear() noexcept {
        m_lightCount = 0u;
    }

    void SetAmbient(float r, float g, float b) noexcept {
        m_ambientR = r;
        m_ambientG = g;
        m_ambientB = b;
    }

    int32_t AddLight(const PointLight2D& light) noexcept {
        if (m_lightCount >= MAX_LIGHTS) {
            return -1;
        }
        const uint32_t idx = m_lightCount++;
        m_lights[idx] = light;
        return static_cast<int32_t>(idx);
    }

    [[nodiscard]] PointLight2D* GetLight(uint32_t idx) noexcept {
        return (idx < m_lightCount) ? &m_lights[idx] : nullptr;
    }

    [[nodiscard]] uint32_t GetLightCount() const noexcept {
        return m_lightCount;
    }

    /**
     * @brief Filtra las luces visibles contra Camera2D y empaqueta hasta 8 luces en outPack.
     */
    void BuildUniformPack(const Camera2D& camera, Light2DUniformPack& outPack) const noexcept {
        const Rect2D vis = camera.GetVisibleWorldBounds();
        outPack.ambientAndCount[0] = m_ambientR;
        outPack.ambientAndCount[1] = m_ambientG;
        outPack.ambientAndCount[2] = m_ambientB;
        outPack.activeCount = 0u;

        for (uint32_t i = 0u; i < m_lightCount && outPack.activeCount < MAX_GPU_LIGHTS; ++i) {
            const PointLight2D& l = m_lights[i];
            if (!l.enabled || l.radius <= 1.0f || l.intensity <= 0.0f) {
                continue;
            }
            const Rect2D lightBounds{l.x - l.radius, l.y - l.radius, l.radius * 2.0f, l.radius * 2.0f};
            if (!vis.Intersects(lightBounds)) {
                continue;
            }

            const uint32_t slot = outPack.activeCount++;
            outPack.posInvR2[slot][0] = l.x;
            outPack.posInvR2[slot][1] = l.y;
            outPack.posInvR2[slot][2] = l.zHeight;
            outPack.posInvR2[slot][3] = 1.0f / (l.radius * l.radius);

            outPack.colorInt[slot][0] = l.r * l.intensity;
            outPack.colorInt[slot][1] = l.g * l.intensity;
            outPack.colorInt[slot][2] = l.b * l.intensity;
            outPack.colorInt[slot][3] = 1.0f;
        }

        outPack.ambientAndCount[3] = static_cast<float>(outPack.activeCount);
    }

    /**
     * @brief Evalúa la iluminación 2D normal-mapped en CPU (paridad con sprite2d_lit_gx2.frag).
     */
    static void EvaluateLightingCPU(float worldX,
                                    float worldY,
                                    float nx,
                                    float ny,
                                    float nz,
                                    const Light2DUniformPack& pack,
                                    float outRgb[3]) noexcept {
        float accR = pack.ambientAndCount[0];
        float accG = pack.ambientAndCount[1];
        float accB = pack.ambientAndCount[2];

        const float nLen = std::sqrt(nx * nx + ny * ny + nz * nz);
        const float invN = (nLen > 1e-6f) ? (1.0f / nLen) : 1.0f;
        const float nnx = nx * invN;
        const float nny = ny * invN;
        const float nnz = nz * invN;

        for (uint32_t i = 0u; i < pack.activeCount; ++i) {
            const float dx = pack.posInvR2[i][0] - worldX;
            const float dy = pack.posInvR2[i][1] - worldY;
            const float dz = pack.posInvR2[i][2];
            const float distSq = dx * dx + dy * dy + dz * dz;
            float att = std::clamp(1.0f - distSq * pack.posInvR2[i][3], 0.0f, 1.0f);
            att = att * att;

            const float dist = std::sqrt(distSq);
            const float invD = (dist > 1e-6f) ? (1.0f / dist) : 0.0f;
            const float ndotl = std::max(0.0f, nnx * (dx * invD) + nny * (dy * invD) + nnz * (dz * invD));

            const float factor = ndotl * att;
            accR += pack.colorInt[i][0] * factor;
            accG += pack.colorInt[i][1] * factor;
            accB += pack.colorInt[i][2] * factor;
        }

        outRgb[0] = accR;
        outRgb[1] = accG;
        outRgb[2] = accB;
    }

private:
    std::array<PointLight2D, MAX_LIGHTS> m_lights{};
    uint32_t m_lightCount{0u};
    float m_ambientR{0.20f};
    float m_ambientG{0.22f};
    float m_ambientB{0.28f};
};

} // namespace Neleo
