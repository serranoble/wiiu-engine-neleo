#pragma once

/**
 * @file ClothSimulationSystem.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de ClothSimulationSystem.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 14.6] Sistema ECS de simulacion de tela por restricciones XPBD Zero-Alloc.
 */
class ClothSimulationSystem {
public:
    static void Update(ECSWorld& world,
                       float dt,
                       const Point3D& gravity = Point3D{0.0f, -9.81f, 0.0f}) noexcept;
};

} // namespace Neleo
