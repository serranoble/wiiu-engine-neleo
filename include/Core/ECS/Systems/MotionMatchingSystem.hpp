#pragma once

/**
 * @file MotionMatchingSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de evaluación de Motion Matching sobre AnimatorComponent.
 */

#include "Core/ECS/ECSWorld.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS que evalúa MotionMatchingComponent sobre AnimatorComponent.
 */
class MotionMatchingSystem {
public:
    /**
     * @brief Evalúa los componentes de motion matching y selecciona los clips o transiciones óptimas.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt) noexcept;
};

} // namespace Neleo
