#pragma once

/**
 * @file VirtualGamepad.hpp
 * @ingroup engine_input
 * @brief Abstracción canónica de mandos virtuales, botones y tipos de dispositivos HID.
 */

#include <cstdint>
#include <cmath>
#include <algorithm>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 8.1] Tipos de dispositivos de interfaz humana soportados.
 */
enum class ControllerType : uint8_t {
    Disconnected = 0,
    GamePadDRC = 1,          // Nintendo Wii U GamePad (VPAD)
    ProController = 2,       // Wii U Pro Controller (WPAD_EXT_PRO_CONTROLLER)
    WiiRemote = 3,           // Wii Remote estándar (WPAD_EXT_CORE) en modo vertical u horizontal
    WiiRemoteNunchuk = 4,    // Wii Remote + Nunchuk (WPAD_EXT_NUNCHUK)
    ClassicController = 5,   // Mando Clásico / Clásico Pro (WPAD_EXT_CLASSIC)
    KeyboardMouse = 6,       // Teclado y ratón nativos de escritorio (Win32/Desktop)
    NativeGamepad = 7        // Mando nativo de escritorio (XInput / ROG Ally / HID)
};

/**
 * @brief [Jason Gregory Cap. 8.4] Máscara canónica de botones virtuales de motor.
 * Estandariza la disposición física de botones Nintendo (A/B/X/Y, L/R/ZL/ZR, D-Pad, +, -).
 */
enum class VirtualButton : uint32_t {
    None        = 0,
    A           = (1u << 0),
    B           = (1u << 1),
    X           = (1u << 2),
    Y           = (1u << 3),
    L           = (1u << 4),
    R           = (1u << 5),
    ZL          = (1u << 6),
    ZR          = (1u << 7),
    Plus        = (1u << 8),   // Start / Pausa
    Minus       = (1u << 9),   // Select / Telemetría
    Home        = (1u << 10),  // Menú Home de la consola
    DPadUp      = (1u << 11),
    DPadDown    = (1u << 12),
    DPadLeft    = (1u << 13),
    DPadRight   = (1u << 14),
    StickL      = (1u << 15),  // L3 (clic en stick izquierdo)
    StickR      = (1u << 16),  // R3 (clic en stick derecho)
    Touch       = (1u << 17)   // Contacto en pantalla táctil resistiva
};

/**
 * @brief Operador OR bit a bit para combinar máscaras de botones virtuales.
 * @param a Primera máscara de botones.
 * @param b Segunda máscara de botones.
 * @return Máscara combinada.
 */
inline constexpr VirtualButton operator|(VirtualButton a, VirtualButton b) noexcept {
    return static_cast<VirtualButton>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

/**
 * @brief Operador AND bit a bit para filtrar máscaras de botones virtuales.
 * @param a Primera máscara de botones.
 * @param b Segunda máscara de botones.
 * @return Máscara resultante de la intersección.
 */
inline constexpr VirtualButton operator&(VirtualButton a, VirtualButton b) noexcept {
    return static_cast<VirtualButton>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

/**
 * @brief Operador NOT bit a bit para invertir una máscara de botones virtuales.
 * @param a Máscara de botones a invertir.
 * @return Máscara invertida.
 */
inline constexpr VirtualButton operator~(VirtualButton a) noexcept {
    return static_cast<VirtualButton>(~static_cast<uint32_t>(a));
}

/**
 * @brief Estado de stick analógico con zona muerta radial procesada.
 */
struct AnalogStick {
    float x{0.0f};          ///< Eje horizontal normalizado `[-1.0, 1.0]` (negativo = izquierda).
    float y{0.0f};          ///< Eje vertical normalizado `[-1.0, 1.0]` (negativo = abajo).
    float magnitude{0.0f};  ///< Magnitud euclidiana filtrada `[0.0, 1.0]`.
};

/**
 * @brief Gatillos analógicos normalizados.
 */
struct AnalogTriggers {
    float left{0.0f};   ///< Gatillo izquierdo analógico `[0.0, 1.0]`.
    float right{0.0f};  ///< Gatillo derecho analógico `[0.0, 1.0]`.
};

/**
 * @brief Datos de orientación y aceleración de sensores inerciales (IMU).
 */
struct MotionState {
    float accX{0.0f};      ///< Aceleración lineal en eje X.
    float accY{0.0f};      ///< Aceleración lineal en eje Y.
    float accZ{0.0f};      ///< Aceleración lineal en eje Z.
    float pitch{0.0f};     ///< Inclinación (cabeceo) en radianes.
    float roll{0.0f};      ///< Alabeo (balanceo) en radianes.
    float yaw{0.0f};       ///< Guiñada (orientación horizontal) en radianes.
    bool hasMotion{false}; ///< Indica si el dispositivo reporta datos IMU válidos.
};

/**
 * @brief Estado de la pantalla táctil resistiva del GamePad DRC o ratón PC.
 */
struct TouchState {
    bool active{false};      ///< Indica si hay contacto táctil o clic izquierdo activo.
    bool justPressed{false}; ///< true únicamente en el fotograma en que inicia el contacto.
    float x{0.0f};           ///< Coordenada X virtual normalizada a resolución 1280x720.
    float y{0.0f};           ///< Coordenada Y virtual normalizada a resolución 1280x720.
};

/**
 * @brief Aplica zona muerta radial continua con remapeo suave de magnitud.
 *
 * Evita la truncación diagonal de la zona muerta axial tradicional,
 * preservando la trayectoria circular y la fluidez analógica de los potenciómetros.
 *
 * @param rawX Lectura cruda del eje X.
 * @param rawY Lectura cruda del eje Y.
 * @param deadzone Radio de la zona muerta radial.
 * @param maxVal Valor máximo esperado de lectura cruda.
 * @return Estructura AnalogStick normalizada y filtrada.
 */
inline AnalogStick ApplyRadialDeadzone(float rawX, float rawY, float deadzone = 0.18f, float maxVal = 1.0f) noexcept {
    float mag = std::sqrt(rawX * rawX + rawY * rawY);
    if (mag <= deadzone) {
        return {0.0f, 0.0f, 0.0f};
    }
    float legalRange = maxVal - deadzone;
    if (legalRange <= 0.0001f) {
        return {0.0f, 0.0f, 0.0f};
    }
    float normalizedMag = std::min(1.0f, (mag - deadzone) / legalRange);
    float scale = normalizedMag / mag;
    return {rawX * scale, rawY * scale, normalizedMag};
}

/**
 * @brief [Jason Gregory Cap. 8.5: "Input Engine Architecture - Gamepad Abstraction Layer"]
 * Representación canónica de un controlador virtual por jugador.
 */
struct VirtualGamepad {
    ControllerType type{ControllerType::Disconnected}; ///< Tipo de controlador físico conectado.
    bool isConnected{false};                           ///< Indica si el mando está conectado.
    uint8_t batteryLevel{100};                         ///< Nivel de batería en porcentaje `[0, 100]`.
    uint32_t buttonsHold{0};                           ///< Máscara de botones mantenidos en este fotograma.
    uint32_t buttonsTrigger{0};                        ///< Máscara de botones presionados en este fotograma (flanco de subida).
    uint32_t buttonsRelease{0};                        ///< Máscara de botones liberados en este fotograma (flanco de bajada).
    AnalogStick leftStick;                             ///< Estado del stick analógico izquierdo.
    AnalogStick rightStick;                            ///< Estado del stick analógico derecho.
    AnalogTriggers triggers;                           ///< Estado de los gatillos analógicos.
    MotionState motion;                                ///< Estado de los sensores inerciales (IMU).
    TouchState touch;                                  ///< Estado de la pantalla táctil o puntero.

    /**
     * @brief Indica si un botón virtual se mantiene presionado.
     * @param btn Botón virtual a consultar.
     * @return true si el botón está presionado.
     */
    [[nodiscard]] constexpr bool IsHeld(VirtualButton btn) const noexcept {
        return (buttonsHold & static_cast<uint32_t>(btn)) != 0;
    }

    /**
     * @brief Indica si un botón virtual fue presionado en el fotograma actual.
     * @param btn Botón virtual a consultar.
     * @return true si ocurrió un flanco de subida en este fotograma.
     */
    [[nodiscard]] constexpr bool WasJustPressed(VirtualButton btn) const noexcept {
        return (buttonsTrigger & static_cast<uint32_t>(btn)) != 0;
    }

    /**
     * @brief Indica si un botón virtual fue liberado en el fotograma actual.
     * @param btn Botón virtual a consultar.
     * @return true si ocurrió un flanco de bajada en este fotograma.
     */
    [[nodiscard]] constexpr bool WasJustReleased(VirtualButton btn) const noexcept {
        return (buttonsRelease & static_cast<uint32_t>(btn)) != 0;
    }

    /**
     * @brief Indica si hay al menos un botón mantenido actualmente.
     * @return true si cualquier botón está presionado.
     */
    [[nodiscard]] constexpr bool IsAnyButtonHeld() const noexcept {
        return buttonsHold != 0;
    }

    /**
     * @brief Indica si algún botón fue disparado en el fotograma actual.
     * @return true si al menos un botón tuvo flanco de subida.
     */
    [[nodiscard]] constexpr bool IsAnyButtonTriggered() const noexcept {
        return buttonsTrigger != 0;
    }
};

} // namespace Neleo
