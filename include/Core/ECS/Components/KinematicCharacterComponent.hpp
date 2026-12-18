#pragma once

/**
 * @file KinematicCharacterComponent.hpp
 * @ingroup engine_core
 * @brief Componente de controlador cinemático de personaje (KCC) y estados de locomoción.
 */

#include "Graphics/Math3D.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Máquina de estados finitos de locomoción cinemática (KCC-FSM).
 */
enum class KCCLocomotionState : uint8_t {
    Idle = 0, ///< Personaje detenido en el suelo.
    Walk,     ///< Caminata a velocidad estándar.
    Run,      ///< Carrera / sprint.
    Jump,     ///< Fase ascendente de salto.
    Fall,     ///< Caída libre en el aire.
    Slide,    ///< Deslizamiento sobre pendiente pronunciada.
    Land      ///< Aterrizaje breve tras caída.
};

/**
 * @brief Retorna el nombre textual legible de un estado KCCLocomotionState.
 * @param state Estado de locomoción.
 * @return Cadena constante con el nombre del estado.
 */
[[nodiscard]] inline const char* GetKCCLocomotionStateName(KCCLocomotionState state) noexcept {
    switch (state) {
        case KCCLocomotionState::Idle:  return "IDLE";
        case KCCLocomotionState::Walk:  return "WALK";
        case KCCLocomotionState::Run:   return "RUN";
        case KCCLocomotionState::Jump:  return "JUMP";
        case KCCLocomotionState::Fall:  return "FALL";
        case KCCLocomotionState::Slide: return "SLIDE";
        case KCCLocomotionState::Land:  return "LAND";
        default:                        return "UNKNOWN";
    }
}

/**
 * @brief Componente de controlador cinemático de personaje (Kinematic Character Component).
 * 
 * Modela el estado dinámico y físico de un actor/personaje controlable en 3D:
 * - Velocidad lineal tridimensional (m/s).
 * - Dirección de desplazamiento intencional relativa al espacio del mundo.
 * - Parámetros de cápsula física envolvente (radio y altura total).
 * - Detección continua de suelo (grounded), inclinación de pendientes (slope limit), gravedad y salto.
 * - Acumuladores de cinemática para síntesis de audio de pasos y futuros blend trees de animación esquelética.
 * 
 * Implementado bajo principios de Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 13 & 14):
 * - Control puramente cinemático (Swept Capsule & Slide) inmune a oscilaciones de integración por fuerzas rígidas.
 * - Estructura Data-Oriented POD contigua y alineada a líneas de caché L1D del procesador Espresso PPC 750CL.
 */
struct KinematicCharacterComponent {
    Point3D velocity{0.0f, 0.0f, 0.0f};          ///< Velocidad tridimensional actual (m/s).
    Point3D desiredMove{0.0f, 0.0f, 0.0f};       ///< Vector de movimiento solicitado (m/s) en espacio de mundo.
    Point3D groundNormal{0.0f, 1.0f, 0.0f};      ///< Normal de la superficie de contacto actual.
    float groundDistance{0.0f};                  ///< Distancia vertical a la superficie de apoyo.

    float capsuleRadius{0.35f};                  ///< Radio envolvente horizontal de la cápsula (m).
    float capsuleHeight{1.75f};                  ///< Altura total de la cápsula (m).

    float walkSpeed{4.0f};                       ///< Velocidad de caminata estándar (m/s).
    float runSpeed{7.5f};                        ///< Velocidad de carrera / sprint (m/s).
    float jumpSpeed{5.8f};                       ///< Impulso inicial de salto vertical (m/s).
    float gravity{16.0f};                        ///< Aceleración gravitatoria descendente (m/s²).
    float slopeLimitCos{0.707f};                 ///< Coseno del ángulo límite transitable (~45 grados).
    float stepOffset{0.30f};                     ///< Altura máxima de escalón franqueable (m).

    bool isGrounded{false};                      ///< true si está apoyado firmemente en suelo transitable.
    bool isJumping{false};                       ///< true si está en fase ascendente activa de salto.
    bool isRunning{false};                       ///< true si el modo de carrera/sprint está habilitado.
    bool jumpRequested{false};                   ///< Solicitud pendiente de salto consumible por el sistema.

    float horizontalSpeed{0.0f};                 ///< Magnitud de velocidad horizontal en el plano XZ (m/s).
    float facingAngle{0.0f};                     ///< Ángulo de orientación horizontal en radianes (Yaw).

    float footstepDistanceAccum{0.0f};           ///< Metros recorridos desde el último paso sonoro.
    float footstepInterval{1.6f};                ///< Intervalo en metros para disparar audio de pisada.

    KCCLocomotionState locomotionState{KCCLocomotionState::Idle}; ///< Estado actual de la KCC-FSM.
    float stateTimer{0.0f};                      ///< Tiempo transcurrido en el estado actual (s).
    float coyoteTimer{0.0f};                     ///< Ventana de gracia tras dejar una plataforma (s).
    float coyoteDuration{0.12f};                 ///< Duración máxima del coyote-time (s).
    float landingDuration{0.14f};                ///< Duración breve del estado Land al tocar suelo (s).

    /** @brief Constructor por defecto. */
    constexpr KinematicCharacterComponent() noexcept = default;

    /**
     * @brief Construye un controlador cinemático con dimensiones y velocidades personalizadas.
     * @param radius Radio de la cápsula en metros.
     * @param height Altura total de la cápsula en metros.
     * @param walkSpd Velocidad de caminata (m/s).
     * @param runSpd Velocidad de carrera (m/s).
     * @param jumpSpd Impulso de salto (m/s).
     * @param grav Aceleración gravitacional (m/s²).
     */
    constexpr explicit KinematicCharacterComponent(float radius, float height,
                                                  float walkSpd = 4.0f, float runSpd = 7.5f,
                                                  float jumpSpd = 5.8f, float grav = 16.0f) noexcept
        : capsuleRadius(radius), capsuleHeight(height),
          walkSpeed(walkSpd), runSpeed(runSpd),
          jumpSpeed(jumpSpd), gravity(grav) {}

    /** @brief Registra una solicitud de salto para ser consumida en el siguiente paso. */
    void RequestJump() noexcept {
        jumpRequested = true;
    }

    /**
     * @brief Establece la dirección de entrada de movimiento horizontal y modo sprint.
     * @param moveX Componente X normalizada [-1.0, 1.0].
     * @param moveZ Componente Z normalizada [-1.0, 1.0].
     * @param sprint true para usar runSpeed en lugar de walkSpeed.
     */
    void SetMovementInput(float moveX, float moveZ, bool sprint) noexcept {
        isRunning = sprint;
        float targetSpeed = sprint ? runSpeed : walkSpeed;
        desiredMove = Point3D{moveX * targetSpeed, 0.0f, moveZ * targetSpeed};
    }

    /** @brief Reinicia a cero la velocidad lineal y la entrada de movimiento deseada. */
    void ResetVelocity() noexcept {
        velocity = Point3D{0.0f, 0.0f, 0.0f};
        desiredMove = Point3D{0.0f, 0.0f, 0.0f};
        horizontalSpeed = 0.0f;
    }
};

} // namespace Neleo
