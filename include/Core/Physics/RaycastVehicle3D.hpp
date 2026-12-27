#pragma once

/**
 * @file RaycastVehicle3D.hpp
 * @ingroup engine_physics
 * @brief Solver 6-DOF de vehículo por raycasts de suspensión con bump-stops, barras estabilizadoras y fricción combinada.
 */

#include "Core/Physics/HeightfieldGrid.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo::Physics {

/**
 * @brief Callback genérico de consulta de terreno para `RaycastVehicle3D`.
 * @param x Coordenada mundial X.
 * @param z Coordenada mundial Z.
 * @param outNormal Normal unitaria de salida (puede ser nullptr).
 * @param userData Contexto opaco del usuario.
 * @return Altura Y del suelo bajo (x, z).
 */
using VehicleGroundQueryFn = float(*)(float x, float z, Point3D* outNormal, void* userData);

/** @brief Configuración física de una rueda individual del vehículo. */
struct VehicleWheelConfig {
    Point3D localAnchor{0.0f, 0.0f, 0.0f}; ///< Punto de anclaje superior en espacio local del chasis.
    float restLength{0.48f};               ///< Longitud natural del resorte en metros.
    float maxCompression{0.28f};           ///< Recorrido máximo de compresión antes de bump-stop en metros.
    float wheelRadius{0.34f};              ///< Radio de la rueda en metros.
    float springStiffness{28000.0f};       ///< Constante elástica del resorte (N/m).
    float damperCompression{3600.0f};      ///< Amortiguación en compresión (N·s/m).
    float damperRebound{4200.0f};          ///< Amortiguación en extensión (N·s/m).
    float tireGrip{1.15f};                 ///< Coeficiente de agarre del neumático.
    bool steerable{false};                 ///< true si la rueda gira con el volante.
    bool driven{true};                     ///< true si la rueda recibe torque motor.
};

/** @brief Estado dinámico resultante de una rueda tras cada paso de física. */
struct VehicleWheelState {
    bool inContact{false};     ///< Indica si la rueda está tocando el suelo.
    float compression{0.0f};   ///< Compresión actual del resorte en metros.
    float suspensionForce{0.0f}; ///< Fuerza vertical aplicada por el resorte+amortiguador+bump-stop (N).
    float wheelSpinRad{0.0f};  ///< Ángulo acumulado de rotación de la rueda en radianes.
    Point3D contactPoint{0.0f, 0.0f, 0.0f}; ///< Punto mundial de contacto con el terreno.
    Point3D contactNormal{0.0f, 1.0f, 0.0f}; ///< Normal unitaria de contacto.
};

/** @brief Entradas de conducción normalizadas para el solver de vehículo. */
struct VehicleControlInput {
    float throttle{0.0f};   ///< Acelerador [0..1].
    float brake{0.0f};      ///< Freno / reversa [0..1].
    float steer{0.0f};      ///< Dirección [-1..1].
    float handbrake{0.0f};  ///< Freno de mano [0..1].
};

/** @brief Configuración global del chasis 6-DOF del vehículo. */
struct VehicleChassisConfig {
    float massKg{1350.0f};         ///< Masa total en kilogramos.
    float gravity{9.81f};          ///< Magnitud de la gravedad (m/s^2).
    float engineForceN{9500.0f};   ///< Fuerza motriz total máxima (N).
    float brakeForceN{14000.0f};   ///< Fuerza de frenado total máxima (N).
    float maxSteerRad{0.48f};      ///< Ángulo máximo de giro de ruedas directrices (rad).
    float antiRollFront{6500.0f};  ///< Rigidez de barra estabilizadora delantera (N/m).
    float antiRollRear{4800.0f};   ///< Rigidez de barra estabilizadora trasera (N/m).
    float linearDrag{0.25f};       ///< Arrastre aerodinámico lineal simplificado.
    float angularDamping{4.2f};    ///< Amortiguación angular del chasis (pitch/roll/yaw).
};

/**
 * @brief Solver 6-DOF de vehículo basado en raycasts de suspensión sin asignaciones en caliente.
 *
 * Incluye:
 * - Resortes + amortiguadores con bump-stops rígidos.
 * - Barras estabilizadoras delantera y trasera.
 * - Proyección real de gravedad en pendientes.
 * - Círculo de fricción combinado longitudinal/lateral.
 */
class RaycastVehicle3D {
public:
    static constexpr uint32_t kMaxWheels = 6u; ///< Máximo de ruedas soportadas.

    /** @brief Constructor por defecto con configuración de automóvil estándar (4 ruedas). */
    RaycastVehicle3D() noexcept;

    /**
     * @brief Configura los parámetros del chasis y el número de ruedas.
     * @param chassis Configuración de masa, motor, frenos y barras estabilizadoras.
     * @param wheelCount Cantidad de ruedas activas [1, kMaxWheels].
     */
    void Configure(const VehicleChassisConfig& chassis, uint32_t wheelCount = 4u) noexcept;

    /**
     * @brief Configura una rueda individual.
     * @param index Índice de rueda [0, wheelCount - 1].
     * @param cfg Parámetros físicos de la rueda.
     */
    void SetWheelConfig(uint32_t index, const VehicleWheelConfig& cfg) noexcept;

    /**
     * @brief Reinicia la posición, orientación y velocidades del vehículo.
     * @param position Posición inicial del chasis en mundo.
     * @param yawRad Rumbo inicial en radianes alrededor de +Y.
     */
    void Reset(const Point3D& position, float yawRad = 0.0f) noexcept;

    /**
     * @brief Desplaza la posición del vehículo para soportar Floating Origin.
     * @param delta Vector de desplazamiento aplicado al origen mundial.
     */
    void ShiftOrigin(const Point3D& delta) noexcept { m_position = m_position + delta; }

    /**
     * @brief Avanza la simulación física un paso fijo contra una `HeightfieldGrid`.
     * @param dt Paso de tiempo en segundos (acotado internamente a [0, 0.05]).
     * @param input Entradas de aceleración, freno y dirección.
     * @param ground Grilla de terreno compartida.
     */
    void Step(float dt, const VehicleControlInput& input, const HeightfieldGrid& ground) noexcept;

    /**
     * @brief Avanza la simulación física un paso fijo contra un callback de terreno.
     * @param dt Paso de tiempo en segundos (acotado internamente a [0, 0.05]).
     * @param input Entradas de aceleración, freno y dirección.
     * @param queryFn Callback de consulta de altura y normal.
     * @param userData Contexto opaco pasado al callback.
     */
    void Step(float dt, const VehicleControlInput& input, VehicleGroundQueryFn queryFn, void* userData = nullptr) noexcept;

    /** @brief Obtiene la posición mundial del chasis. @return Posición 3D. */
    [[nodiscard]] const Point3D& GetPosition() const noexcept { return m_position; }
    /** @brief Obtiene la velocidad lineal mundial. @return Vector velocidad (m/s). */
    [[nodiscard]] const Point3D& GetLinearVelocity() const noexcept { return m_linearVel; }
    /** @brief Obtiene la velocidad angular local (pitch, yaw, roll). @return Vector velocidad angular (rad/s). */
    [[nodiscard]] const Point3D& GetAngularVelocity() const noexcept { return m_angularVel; }
    /** @brief Obtiene el ángulo Pitch en radianes. @return Pitch (rad). */
    [[nodiscard]] float GetPitch() const noexcept { return m_pitch; }
    /** @brief Obtiene el ángulo Yaw en radianes. @return Yaw (rad). */
    [[nodiscard]] float GetYaw() const noexcept { return m_yaw; }
    /** @brief Obtiene el ángulo Roll en radianes. @return Roll (rad). */
    [[nodiscard]] float GetRoll() const noexcept { return m_roll; }
    /** @brief Obtiene el estado de una rueda por índice. @param index Índice de rueda. @return Referencia constante a VehicleWheelState. */
    [[nodiscard]] const VehicleWheelState& GetWheelState(uint32_t index) const noexcept {
        return m_wheelStates[(index < kMaxWheels) ? index : 0u];
    }
    /** @brief Obtiene el número de ruedas activas. @return Cantidad de ruedas. */
    [[nodiscard]] uint32_t GetWheelCount() const noexcept { return m_wheelCount; }

private:
    VehicleChassisConfig m_chassis{};
    std::array<VehicleWheelConfig, kMaxWheels> m_wheelConfigs{};
    std::array<VehicleWheelState, kMaxWheels> m_wheelStates{};
    std::array<float, kMaxWheels> m_prevCompression{};
    uint32_t m_wheelCount{4u};

    Point3D m_position{0.0f, 1.0f, 0.0f};
    Point3D m_linearVel{0.0f, 0.0f, 0.0f};
    Point3D m_angularVel{0.0f, 0.0f, 0.0f};
    float m_pitch{0.0f};
    float m_yaw{0.0f};
    float m_roll{0.0f};
};

} // namespace Neleo::Physics
