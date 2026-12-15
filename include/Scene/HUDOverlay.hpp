#pragma once

/**
 * @file HUDOverlay.hpp
 * @ingroup engine_framework
 * @brief Declaraciones públicas de HUDOverlay.
 */

#include "Input/InputManager.hpp"

namespace Neleo {

class HUDOverlay {
public:
    void Render(const InputManager& input, float fps = 60.0f);
};

} // namespace Neleo
