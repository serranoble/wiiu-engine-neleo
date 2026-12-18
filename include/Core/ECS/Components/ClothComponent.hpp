#pragma once

/**
 * @file ClothComponent.hpp
 * @ingroup engine_core
 * @brief Componente ECS de simulación de tela XPBD Zero-Alloc con restricciones de distancia.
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
    uint8_t idxA{0u};          ///< Índice de la primera partícula.
    uint8_t idxB{0u};          ///< Índice de la segunda partícula.
    float restLength{0.1f};    ///< Longitud de reposo en metros.
    float compliance{0.0005f}; ///< Inversa de rigidez XPBD (0.0 = inextensible).
};

/**
 * @brief Componente ECS de tela XPBD Zero-Alloc (hasta 8x8 vértices).
 *
 * Almacena partículas y restricciones estructurales/shear en arreglos fijos contiguos
 * sin asignaciones dinámicas de memoria.
 */
struct ClothComponent {
    static constexpr uint8_t MAX_GRID_W = 8u;         ///< Ancho máximo de la malla de tela en partículas.
    static constexpr uint8_t MAX_GRID_H = 8u;         ///< Alto máximo de la malla de tela en partículas.
    static constexpr uint16_t MAX_PARTICLES = 64u;    ///< Número máximo de partículas soportadas.
    static constexpr uint16_t MAX_CONSTRAINTS = 256u; ///< Número máximo de restricciones de distancia.

    std::array<Point3D, MAX_PARTICLES> positions{};     ///< Posiciones actuales de las partículas en mundo.
    std::array<Point3D, MAX_PARTICLES> prevPositions{}; ///< Posiciones del paso anterior (Verlet/XPBD).
    std::array<Point3D, MAX_PARTICLES> velocities{};    ///< Velocidades actuales de las partículas.
    std::array<float, MAX_PARTICLES> invMasses{};       ///< Masas inversas (0.0 para partículas fijadas).
    std::array<ClothDistanceConstraint, MAX_CONSTRAINTS> constraints{}; ///< Restricciones estructurales y diagonales.

    uint8_t width{0u};            ///< Ancho activo de la grilla de tela.
    uint8_t height{0u};           ///< Alto activo de la grilla de tela.
    uint16_t particleCount{0u};   ///< Número de partículas activas.
    uint16_t constraintCount{0u}; ///< Número de restricciones activas.
    float damping{0.08f};         ///< Factor de amortiguamiento de velocidad.
    float compliance{0.0005f};    ///< Cumplimiento (compliance) XPBD global por defecto.
    /// Campo de aceleración de viento específico (m/s^2, misma escala que la gravedad).
    Point3D windForce{0.0f, 0.0f, 0.0f};
    uint8_t solverIterations{6u}; ///< Número de iteraciones del solver XPBD por paso.
    bool enabled{false};          ///< true si la simulación de tela está activa.

    /**
     * @brief Inicializa una malla rectangular de tela con restricciones estructurales y de cizalla.
     * @param w Ancho en partículas [2..MAX_GRID_W].
     * @param h Alto en partículas [2..MAX_GRID_H].
     * @param spacing Separación inicial entre partículas en metros.
     * @param origin Posición de la esquina superior izquierda en espacio de mundo.
     * @param pinTopRow true para fijar (masa infinita) la fila superior.
     * @param particleMass Masa individual de cada partícula móvil en kilogramos.
     * @param clothCompliance Cumplimiento XPBD de las restricciones.
     * @return true si los parámetros son válidos y la grilla se inicializó; false en caso contrario.
     */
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

    /**
     * @brief Fija o libera una partícula de la malla de tela.
     * @param col Columna de la partícula en la cuadrícula.
     * @param row Fila de la partícula en la cuadrícula.
     * @param pinned true para fijar la partícula (masa inversa 0); false para liberarla.
     * @param particleMass Masa asignada al liberar la partícula.
     */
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
