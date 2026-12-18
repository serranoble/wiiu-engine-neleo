#pragma once

/**
 * @file NetSelfTest.hpp
 * @ingroup engine_net
 * @brief Batería de pruebas deterministas para el subsistema de red del motor.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Net {

/**
 * @brief Batería de pruebas deterministas de engine_net (Smallest-Three, Snapshot 24 B, ClientPredictionBuffer).
 */
class NetSelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas deterministas del subsistema de red.
     * @param outReport Reporte donde se registran los resultados de cada prueba.
     */
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Net
