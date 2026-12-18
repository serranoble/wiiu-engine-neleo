#pragma once

/**
 * @file TransformSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de recálculo de matrices TRS locales y mundiales con jerarquía plana.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/HierarchyComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema de transformación y cinemática espacial 3D (TransformSystem).
 * 
 * Itera linealmente sobre el ComponentPool de TransformComponent y HierarchyComponent.
 * Ejecuta dirty-checking para recalcular matrices TRS únicamente en entidades modificadas,
 * y compone jerarquías espaciales padre-hijo (Flat Scene Graph) con CERO vtables ni allocations.
 */
class TransformSystem {
public:
    /**
     * @brief Recalcula las matrices TRS locales y mundiales de las entidades modificadas.
     * @param world Mundo ECS activo.
     */
    static void Update(ECSWorld& world);
};

} // namespace Neleo
