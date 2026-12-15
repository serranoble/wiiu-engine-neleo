#pragma once

/**
 * @file MotionMatchingSystem.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de MotionMatchingSystem.
 */

#include "Core/ECS/ECSWorld.hpp"

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 13.12] Sistema ECS que evalua MotionMatchingComponent sobre AnimatorComponent.
 */
class MotionMatchingSystem {
public:
    static void Update(ECSWorld& world, float dt) noexcept;
};

} // namespace Neleo
