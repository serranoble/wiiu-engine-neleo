#pragma once

/**
 * @file NetSelfTest.hpp
 * @ingroup engine_net
 * @brief Declaraciones públicas de NetSelfTest.
 */

#include "Core/Diagnostics/SelfTestTypes.hpp"

namespace Neleo::Net {

/**
 * @brief Batería de pruebas deterministas de engine_net (Smallest-Three, Snapshot 24 B, ClientPredictionBuffer).
 */
class NetSelfTest {
public:
    static void RunAll(Diagnostics::EngineSelfTestReport& outReport);
};

} // namespace Neleo::Net
