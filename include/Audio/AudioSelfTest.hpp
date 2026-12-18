#pragma once

/**
 * @file AudioSelfTest.hpp
 * @ingroup engine_audio
 * @brief Batería de pruebas deterministas para el subsistema de audio del motor.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Audio {

/**
 * @brief Batería de pruebas deterministas de engine_audio (AudioEngine3D telemetría, listener y mezcla segura).
 */
class AudioSelfTest {
public:
    /**
     * @brief Ejecuta todas las pruebas deterministas del subsistema de audio.
     * @param outReport Reporte donde se registran los resultados de cada prueba.
     */
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Audio
