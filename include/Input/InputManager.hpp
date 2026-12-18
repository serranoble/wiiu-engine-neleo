#pragma once

/**
 * @file InputManager.hpp
 * @ingroup engine_input
 * @brief Gestor centralizado de entrada multiplataforma, acciones, contexto y hápticos.
 */

#include "Core/StackString.hpp"
#include "Input/VirtualGamepad.hpp"
#include "Input/ActionMapping.hpp"
#include "Input/InputContextStack.hpp"
#include "Input/RumbleManager.hpp"
#include <atomic>
#include <array>
#include <cstddef>
#include <string_view>

namespace Neleo {

/** @brief Estado de un stick analógico normalizado en `[-1, 1]`. */
struct StickState {
    float x{0.0f}; ///< Eje horizontal.
    float y{0.0f}; ///< Eje vertical.
};

/**
 * @brief Búfer Zero-Alloc de entrada de texto y teclas de control para la Consola In-Game.
 */
struct DebugTextInputState {
    static constexpr size_t MAX_CHARS = 16u; ///< Máximo de caracteres capturados por fotograma.
    std::array<char, MAX_CHARS> chars{}; ///< Caracteres ASCII capturados.
    uint8_t charCount{0u}; ///< Número de caracteres válidos en `chars`.
    bool enterPressed{false}; ///< Tecla Enter pulsada.
    bool backspacePressed{false}; ///< Tecla Backspace pulsada.
    bool escapePressed{false}; ///< Tecla Escape pulsada.
    bool upPressed{false}; ///< Flecha arriba pulsada.
    bool downPressed{false}; ///< Flecha abajo pulsada.

    /** @brief Reinicia el estado de entrada de texto para el siguiente fotograma. */
    void Reset() noexcept {
        charCount = 0u;
        enterPressed = false;
        backspacePressed = false;
        escapePressed = false;
        upPressed = false;
        downPressed = false;
    }
};

/**
 * @brief [Jason Gregory Cap. 8: "Human Interface Devices - HID"]
 * Gestor Central de Entrada de Hardware y Capa de Abstracción Multi-Mando (HAL).
 * 
 * Soporta de forma simultánea:
 * - Nintendo Wii U GamePad (VPAD con touch calibrado y sensores IMU)
 * - Wii U Pro Controller (WPAD_EXT_PRO_CONTROLLER)
 * - Wii Remote independiente en modo vertical u horizontal (WPAD_EXT_CORE)
 * - Wii Remote + Nunchuk (WPAD_EXT_NUNCHUK)
 * - Classic Controller / Classic Controller Pro (WPAD_EXT_CLASSIC)
 * - Teclado, ratón, táctil y mandos XInput nativos en Windows / ROG Ally
 * 
 * Proporciona filtrado de zona muerta radial continuo, flancos de subida y bajada,
 * y mapeo abstracto de acciones para desacoplar el hardware de la simulación 3D.
 */
class InputManager {
public:
    static constexpr size_t MAX_PLAYERS = 4; ///< Máximo de jugadores locales soportados.

    /** @brief Devuelve la instancia singleton del gestor de entrada. @return Referencia a la instancia única. */
    static InputManager& Instance() {
        static InputManager instance;
        return instance;
    }

    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;
    InputManager(InputManager&&) = delete;
    InputManager& operator=(InputManager&&) = delete;

    /** @brief Inicializa los subsistemas de entrada de plataforma (VPAD/WPAD o Win32/XInput). */
    void Init();

    /**
     * @brief Sondea los dispositivos HID y actualiza el estado de los gamepads virtuales.
     * @param outRunning Se establece en `false` si el sistema solicita cerrar la aplicación.
     * @param dt Delta time en segundos.
     */
    void Update(bool& outRunning, float dt = 0.016f);

    /** @name API Moderna (HAL, VirtualGamepad y Contextos)
     *  @{ */
    /**
     * @brief Obtiene una referencia constante al mando virtual de un jugador.
     * @param player Índice del jugador (`0` a `MAX_PLAYERS - 1`).
     * @return Referencia constante al VirtualGamepad.
     */
    [[nodiscard]] const VirtualGamepad& GetGamepad(size_t player = 0) const noexcept {
        return (player < MAX_PLAYERS) ? m_gamepads[player] : m_gamepads[0];
    }

    /**
     * @brief Obtiene una referencia mutable al mando virtual de un jugador.
     * @param player Índice del jugador (`0` a `MAX_PLAYERS - 1`).
     * @return Referencia mutable al VirtualGamepad.
     */
    [[nodiscard]] VirtualGamepad& GetGamepad(size_t player = 0) noexcept {
        return (player < MAX_PLAYERS) ? m_gamepads[player] : m_gamepads[0];
    }

    /**
     * @brief Cuenta cuántos mandos virtuales están conectados actualmente.
     * @return Número de mandos conectados.
     */
    [[nodiscard]] size_t GetConnectedGamepadCount() const noexcept;

    /**
     * @brief Obtiene el valor de eje de una acción lógica para un jugador.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return Valor normalizado del eje.
     */
    [[nodiscard]] float GetActionAxis(InputAction action, size_t player = 0) const noexcept {
        return ActionMap::GetAxis(GetGamepad(player), action);
    }

    /**
     * @brief Indica si una acción lógica se mantiene activa para un jugador.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return true si la acción está activa.
     */
    [[nodiscard]] bool IsActionHeld(InputAction action, size_t player = 0) const noexcept {
        return ActionMap::IsActionHeld(GetGamepad(player), action);
    }

    /**
     * @brief Indica si una acción lógica fue disparada en este fotograma para un jugador.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return true si ocurrió un flanco de subida.
     */
    [[nodiscard]] bool WasActionTriggered(InputAction action, size_t player = 0) const noexcept {
        return ActionMap::WasActionTriggered(GetGamepad(player), action);
    }

    /**
     * @brief Obtiene la pila jerárquica de contextos de entrada.
     * @return Referencia mutable a InputContextStack.
     */
    [[nodiscard]] InputContextStack& GetContextStack() noexcept { return m_contextStack; }

    /**
     * @brief Obtiene la pila jerárquica de contextos de entrada en modo solo lectura.
     * @return Referencia constante a InputContextStack.
     */
    [[nodiscard]] const InputContextStack& GetContextStack() const noexcept { return m_contextStack; }

    /**
     * @brief Obtiene el valor de eje de una acción si está permitida en el contexto dado.
     * @param ctx Contexto de entrada que realiza la consulta.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return Valor del eje o `0.0f` si el contexto no tiene permiso.
     */
    [[nodiscard]] float GetActionAxisInContext(InputContext ctx, InputAction action, size_t player = 0) const noexcept {
        return m_contextStack.IsActionAllowed(ctx, action) ? GetActionAxis(action, player) : 0.0f;
    }

    /**
     * @brief Indica si una acción se mantiene activa y está permitida en el contexto dado.
     * @param ctx Contexto de entrada que realiza la consulta.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return true si está permitida y activa.
     */
    [[nodiscard]] bool IsActionHeldInContext(InputContext ctx, InputAction action, size_t player = 0) const noexcept {
        return m_contextStack.IsActionAllowed(ctx, action) && IsActionHeld(action, player);
    }

    /**
     * @brief Indica si una acción fue disparada en este fotograma y está permitida en el contexto dado.
     * @param ctx Contexto de entrada que realiza la consulta.
     * @param action Acción lógica consultada.
     * @param player Índice del jugador.
     * @return true si está permitida y fue disparada.
     */
    [[nodiscard]] bool WasActionTriggeredInContext(InputContext ctx, InputAction action, size_t player = 0) const noexcept {
        return m_contextStack.IsActionAllowed(ctx, action) && WasActionTriggered(action, player);
    }
    /** @} */

    /** @name Guardia de desconexión HID y callbacks
     *  @{ */
    /** @brief Tipo de función callback invocada al desconectarse un mando. */
    using DisconnectCallback = void (*)(size_t playerIndex, void* userData);

    /**
     * @brief Activa o desactiva la pausa automática al desconectarse un mando.
     * @param enabled true para habilitar la pausa automática.
     */
    void SetAutoPauseOnDisconnect(bool enabled) noexcept { m_autoPauseOnDisconnect = enabled; }

    /**
     * @brief Indica si está habilitada la pausa automática por desconexión de mando.
     * @return true si está habilitada.
     */
    [[nodiscard]] bool IsAutoPauseOnDisconnectEnabled() const noexcept { return m_autoPauseOnDisconnect; }

    /**
     * @brief Registra un callback para notificar desconexiones de mandos.
     * @param cb Puntero a la función callback.
     * @param userData Puntero opaco pasado al callback.
     */
    void SetDisconnectCallback(DisconnectCallback cb, void* userData = nullptr) noexcept {
        m_disconnectCallback = cb;
        m_disconnectUserData = userData;
    }

    /**
     * @brief Indica si algún mando se desconectó durante el fotograma actual.
     * @return true si hubo una desconexión en este fotograma.
     */
    [[nodiscard]] bool WasControllerDisconnectedThisFrame() const noexcept { return m_controllerDisconnectedThisFrame; }

    /**
     * @brief Obtiene el índice del último jugador cuyo mando se desconectó.
     * @return Índice del jugador.
     */
    [[nodiscard]] size_t GetLastDisconnectedPlayer() const noexcept { return m_lastDisconnectedPlayer; }

    /** @brief Tipo de función callback para reproducir sonido al disparar una acción. */
    using ActionSoundCallback = void(*)(void* userData);

    /**
     * @brief Registra un callback para reproducir retroalimentación sonora de acciones.
     * @param cb Puntero a la función callback.
     * @param userData Puntero opaco pasado al callback.
     */
    void SetActionSoundCallback(ActionSoundCallback cb, void* userData = nullptr) noexcept {
        m_actionSoundCallback = cb;
        m_actionSoundUserData = userData;
    }
    /** @} */

    /** @name Consultas de retrocompatibilidad y utilidades de depuración
     *  @{ */
    /** @brief Indica si se disparó una acción genérica en este fotograma. @return true si se disparó una acción; false en caso contrario. */
    [[nodiscard]] bool WasActionTriggeredThisFrame() const noexcept { return m_actionTriggeredThisFrame; }

    /**
     * @brief Registra el disparo de una acción con su nombre de origen para telemetría.
     * @param sourceName Nombre descriptivo del botón o fuente.
     */
    void TriggerAction(std::string_view sourceName);

    /** @brief Obtiene el estado táctil o de puntero heredado. @return Referencia constante al estado táctil. */
    [[nodiscard]] const TouchState& GetTouchState() const noexcept { return m_touchState; }
    /** @brief Obtiene el estado del stick izquierdo heredado. @return Referencia constante al estado del stick izquierdo. */
    [[nodiscard]] const StickState& GetLeftStick() const noexcept { return m_leftStick; }
    /** @brief Obtiene el estado del stick derecho heredado. @return Referencia constante al estado del stick derecho. */
    [[nodiscard]] const StickState& GetRightStick() const noexcept { return m_rightStick; }
    /** @brief Indica si hay algún botón mantenido en el estado heredado. @return true si hay al menos un botón mantenido. */
    [[nodiscard]] bool IsButtonHeld() const noexcept { return m_buttonHeld; }
    /** @brief Obtiene el contador acumulado de pulsaciones de botón. @return Número total de pulsaciones registradas. */
    [[nodiscard]] int GetButtonPressCount() const noexcept { return m_buttonPressCount; }
    /** @brief Obtiene el nombre del último botón pulsado. @return Referencia constante al nombre del botón. */
    [[nodiscard]] const StackString<32>& GetLastButtonName() const noexcept { return m_lastButtonName; }
    /** @brief Obtiene el temporizador de destello visual tras una pulsación. @return Tiempo restante del destello en segundos. */
    [[nodiscard]] float GetFlashTimer() const noexcept { return m_flashTimer; }
    /** @brief Indica si se solicitó retroceder o cancelar en este fotograma. @return true si se solicitó retroceder. */
    [[nodiscard]] bool IsBackRequested() const noexcept { return m_backRequested; }
    /** @brief Indica si se solicitó pausar en este fotograma. @return true si se solicitó pausa. */
    [[nodiscard]] bool IsPauseRequested() const noexcept { return m_pauseRequested; }
    /** @brief Limpia la solicitud pendiente de pausa. */
    void ConsumePauseRequest() noexcept { m_pauseRequested = false; }
    /** @brief Indica si se solicitó abrir el monitor de recursos. @return true si se solicitó abrir el monitor. */
    [[nodiscard]] bool IsResourceMonitorRequested() const noexcept { return m_resourceMonitorRequested; }
    /** @brief Limpia la solicitud pendiente del monitor de recursos. */
    void ConsumeResourceMonitorRequest() noexcept { m_resourceMonitorRequested = false; }
    /** @brief Indica si se solicitó alternar la consola de depuración. @return true si se solicitó alternar la consola. */
    [[nodiscard]] bool WasConsoleToggleRequested() const noexcept { return m_consoleToggleRequested; }
    /** @brief Limpia la solicitud pendiente de consola de depuración. */
    void ConsumeConsoleToggleRequest() noexcept { m_consoleToggleRequested = false; }
    /** @brief Indica si se solicitó capturar una pantalla. @return true si se solicitó captura de pantalla. */
    [[nodiscard]] bool WasScreenshotRequested() const noexcept { return m_screenshotRequested; }
    /** @brief Limpia la solicitud pendiente de captura de pantalla. */
    void ConsumeScreenshotRequest() noexcept { m_screenshotRequested = false; }
    /**
     * @brief Activa o desactiva la captura de texto para la consola de depuración.
     * @param enabled true para capturar caracteres escritos.
     */
    void SetDebugTextCapture(bool enabled) noexcept { m_debugTextCapture = enabled; }
    /** @brief Indica si la captura de texto de depuración está activa. @return true si la captura de texto está habilitada. */
    [[nodiscard]] bool IsDebugTextCaptureEnabled() const noexcept { return m_debugTextCapture; }
    /** @brief Obtiene el estado actual de entrada de texto de depuración. @return Referencia constante al estado de entrada de texto. */
    [[nodiscard]] const DebugTextInputState& GetDebugTextInput() const noexcept { return m_debugTextInput; }
    /** @brief Indica si se solicitó salir de la aplicación. @return true si se solicitó el cierre. */
    [[nodiscard]] bool IsExitRequested() const noexcept { return m_exitRequested.load(std::memory_order_acquire); }
    /** @brief Solicita el cierre ordenado de la aplicación. */
    void RequestExit() noexcept { m_exitRequested.store(true, std::memory_order_release); }
    /** @brief Limpia la solicitud pendiente de salida. */
    void ConsumeExitRequest() noexcept { m_exitRequested.store(false, std::memory_order_release); }
    /** @brief Obtiene la máscara heredada de botones mantenidos. @return Máscara de bits de botones mantenidos. */
    [[nodiscard]] uint32_t GetButtonsHold() const noexcept { return m_buttonsHold; }
    /** @brief Obtiene la máscara heredada de botones disparados. @return Máscara de bits de botones disparados. */
    [[nodiscard]] uint32_t GetButtonsTrigger() const noexcept { return m_buttonsTrigger; }
    /**
     * @brief Indica si la máscara de botones indicada se mantiene pulsada.
     * @param buttonMask Máscara de bits de botones.
     * @return true si alguno de los botones de la máscara está pulsado.
     */
    [[nodiscard]] bool IsButtonHeld(uint32_t buttonMask) const noexcept { return (m_buttonsHold & buttonMask) != 0; }
    /**
     * @brief Indica si la máscara de botones indicada fue disparada en este fotograma.
     * @param buttonMask Máscara de bits de botones.
     * @return true si alguno de los botones de la máscara fue disparado.
     */
    [[nodiscard]] bool IsButtonTriggered(uint32_t buttonMask) const noexcept { return (m_buttonsTrigger & buttonMask) != 0; }

    /** @brief Limpia flancos de disparo (triggers/releases/touch.justPressed) sin perder el estado mantenido. */
    void ClearFrameTriggers() noexcept {
        for (size_t p = 0u; p < MAX_PLAYERS; ++p) {
            m_gamepads[p].buttonsTrigger = 0u;
            m_gamepads[p].buttonsRelease = 0u;
            m_gamepads[p].touch.justPressed = false;
        }
        m_buttonsTrigger = 0u;
        m_touchState.justPressed = false;
        m_actionTriggeredThisFrame = false;
        m_backRequested = false;
        m_pauseRequested = false;
        m_consoleToggleRequested = false;
        m_screenshotRequested = false;
        m_debugTextInput.Reset();
    }
    /** @} */

private:
    InputManager() = default;
    ~InputManager();

    void PollPlatformEvents(bool& outRunning);
    void PollWiiUHardware(float dt);
    void PollDesktopHardware(bool& outRunning);

    VirtualGamepad m_gamepads[MAX_PLAYERS]{};
    bool m_prevConnected[MAX_PLAYERS]{};
    InputContextStack m_contextStack{};
    bool m_autoPauseOnDisconnect{true};
    bool m_controllerDisconnectedThisFrame{false};
    size_t m_lastDisconnectedPlayer{0};
    DisconnectCallback m_disconnectCallback{nullptr};
    void* m_disconnectUserData{nullptr};
    ActionSoundCallback m_actionSoundCallback{nullptr};
    void* m_actionSoundUserData{nullptr};

    bool m_actionTriggeredThisFrame{false};
    bool m_backRequested{false};
    bool m_pauseRequested{false};
    bool m_resourceMonitorRequested{false};
    bool m_consoleToggleRequested{false};
    bool m_screenshotRequested{false};
    bool m_debugTextCapture{false};
    DebugTextInputState m_debugTextInput{};
    std::atomic<bool> m_exitRequested{false};
    uint32_t m_buttonsHold{0};
    uint32_t m_buttonsTrigger{0};
    TouchState m_touchState{};
    StickState m_leftStick{};
    StickState m_rightStick{};
    bool m_buttonHeld{false};
    bool m_prevTouched{false};
    bool m_prevMousePressed{false};
    int m_buttonPressCount{0};
    StackString<32> m_lastButtonName{"NINGUNO"};
    float m_flashTimer{0.0f};
    float m_touchDebounceTimer{0.0f};
};

} // namespace Neleo
