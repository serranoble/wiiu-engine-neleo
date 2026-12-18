#pragma once

/**
 * @file CoreSelfTest.hpp
 * @ingroup engine_core
 * @brief Batería de pruebas deterministas de engine_core.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Diagnostics {

/**
 * @brief Batería de pruebas deterministas de engine_core (PRNG, CryptoHMAC, SpatialBVH, CVar/EngineConfig).
 */
class CoreSelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas deterministas de engine_core y registra sus resultados.
     * @param outReport Reporte de salida donde se acumulan los resultados de cada prueba.
     */
    static void RunAll(EngineSelfTestReport& outReport);
};

} // namespace Neleo::Diagnostics
