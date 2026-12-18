#pragma once

/**
 * @file InputSelfTest.hpp
 * @ingroup engine_input
 * @brief Batería de pruebas deterministas para el subsistema de entrada del motor.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Input {

/**
 * @brief Batería de pruebas deterministas de engine_input (Zona Muerta Radial e InputContextStack).
 */
class InputSelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas deterministas del subsistema de entrada.
     * @param outReport Reporte donde se registran los resultados de cada prueba.
     */
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Input
