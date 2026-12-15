#pragma once

/**
 * @file PhysicsSelfTest.hpp
 * @ingroup engine_physics
 * @brief Declaraciones públicas de PhysicsSelfTest.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Physics {

/**
 * @brief Batería de pruebas deterministas de engine_physics (SpatialHashGrid y volúmenes AABB).
 */
class PhysicsSelfTest {
public:
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Physics
