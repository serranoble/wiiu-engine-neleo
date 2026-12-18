#pragma once

/**
 * @file FrustumTypes.hpp
 * @ingroup engine_core
 * @brief Tipos geométricos de planos para evaluación de frustum 3D.
 */

#include "Graphics/Math3D.hpp"
#include <cmath>

namespace Neleo {

/**
 * @brief Ecuación analítica de plano 3D (Ax + By + Cz + D = 0).
 */
struct FrustumPlane {
    Point3D normal{0.0f, 0.0f, 0.0f}; ///< Vector normal del plano.
    float distance{0.0f};             ///< Término independiente D del plano.

    /// @brief Normaliza el vector normal y escala la distancia proporcionalmente.
    void Normalize() noexcept {
        const float lenSq = normal.x * normal.x + normal.y * normal.y + normal.z * normal.z;
        if (lenSq > 1e-12f) {
            const float inv = 1.0f / std::sqrt(lenSq);
            normal.x *= inv;
            normal.y *= inv;
            normal.z *= inv;
            distance *= inv;
        }
    }

    /**
     * @brief Calcula la distancia con signo desde un punto hasta el plano.
     * @param point Punto 3D en espacio mundo.
     * @return Distancia con signo (positiva en el semiespacio de la normal).
     */
    [[nodiscard]] float SignedDistance(const Point3D& point) const noexcept {
        return normal.x * point.x + normal.y * point.y + normal.z * point.z + distance;
    }
};

} // namespace Neleo
