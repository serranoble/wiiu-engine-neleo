#pragma once

/**
 * @file DebugFreeCamera.hpp
 * @ingroup engine_framework
 * @brief Cámara libre universal de depuración para escenas 3D.
 */

#include "Graphics/Math3D.hpp"
#include "Input/VirtualGamepad.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

/**
 * @brief Cámara libre universal de depuración (Zero-Alloc).
 *
 * Permite volar libremente por cualquier escena 3D (`GameScene3D` o `GraphicsQASceneBase`)
 * independientemente de si la simulacion principal esta pausada mediante `GameClock`.
 *
 * Controles unificados (`VirtualGamepad`):
 * - Stick Izquierdo / WASD: desplazamiento horizontal y avance/retroceso relativo a la vista.
 * - Stick Derecho / IJKL: rotacion libre Yaw / Pitch.
 * - ZR / R: ascender; ZL / L: descender.
 * - Clic Stick Izquierdo (L3) o Stick Derecho (R3): turbo de velocidad (2.5x).
 */
class DebugFreeCamera {
public:
    static constexpr float kDegToRad = 3.14159265358979323846f / 180.0f; ///< Factor de conversión de grados a radianes.
    static constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f; ///< Factor de conversión de radianes a grados.

    Point3D position{0.0f, 3.0f, 10.0f}; ///< Posición actual de la cámara en el mundo.
    float yawDeg{0.0f};                  ///< Ángulo de guiñada (yaw) en grados.
    float pitchDeg{-10.0f};              ///< Ángulo de cabeceo (pitch) en grados.
    float moveSpeed{12.0f};              ///< Velocidad base de desplazamiento en unidades por segundo.
    float lookSpeedDeg{110.0f};          ///< Velocidad de rotación en grados por segundo.
    bool active{false};                  ///< Indica si la cámara libre está activa.

    /**
     * @brief Obtiene la instancia única de la cámara libre de depuración.
     * @return Referencia al singleton DebugFreeCamera.
     */
    static DebugFreeCamera& Instance() noexcept {
        static DebugFreeCamera s_instance;
        return s_instance;
    }

    DebugFreeCamera(const DebugFreeCamera&) = delete;
    DebugFreeCamera& operator=(const DebugFreeCamera&) = delete;
    DebugFreeCamera(DebugFreeCamera&&) = delete;
    DebugFreeCamera& operator=(DebugFreeCamera&&) = delete;

    /**
     * @brief Restaura la posición, orientación y velocidades a sus valores por defecto.
     */
    void Reset() noexcept {
        position = Point3D{0.0f, 3.0f, 10.0f};
        yawDeg = 0.0f;
        pitchDeg = -10.0f;
        moveSpeed = 12.0f;
        lookSpeedDeg = 110.0f;
        active = false;
    }

    /**
     * @brief Activa o desactiva la cámara libre.
     * @param enabled true para activar la cámara libre, false para desactivarla.
     */
    void SetActive(bool enabled) noexcept {
        active = enabled;
    }

    /**
     * @brief Indica si la cámara libre está activa.
     * @return true si está activa.
     */
    [[nodiscard]] bool IsActive() const noexcept {
        return active;
    }

    /**
     * @brief Sincroniza la posición y orientación de espera mientras la cámara libre está inactiva,
     *        evitando saltos abruptos al activar `cam.free`.
     * @param camPos Posición actual de la cámara de la escena.
     * @param lookDir Vector de dirección hacia donde mira la cámara.
     */
    void SetStandbyPoseFromLookDir(const Point3D& camPos, const Point3D& lookDir) noexcept {
        if (active) return;
        const Point3D dir = lookDir.Normalized();
        if (dir.Length() < 0.001f) return;
        position = camPos;
        pitchDeg = std::clamp(std::asin(std::clamp(dir.y, -1.0f, 1.0f)) * kRadToDeg, -85.0f, 85.0f);
        yawDeg = std::atan2(dir.x, -dir.z) * kRadToDeg;
    }

    /**
     * @brief Sincroniza la posición y ángulos de espera mientras la cámara libre está inactiva.
     * @param camPos Posición de la cámara en el mundo.
     * @param inYawDeg Ángulo de guiñada (yaw) en grados.
     * @param inPitchDeg Ángulo de cabeceo (pitch) en grados.
     */
    void SetStandbyPoseAngles(const Point3D& camPos, float inYawDeg, float inPitchDeg) noexcept {
        if (active) return;
        position = camPos;
        yawDeg = inYawDeg;
        pitchDeg = std::clamp(inPitchDeg, -85.0f, 85.0f);
    }

    /**
     * @brief Actualiza la posición y orientación de la cámara según la entrada del mando.
     * @param dt Delta de tiempo en segundos.
     * @param pad Estado actual del mando virtual.
     */
    void Update(float dt, const VirtualGamepad& pad) noexcept {
        if (!active || dt <= 0.0f) return;

        // 1. Rotacion libre con Stick Derecho
        if (std::abs(pad.rightStick.x) > 0.01f) {
            yawDeg += pad.rightStick.x * lookSpeedDeg * dt;
        }
        if (std::abs(pad.rightStick.y) > 0.01f) {
            pitchDeg = std::clamp(pitchDeg + pad.rightStick.y * (lookSpeedDeg * 0.75f) * dt, -85.0f, 85.0f);
        }

        // 2. Vectores base de la camara (convencion Yaw=0 -> mirando hacia -Z)
        const Point3D forward = GetForwardVector();
        Point3D right = Point3D::Cross(forward, Point3D{0.0f, 1.0f, 0.0f}).Normalized();
        if (right.Length() < 0.001f) {
            right = Point3D{1.0f, 0.0f, 0.0f};
        }
        constexpr Point3D worldUp{0.0f, 1.0f, 0.0f};

        // 3. Velocidad con turbo opcional
        const float speedMul = (pad.IsHeld(VirtualButton::StickL) || pad.IsHeld(VirtualButton::StickR)) ? 2.5f : 1.0f;
        const float step = moveSpeed * speedMul * dt;

        // 4. Desplazamiento horizontal/longitudinal (Stick Izquierdo) y vertical (ZR/R vs ZL/L)
        if (std::abs(pad.leftStick.x) > 0.01f) {
            position = position + right * (pad.leftStick.x * step);
        }
        if (std::abs(pad.leftStick.y) > 0.01f) {
            position = position + forward * (pad.leftStick.y * step);
        }

        const float upInput = (pad.IsHeld(VirtualButton::ZR) || pad.IsHeld(VirtualButton::R)) ? 1.0f : 0.0f;
        const float downInput = (pad.IsHeld(VirtualButton::ZL) || pad.IsHeld(VirtualButton::L)) ? 1.0f : 0.0f;
        const float vert = upInput - downInput;
        if (std::abs(vert) > 0.01f) {
            position = position + worldUp * (vert * step);
        }
    }

    /**
     * @brief Calcula el vector unitario frontal según los ángulos actuales de yaw y pitch.
     * @return Vector de dirección frontal.
     */
    [[nodiscard]] Point3D GetForwardVector() const noexcept {
        const float radYaw = yawDeg * kDegToRad;
        const float radPitch = pitchDeg * kDegToRad;
        const float cosP = std::cos(radPitch);
        const float sinP = std::sin(radPitch);
        const float sinY = std::sin(radYaw);
        const float cosY = std::cos(radYaw);
        return Point3D{sinY * cosP, sinP, -cosY * cosP};
    }

    /**
     * @brief Obtiene la posición actual de la cámara libre.
     * @return Posición en coordenadas del mundo.
     */
    [[nodiscard]] Point3D GetPosition() const noexcept {
        return position;
    }

    /**
     * @brief Construye la matriz de vista correspondiente a la pose actual de la cámara libre.
     * @return Matriz de vista 4x4.
     */
    [[nodiscard]] Matrix4x4 GetViewMatrix() const noexcept {
        const Point3D forward = GetForwardVector();
        return Matrix4x4::LookAt(position, position + forward, Point3D{0.0f, 1.0f, 0.0f});
    }

private:
    DebugFreeCamera() noexcept = default;
    ~DebugFreeCamera() = default;
};

} // namespace Neleo
