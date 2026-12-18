#pragma once

/**
 * @file PhysicsSelfTest.hpp
 * @ingroup engine_physics
 * @brief Batería de pruebas deterministas para el subsistema de física del motor.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Physics {

/**
 * @brief Batería de pruebas deterministas de engine_physics (SpatialHashGrid y volúmenes AABB).
 */
class PhysicsSelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas unitarias del subsistema de física.
     * @param outReport Reporte de autodiagnóstico donde se registran los resultados.
     */
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Physics
