#pragma once

/**
 * @file HUDOverlay.hpp
 * @ingroup engine_framework
 * @brief Superposición de HUD de telemetría e información de entrada.
 */

#include "Input/InputManager.hpp"

namespace Neleo {

/**
 * @brief Superposición de HUD de telemetría e información de entrada.
 */
class HUDOverlay {
public:
    /**
     * @brief Renderiza el HUD superpuesto con el estado de entrada y los FPS actuales.
     * @param input Referencia al gestor de entrada activo.
     * @param fps Tasa de cuadros por segundo actual.
     */
    void Render(const InputManager& input, float fps = 60.0f);
};

} // namespace Neleo
