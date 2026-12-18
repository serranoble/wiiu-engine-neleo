#pragma once

/**
 * @file ClothSimulationSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de simulación de tela por restricciones XPBD Zero-Alloc.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS de simulación de tela por restricciones XPBD Zero-Alloc.
 */
class ClothSimulationSystem {
public:
    /**
     * @brief Avanza la simulación de tela XPBD para todas las entidades con ClothComponent.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     * @param gravity Vector de aceleración gravitacional en espacio de mundo.
     */
    static void Update(ECSWorld& world,
                       float dt,
                       const Point3D& gravity = Point3D{0.0f, -9.81f, 0.0f}) noexcept;
};

} // namespace Neleo
