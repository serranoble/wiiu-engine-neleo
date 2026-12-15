#pragma once

/**
 * @file ClothComponent.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de ClothComponent.
 */

#include "Graphics/Math3D.hpp"

#include <array>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Restriccion de distancia XPBD entre dos particulas de tela.
 */
struct ClothDistanceConstraint {
    uint8_t idxA{0u};
    uint8_t idxB{0u};
    float restLength{0.1f};
    float compliance{0.0005f};
};

/**
 * @brief [GEA 4a Ed. Cap. 14.6] Componente ECS de Tela XPBD Zero-Alloc (hasta 8x8 vertices).
 *
 * Almacena particulas y restricciones estructurales/shear en arreglos fijos contiguos
 * sin asignaciones dinamicas de memoria.
 */
struct ClothComponent {
    static constexpr uint8_t MAX_GRID_W = 8u;
    static constexpr uint8_t MAX_GRID_H = 8u;
    static constexpr uint16_t MAX_PARTICLES = 64u;
    static constexpr uint16_t MAX_CONSTRAINTS = 256u;

    std::array<Point3D, MAX_PARTICLES> positions{};
    std::array<Point3D, MAX_PARTICLES> prevPositions{};
    std::array<Point3D, MAX_PARTICLES> velocities{};
    std::array<float, MAX_PARTICLES> invMasses{};
    std::array<ClothDistanceConstraint, MAX_CONSTRAINTS> constraints{};

    uint8_t width{0u};
    uint8_t height{0u};
    uint16_t particleCount{0u};
    uint16_t constraintCount{0u};
    float damping{0.08f};
    float compliance{0.0005f};
    /// Campo de aceleración de viento específico (m/s^2, misma escala que la gravedad).
    Point3D windForce{0.0f, 0.0f, 0.0f};
    uint8_t solverIterations{6u};
    bool enabled{false};

    [[nodiscard]] bool InitializeGrid(uint8_t w,
                                      uint8_t h,
                                      float spacing,
                                      const Point3D& origin,
                                      bool pinTopRow = true,
                                      float particleMass = 0.1f,
                                      float clothCompliance = 0.0005f) noexcept {
        if (w < 2u || w > MAX_GRID_W || h < 2u || h > MAX_GRID_H) return false;
        if (!std::isfinite(spacing) || spacing <= 1e-4f) return false;
        if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z)) return false;
        if (!std::isfinite(particleMass) || particleMass <= 1e-4f) return false;

        const float safeCompliance = (std::isfinite(clothCompliance) && clothCompliance >= 0.0f)
                                         ? clothCompliance
                                         : 0.0005f;
        const float defaultInvMass = 1.0f / particleMass;

        width = w;
        height = h;
        particleCount = static_cast<uint16_t>(w) * static_cast<uint16_t>(h);
        constraintCount = 0u;
        compliance = safeCompliance;
        enabled = true;

        for (uint8_t row = 0u; row < h; ++row) {
            for (uint8_t col = 0u; col < w; ++col) {
                const uint16_t idx = static_cast<uint16_t>(row) * static_cast<uint16_t>(w) + col;
                const Point3D p{
                    origin.x + static_cast<float>(col) * spacing,
                    origin.y - static_cast<float>(row) * spacing,
                    origin.z
                };
                positions[idx] = p;
                prevPositions[idx] = p;
                velocities[idx] = Point3D{0.0f, 0.0f, 0.0f};
                invMasses[idx] = (pinTopRow && row == 0u) ? 0.0f : defaultInvMass;
            }
        }

        auto addConstraint = [&](uint16_t a, uint16_t b, float restLen) {
            if (constraintCount >= MAX_CONSTRAINTS) return;
            constraints[constraintCount++] = ClothDistanceConstraint{
                static_cast<uint8_t>(a),
                static_cast<uint8_t>(b),
                restLen,
                safeCompliance
            };
        };

        const float diagSpacing = spacing * 1.41421356f;
        for (uint8_t row = 0u; row < h; ++row) {
            for (uint8_t col = 0u; col < w; ++col) {
                const uint16_t idx = static_cast<uint16_t>(row) * static_cast<uint16_t>(w) + col;
                if (col + 1u < w) {
                    addConstraint(idx, idx + 1u, spacing);
                }
                if (row + 1u < h) {
                    addConstraint(idx, idx + w, spacing);
                }
                if (col + 1u < w && row + 1u < h) {
                    addConstraint(idx, idx + w + 1u, diagSpacing);
                    addConstraint(idx + 1u, idx + w, diagSpacing);
                }
            }
        }
        return true;
    }

    void PinParticle(uint8_t col, uint8_t row, bool pinned, float particleMass = 0.1f) noexcept {
        if (col >= width || row >= height) return;
        const uint16_t idx = static_cast<uint16_t>(row) * static_cast<uint16_t>(width) + col;
        if (idx >= particleCount) return;
        if (pinned) {
            invMasses[idx] = 0.0f;
            velocities[idx] = Point3D{0.0f, 0.0f, 0.0f};
        } else if (std::isfinite(particleMass) && particleMass > 1e-4f) {
            invMasses[idx] = 1.0f / particleMass;
        }
    }
};

} // namespace Neleo
