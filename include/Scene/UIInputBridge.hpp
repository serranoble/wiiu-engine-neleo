#pragma once

/**
 * @file UIInputBridge.hpp
 * @ingroup engine_framework
 * @brief Puente entre InputManager/SoftwareKeyboard/AudioManager y Neleo::UI::UIContext.
 */

#include "Graphics/UI/UIContext.hpp"
#include <cstddef>

namespace Neleo {

/**
 * @brief Construye un snapshot POD UIInputFrame a partir de InputManager (táctil + mandos).
 * @param dt Delta time del fotograma en segundos.
 * @return Estructura UIInputFrame lista para UIContext::BeginFrame.
 */
[[nodiscard]] UI::UIInputFrame BuildUIInputFrame(float dt) noexcept;

/**
 * @brief Ejecuta efectos secundarios solicitados por UIContext (SFX de navegación y SoftwareKeyboard).
 * @param ctx Contexto de UI tras finalizar el fotograma.
 * @param activeTextBuffer Búfer de texto activo si hay un TextInput pendiente (opcional).
 * @param activeTextCapacity Capacidad en bytes de activeTextBuffer.
 */
void DispatchUIFrameSideEffects(UI::UIContext& ctx,
                                char* activeTextBuffer = nullptr,
                                size_t activeTextCapacity = 0u) noexcept;

} // namespace Neleo
