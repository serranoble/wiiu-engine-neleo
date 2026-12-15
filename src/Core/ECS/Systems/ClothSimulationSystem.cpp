#include "Core/ECS/Systems/ClothSimulationSystem.hpp"
#include "Core/ECS/Components/ClothComponent.hpp"

#include <algorithm>
#include <cmath>

namespace Neleo {

void ClothSimulationSystem::Update(ECSWorld& world, float dt, const Point3D& gravity) noexcept {
    if (!std::isfinite(dt) || dt <= 1e-6f) return;
    if (!std::isfinite(gravity.x) || !std::isfinite(gravity.y) || !std::isfinite(gravity.z)) return;

    const float frameDt = std::min(dt, 1.0f / 30.0f);
    constexpr uint8_t kSubsteps = 2u;
    const float subDt = frameDt / static_cast<float>(kSubsteps);
    const float invSubDt = 1.0f / subDt;
    const float subDtSq = subDt * subDt;

    world.ForEach<ClothComponent>([&](Entity /*e*/, ClothComponent& cloth) {
        if (!cloth.enabled || cloth.particleCount == 0u) return;

        const uint16_t pCount = std::min<uint16_t>(cloth.particleCount, ClothComponent::MAX_PARTICLES);
        const uint16_t cCount = std::min<uint16_t>(cloth.constraintCount, ClothComponent::MAX_CONSTRAINTS);
        const float safeDamp = (std::isfinite(cloth.damping) && cloth.damping >= 0.0f) ? cloth.damping : 0.08f;
        const float dampFactor = std::clamp(1.0f - safeDamp * subDt, 0.0f, 1.0f);
        const Point3D safeWind{
            std::isfinite(cloth.windForce.x) ? cloth.windForce.x : 0.0f,
            std::isfinite(cloth.windForce.y) ? cloth.windForce.y : 0.0f,
            std::isfinite(cloth.windForce.z) ? cloth.windForce.z : 0.0f
        };
        const Point3D totalAccel = gravity + safeWind;

        std::array<float, ClothComponent::MAX_CONSTRAINTS> lambdas{};
        const uint8_t totalIters = std::clamp<uint8_t>(cloth.solverIterations, 1u, 16u);
        const uint8_t itersPerSubstep = std::max<uint8_t>(
            1u, static_cast<uint8_t>((totalIters + kSubsteps - 1u) / kSubsteps));

        for (uint8_t substep = 0u; substep < kSubsteps; ++substep) {
            // 1. Prediccion de posiciones XPBD
            for (uint16_t i = 0u; i < pCount; ++i) {
                cloth.prevPositions[i] = cloth.positions[i];
                const float w = cloth.invMasses[i];
                if (!std::isfinite(w) || w <= 0.0f) {
                    cloth.velocities[i] = Point3D{0.0f, 0.0f, 0.0f};
                    continue;
                }

                cloth.velocities[i] = (cloth.velocities[i] + (totalAccel * subDt)) * dampFactor;
                cloth.positions[i] = cloth.positions[i] + (cloth.velocities[i] * subDt);
            }

            // 2. Resolucion iterativa de restricciones de distancia XPBD (Macklin et al. 2016)
            lambdas.fill(0.0f);
            for (uint8_t iter = 0u; iter < itersPerSubstep; ++iter) {
                for (uint16_t ci = 0u; ci < cCount; ++ci) {
                    const ClothDistanceConstraint& c = cloth.constraints[ci];
                    if (c.idxA >= pCount || c.idxB >= pCount) continue;

                    const float wA = cloth.invMasses[c.idxA];
                    const float wB = cloth.invMasses[c.idxB];
                    if (!std::isfinite(wA) || !std::isfinite(wB) || wA < 0.0f || wB < 0.0f) continue;
                    const float wSumBase = wA + wB;
                    if (wSumBase <= 0.0f) continue;

                    const Point3D delta = cloth.positions[c.idxA] - cloth.positions[c.idxB];
                    const float lenSq = Point3D::Dot(delta, delta);
                    if (!std::isfinite(lenSq) || lenSq <= 1e-12f) continue;

                    const float len = std::sqrt(lenSq);
                    if (!std::isfinite(c.restLength) || c.restLength < 0.0f) continue;
                    const float err = len - c.restLength;
                    const float alphaTilde = (std::isfinite(c.compliance) && c.compliance >= 0.0f) ? (c.compliance / subDtSq) : 0.0f;
                    const float denom = wSumBase + alphaTilde;
                    if (denom <= 1e-8f) continue;

                    const float dLambda = (-err - alphaTilde * lambdas[ci]) / denom;
                    lambdas[ci] += dLambda;
                    const Point3D dir = delta * (1.0f / len);
                    const Point3D corr = dir * dLambda;

                    if (wA > 0.0f) {
                        cloth.positions[c.idxA] = cloth.positions[c.idxA] + (corr * wA);
                    }
                    if (wB > 0.0f) {
                        cloth.positions[c.idxB] = cloth.positions[c.idxB] - (corr * wB);
                    }
                }
            }

            // 3. Actualizacion de velocidades
            for (uint16_t i = 0u; i < pCount; ++i) {
                const float w = cloth.invMasses[i];
                if (!std::isfinite(w) || w <= 0.0f) {
                    cloth.velocities[i] = Point3D{0.0f, 0.0f, 0.0f};
                } else {
                    cloth.velocities[i] = (cloth.positions[i] - cloth.prevPositions[i]) * invSubDt;
                }
            }
        }
    });
}

} // namespace Neleo
