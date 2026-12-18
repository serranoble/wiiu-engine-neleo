#pragma once

/**
 * @file AISelfTest.hpp
 * @ingroup engine_ai
 * @brief Batería de pruebas deterministas para el subsistema de inteligencia artificial.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::AI {

/**
 * @brief Batería de pruebas deterministas de engine_ai (NavGraph + AStarPathfinder y SteeringBehaviors).
 */
class AISelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas unitarias del subsistema de inteligencia artificial.
     * @param outReport Reporte de autodiagnóstico donde se registran los resultados.
     */
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::AI
