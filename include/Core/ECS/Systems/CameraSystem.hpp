#pragma once

/**
 * @file CameraSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de cálculo de matrices View, Projection y View-Projection de cámaras.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/CameraComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema de cálculo de cámaras 3D orientado a datos (CameraSystem).
 * 
 * Itera linealmente sobre (TransformComponent, CameraComponent).
 * Calcula matrices View, Projection y View-Projection en columna-mayor,
 * eliminando cálculos duplicados en escenas y permitiendo cámaras multi-objetivo.
 */
class CameraSystem {
public:
    /**
     * @brief Recalcula las matrices View, Projection y View-Projection de todas las cámaras activas.
     * @param world Mundo ECS activo.
     */
    static void Update(ECSWorld& world);
};

} // namespace Neleo
