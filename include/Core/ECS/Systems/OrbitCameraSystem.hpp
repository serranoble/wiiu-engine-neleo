#pragma once

/**
 * @file OrbitCameraSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de cámara orbital en tercera persona con spring-arm, trauma y spline.
 */

#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace Neleo {

class ECSWorld;

/**
 * @brief Sistema avanzado de cámara cinematográfica orbital en 3.ª persona.
 *
 * Gestiona con compatibilidad total hacia atrás:
 * - Rotación orbital horizontal (Yaw) y vertical (Pitch) suave con Stick Derecho.
 * - Zoom continuo (Distancia a target) con botones ZL/ZR o Stick Izquierdo.
 * - Spring-Arm Raycast analítico Ray-AABB y Ray-Sphere contra `Layer_StaticWorld`.
 * - Anticipación de foco por velocidad (`Velocity Look-Ahead`).
 * - Trauma Camera Shake cuadrático (T²) determinista.
 * - Cámara sobre Riel Spline Cúbico de Catmull-Rom (C¹) hasta 8 puntos de control.
 */
class OrbitCameraSystem {
public:
    static constexpr uint32_t MAX_SPLINE_POINTS = 8; ///< Número máximo de puntos de control del riel spline.

    /** @brief Constructor por defecto. */
    OrbitCameraSystem() noexcept = default;
    /** @brief Destructor por defecto. */
    ~OrbitCameraSystem() = default;

    /** @brief Inicializa el estado interno de la cámara orbital. */
    void Initialize() {}

    /**
     * @brief Actualiza la posición, orientación y efectos de la cámara orbital en el frame actual.
     * @param world Mundo ECS activo para consultas de colisión del brazo.
     * @param deltaTime Delta de tiempo del frame en segundos.
     */
    void Update(ECSWorld& world, float deltaTime);

    /**
     * @brief Establece la posición objetivo de la cámara.
     * @param target Coordenadas del objetivo en espacio de mundo.
     */
    void SetTarget(const Point3D& target) noexcept { m_target = target; }

    /**
     * @brief Obtiene la posición objetivo actual de la cámara.
     * @return Coordenadas del objetivo.
     */
    [[nodiscard]] Point3D GetTarget() const noexcept { return m_target; }

    /**
     * @brief Establece la distancia deseada entre la cámara y el objetivo.
     * @param dist Distancia en metros.
     */
    void SetDistance(float dist) noexcept {
        m_distance = dist;
        if (!m_collisionEnabled) {
            m_effectiveDistance = dist;
        }
    }

    /**
     * @brief Obtiene la distancia deseada configurada.
     * @return Distancia en metros.
     */
    [[nodiscard]] float GetDistance() const noexcept { return m_distance; }

    /**
     * @brief Establece los ángulos orbitales de la cámara.
     * @param yawDeg Ángulo horizontal (Yaw) en grados.
     * @param pitchDeg Ángulo vertical (Pitch) en grados.
     */
    void SetAngles(float yawDeg, float pitchDeg) noexcept {
        m_yaw = yawDeg;
        m_pitch = pitchDeg;
    }

    /**
     * @brief Obtiene el ángulo horizontal (Yaw) actual en grados.
     * @return Ángulo Yaw en grados.
     */
    [[nodiscard]] float GetYaw() const noexcept { return m_yaw; }

    /**
     * @brief Obtiene el ángulo vertical (Pitch) actual en grados.
     * @return Ángulo Pitch en grados.
     */
    [[nodiscard]] float GetPitch() const noexcept { return m_pitch; }

    /**
     * @brief Callback opcional para consultar la altura del terreno bajo la cámara y evitar clipping.
     * @param x Coordenada mundial X.
     * @param z Coordenada mundial Z.
     * @param userData Contexto opaco del usuario.
     * @return Altura Y del suelo en (x, z).
     */
    using GroundHeightCallback = float(*)(float x, float z, void* userData);

    /**
     * @brief Habilita o deshabilita el zoom mediante el stick izquierdo.
     * @param enabled true para habilitar; false para deshabilitar.
     */
    void SetLeftStickZoomEnabled(bool enabled) noexcept { m_leftStickZoom = enabled; }

    /**
     * @brief Habilita o deshabilita el zoom mediante los gatillos ZL/ZR.
     * @param enabled true para permitir zoom con gatillos; false cuando el juego los usa para pedales o disparo.
     */
    void SetTriggerZoomEnabled(bool enabled) noexcept { m_triggerZoom = enabled; }

    /**
     * @brief Indica si el zoom con gatillos ZL/ZR está habilitado.
     * @return true si está habilitado.
     */
    [[nodiscard]] bool IsTriggerZoomEnabled() const noexcept { return m_triggerZoom; }

    /**
     * @brief Configura el modo de seguimiento suave del rumbo del objetivo con órbita libre y auto-recentrado.
     * @param targetYawDeg Rumbo objetivo (Yaw) en grados.
     * @param recenterDelaySec Segundos de inactividad del stick derecho antes de recentrar.
     * @param followStiffness Rigidez exponencial de retorno hacia el rumbo objetivo.
     */
    void SetFollowHeading(float targetYawDeg, float recenterDelaySec = 1.5f, float followStiffness = 4.0f) noexcept {
        m_followHeadingEnabled = true;
        m_followTargetYaw = targetYawDeg;
        m_recenterDelaySec = std::max(0.0f, recenterDelaySec);
        m_followStiffness = std::max(0.1f, followStiffness);
    }

    /** @brief Desactiva el modo de seguimiento automático de rumbo. */
    void ClearFollowHeading() noexcept { m_followHeadingEnabled = false; }

    /** @brief Solicita un recentrado inmediato hacia el rumbo objetivo en el siguiente frame. */
    void RequestRecenterNow() noexcept { m_recenterTimer = m_recenterDelaySec; }

    /**
     * @brief Registra un callback de altura de terreno para el Spring-Arm.
     * @param fn Función de consulta de altura Y(x, z) o nullptr para usar solo `m_minGroundY`.
     * @param userData Puntero de contexto opaco pasado al callback.
     */
    void SetGroundHeightCallback(GroundHeightCallback fn, void* userData = nullptr) noexcept {
        m_groundHeightCb = fn;
        m_groundHeightCtx = userData;
    }

    /**
     * @brief Desplaza atómicamente la posición objetivo y de cámara (Floating Origin).
     * @param delta Vector de desplazamiento aplicado al origen del mundo.
     */
    void ShiftOrigin(const Point3D& delta) noexcept {
        m_target = m_target + delta;
        m_camPos = m_camPos + delta;
    }

    /**
     * @brief Habilita o deshabilita la detección de colisiones del brazo Spring-Arm.
     * @param enabled true para activar colisiones; false para desactivar.
     */
    void SetCollisionEnabled(bool enabled) noexcept {
        m_collisionEnabled = enabled;
        if (!enabled) {
            m_effectiveDistance = m_distance;
            m_isCompressing = false;
        }
    }

    /**
     * @brief Indica si la colisión del brazo Spring-Arm está habilitada.
     * @return true si está habilitada.
     */
    [[nodiscard]] bool IsCollisionEnabled() const noexcept { return m_collisionEnabled; }

    /**
     * @brief Obtiene la distancia efectiva tras aplicar la compresión por colisión.
     * @return Distancia efectiva en metros.
     */
    [[nodiscard]] float GetEffectiveDistance() const noexcept { return m_effectiveDistance; }

    /**
     * @brief Indica si el brazo Spring-Arm se encuentra comprimido por un obstáculo.
     * @return true si está comprimido.
     */
    [[nodiscard]] bool IsSpringArmCompressing() const noexcept { return m_isCompressing; }

    /**
     * @brief Establece la velocidad del objetivo para calcular el desplazamiento Look-Ahead.
     * @param velocity Vector de velocidad del objetivo.
     */
    void SetTargetVelocity(const Point3D& velocity) noexcept { m_targetVelocity = velocity; }

    /**
     * @brief Obtiene el desplazamiento actual de anticipación por velocidad.
     * @return Vector de desplazamiento Look-Ahead.
     */
    [[nodiscard]] Point3D GetLookAheadOffset() const noexcept { return m_lookAheadOffset; }

    /**
     * @brief Añade trauma para el efecto de sacudida de cámara (Camera Shake).
     * @param amount Cantidad de trauma a sumar (acotado en [0.0, 1.0]).
     */
    void AddTrauma(float amount) noexcept {
        m_trauma = std::clamp(m_trauma + amount, 0.0f, 1.0f);
    }

    /**
     * @brief Obtiene el nivel de trauma actual en [0.0, 1.0].
     * @return Nivel de trauma.
     */
    [[nodiscard]] float GetTrauma() const noexcept { return m_trauma; }

    /**
     * @brief Configura los puntos de control del riel spline cúbico de Catmull-Rom.
     * @param points Arreglo de puntos de control en espacio de mundo.
     * @param count Número de puntos (máximo MAX_SPLINE_POINTS).
     */
    void SetSplineControlPoints(const Point3D* points, uint32_t count) noexcept;

    /**
     * @brief Activa o desactiva el modo de cámara sobre riel spline.
     * @param active true para activar (requiere al menos 2 puntos de control).
     */
    void SetSplineRailActive(bool active) noexcept {
        m_splineRailActive = (active && m_splineCount >= 2);
    }

    /**
     * @brief Indica si el modo de riel spline está activo.
     * @return true si está activo.
     */
    [[nodiscard]] bool IsSplineRailActive() const noexcept { return m_splineRailActive; }

    /**
     * @brief Evalúa una posición sobre el riel spline en el parámetro normalizado t.
     * @param tNormalized Parámetro normalizado en [0.0, 1.0].
     * @return Posición interpolada sobre el spline.
     */
    [[nodiscard]] Point3D EvaluateSplineAt(float tNormalized) const noexcept;

    /**
     * @brief Obtiene la posición mundial actual de la cámara.
     * @return Posición de la cámara.
     */
    [[nodiscard]] Point3D GetPosition() const noexcept { return m_camPos; }

    /**
     * @brief Obtiene la matriz de vista (View Matrix) calculada para la cámara.
     * @return Matriz de vista 4x4.
     */
    [[nodiscard]] Matrix4x4 GetViewMatrix() const noexcept { return m_viewMatrix; }

    /** @brief Restablece los parámetros de la cámara a sus valores iniciales por defecto. */
    void Reset() noexcept {
        m_yaw = 0.0f;
        m_pitch = 14.0f;
        m_distance = 8.8f;
        m_effectiveDistance = 8.8f;
        m_isCompressing = false;
        m_trauma = 0.0f;
        m_lookAheadOffset = Point3D{0.0f, 0.0f, 0.0f};
        m_targetVelocity = Point3D{0.0f, 0.0f, 0.0f};
        m_splineRailActive = false;
        m_splineT = 0.0f;
    }

    /**
     * @brief Ajusta la distancia de zoom acotándola al rango válido [2.0, 30.0].
     * @param delta Incremento o decremento de distancia en metros.
     */
    void AdjustZoom(float delta) noexcept {
        m_distance += delta;
        if (m_distance < 2.0f) m_distance = 2.0f;
        if (m_distance > 30.0f) m_distance = 30.0f;
    }

private:
    Point3D m_target{0.0f, 1.8f, 0.0f};
    float m_yaw{0.0f};
    float m_pitch{14.0f};
    float m_distance{8.8f};
    bool m_leftStickZoom{true};
    bool m_triggerZoom{true};

    // Follow-heading with free orbit & auto-recenter
    bool m_followHeadingEnabled{false};
    float m_followTargetYaw{0.0f};
    float m_recenterDelaySec{1.5f};
    float m_recenterTimer{0.0f};
    float m_followStiffness{4.0f};

    // Optional terrain height callback for Spring-Arm anti-clipping
    GroundHeightCallback m_groundHeightCb{nullptr};
    void* m_groundHeightCtx{nullptr};

    // Spring-Arm collision state
    bool m_collisionEnabled{false};
    bool m_isCompressing{false};
    float m_effectiveDistance{8.8f};
    float m_minArmLength{1.5f};
    float m_probeRadius{0.28f};
    float m_minGroundY{0.20f};

    // Velocity look-ahead
    Point3D m_targetVelocity{0.0f, 0.0f, 0.0f};
    Point3D m_lookAheadOffset{0.0f, 0.0f, 0.0f};

    // Trauma shake
    float m_trauma{0.0f};
    float m_shakeTime{0.0f};

    // Closed Catmull-Rom Spline Rail
    std::array<Point3D, MAX_SPLINE_POINTS> m_splinePoints{};
    uint32_t m_splineCount{0};
    bool m_splineRailActive{false};
    float m_splineT{0.0f};
    float m_splineSpeed{0.075f};

    Point3D m_camPos{0.0f, 2.5f, 8.8f};
    Matrix4x4 m_viewMatrix{};
};

} // namespace Neleo
