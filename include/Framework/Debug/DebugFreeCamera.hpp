#pragma once

/**
 * @file DebugFreeCamera.hpp
 * @ingroup engine_framework
 * @brief Declaraciones públicas de DebugFreeCamera.
 */

#include "Graphics/Math3D.hpp"
#include "Input/VirtualGamepad.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

/**
 * @brief [Fase 4a - Jason Gregory Cap. 10.5] Camara Libre Universal de Depuracion (Zero-Alloc).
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
    static constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    static constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;

    Point3D position{0.0f, 3.0f, 10.0f};
    float yawDeg{0.0f};
    float pitchDeg{-10.0f};
    float moveSpeed{12.0f};
    float lookSpeedDeg{110.0f};
    bool active{false};

    static DebugFreeCamera& Instance() noexcept {
        static DebugFreeCamera s_instance;
        return s_instance;
    }

    DebugFreeCamera(const DebugFreeCamera&) = delete;
    DebugFreeCamera& operator=(const DebugFreeCamera&) = delete;
    DebugFreeCamera(DebugFreeCamera&&) = delete;
    DebugFreeCamera& operator=(DebugFreeCamera&&) = delete;

    void Reset() noexcept {
        position = Point3D{0.0f, 3.0f, 10.0f};
        yawDeg = 0.0f;
        pitchDeg = -10.0f;
        moveSpeed = 12.0f;
        lookSpeedDeg = 110.0f;
        active = false;
    }

    void SetActive(bool enabled) noexcept {
        active = enabled;
    }

    [[nodiscard]] bool IsActive() const noexcept {
        return active;
    }

    /**
     * @brief Sincroniza la posicion/orientacion de espera mientras la camara libre esta inactiva,
     *        evitando saltos abruptos al activar `cam.free`.
     */
    void SetStandbyPoseFromLookDir(const Point3D& camPos, const Point3D& lookDir) noexcept {
        if (active) return;
        const Point3D dir = lookDir.Normalized();
        if (dir.Length() < 0.001f) return;
        position = camPos;
        pitchDeg = std::clamp(std::asin(std::clamp(dir.y, -1.0f, 1.0f)) * kRadToDeg, -85.0f, 85.0f);
        yawDeg = std::atan2(dir.x, -dir.z) * kRadToDeg;
    }

    void SetStandbyPoseAngles(const Point3D& camPos, float inYawDeg, float inPitchDeg) noexcept {
        if (active) return;
        position = camPos;
        yawDeg = inYawDeg;
        pitchDeg = std::clamp(inPitchDeg, -85.0f, 85.0f);
    }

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

    [[nodiscard]] Point3D GetForwardVector() const noexcept {
        const float radYaw = yawDeg * kDegToRad;
        const float radPitch = pitchDeg * kDegToRad;
        const float cosP = std::cos(radPitch);
        const float sinP = std::sin(radPitch);
        const float sinY = std::sin(radYaw);
        const float cosY = std::cos(radYaw);
        return Point3D{sinY * cosP, sinP, -cosY * cosP};
    }

    [[nodiscard]] Point3D GetPosition() const noexcept {
        return position;
    }

    [[nodiscard]] Matrix4x4 GetViewMatrix() const noexcept {
        const Point3D forward = GetForwardVector();
        return Matrix4x4::LookAt(position, position + forward, Point3D{0.0f, 1.0f, 0.0f});
    }

private:
    DebugFreeCamera() noexcept = default;
    ~DebugFreeCamera() = default;
};

} // namespace Neleo
