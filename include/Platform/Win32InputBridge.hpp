#pragma once

/**
 * @file Win32InputBridge.hpp
 * @ingroup engine_framework
 * @brief Estructura puente Zero-Alloc de entrada entre el bucle Win32 y el muestreador HID.
 */

#include <array>
#include <cstdint>

namespace Neleo::Platform {

/**
 * @brief Estado interno compartido (Zero-Alloc, sin headers de SO) entre el bucle de mensajes Win32
 *        (`WindowWin32`) y el muestreador HID (`InputWin32`).
 */
struct Win32InputBridge {
    /** @brief Número de códigos de tecla virtual Win32 soportados. */
    static constexpr size_t NUM_VIRTUAL_KEYS = 256u;
    /** @brief Máximo de caracteres escritos encolados por fotograma. */
    static constexpr size_t MAX_TYPED_CHARS = 16u;

    std::array<bool, NUM_VIRTUAL_KEYS> keysDown{};    ///< Estado mantenido de teclas virtuales.
    std::array<bool, NUM_VIRTUAL_KEYS> keysPressed{}; ///< Flanco de subida de teclas virtuales en el fotograma.
    std::array<char, MAX_TYPED_CHARS> typedChars{};   ///< Caracteres ASCII capturados mediante WM_CHAR.
    uint8_t typedCharCount{0u};                       ///< Cantidad de caracteres válidos en `typedChars`.

    bool mouseLeftDown{false};                        ///< Indica si el botón izquierdo del ratón está presionado.
    bool mouseLeftPressed{false};                     ///< Flanco de subida del botón izquierdo del ratón.
    float pointerX{0.0f};                             ///< Coordenada X del puntero en espacio lógico 1280x720.
    float pointerY{0.0f};                             ///< Coordenada Y del puntero en espacio lógico 1280x720.

    bool quitRequested{false};                        ///< Indica si se solicitó el cierre de la ventana.
    bool toggleFullscreenRequested{false};            ///< Indica si se solicitó alternar pantalla completa.
    bool textInputCapture{false};                     ///< Suprime el mapeo QWERTY a gamepad durante captura de texto modal.

    // Rectángulo del viewport 16:9 activo dentro de la ventana cliente (píxeles reales)
    int viewportX{0};                                 ///< Coordenada X del viewport 16:9 en píxeles de cliente.
    int viewportY{0};                                 ///< Coordenada Y del viewport 16:9 en píxeles de cliente.
    int viewportW{1280};                              ///< Ancho del viewport 16:9 en píxeles de cliente.
    int viewportH{720};                               ///< Alto del viewport 16:9 en píxeles de cliente.

    /**
     * @brief Encola un carácter ASCII recibido desde el bucle de mensajes Win32.
     * @param ch Carácter a registrar si hay espacio disponible.
     */
    void PushTypedChar(char ch) noexcept {
        if (typedCharCount < MAX_TYPED_CHARS) {
            typedChars[typedCharCount++] = ch;
        }
    }

    /** @brief Limpia el búfer de caracteres escritos acumulados. */
    void ClearTypedChars() noexcept {
        typedCharCount = 0u;
    }

    /** @brief Reinicia los flancos de subida y eventos transitorios al finalizar el fotograma. */
    void ConsumeFrameEdges() noexcept {
        keysPressed.fill(false);
        typedCharCount = 0u;
        mouseLeftPressed = false;
        toggleFullscreenRequested = false;
    }
};

/**
 * @brief Obtiene la instancia compartida del puente de entrada Win32.
 * @return Referencia mutable a Win32InputBridge.
 */
[[nodiscard]] Win32InputBridge& GetWin32InputBridge() noexcept;

} // namespace Neleo::Platform
