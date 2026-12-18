#pragma once

/**
 * @file AIControllerComponent.hpp
 * @ingroup engine_ai
 * @brief Componente ECS de control de IA, máquina de estados finitos y ruta activa.
 */

#include "Graphics/Math3D.hpp"
#include "Core/AI/NavGraph.hpp"
#include "Core/AI/AStarPathfinder.hpp"
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Estados discretos de la Máquina de Estados Finitos (FSM) de IA.
 * Referencia: Jason Gregory (Game Engine Architecture 3rd Ed., Cap. 19.2).
 */
enum class AIState : uint8_t {
    Idle = 0,    ///< Agente en reposo sin desplazamiento activo.
    Patrol,      ///< Agente recorriendo su ruta de patrulla asignada.
    Investigate, ///< Agente inspeccionando la última posición conocida o estímulo.
    Chase,       ///< Agente persiguiendo activamente a un objetivo detectado.
    ReturnHome   ///< Agente regresando a su posición de origen.
};

/**
 * @brief Devuelve el nombre legible de un estado de IA.
 * @param state Estado de IA a consultar.
 * @return Vista de cadena constante con el nombre del estado.
 */
[[nodiscard]] constexpr std::string_view GetAIStateName(AIState state) noexcept {
    switch (state) {
        case AIState::Idle:        return "IDLE";
        case AIState::Patrol:      return "PATROL";
        case AIState::Investigate: return "INVESTIGATE";
        case AIState::Chase:       return "CHASE";
        case AIState::ReturnHome:  return "RETURN_HOME";
        default:                   return "UNKNOWN";
    }
}

/**
 * @brief Componente ECS que almacena el estado cognitivo, ruta activa y parámetros de navegación de un agente IA.
 * 
 * Sigue estrictamente el paradigma Data-Oriented Design (DOD):
 * - Estructura POD contigua en memoria, 0 punteros a vtables ni alocaciones dinámicas.
 * - Integrable en los pools densos de `ECSWorld` con búsqueda $O(1)$.
 */
struct AIControllerComponent {
    AIState currentState{AIState::Patrol};  ///< Estado activo de la máquina de estados.
    AIState previousState{AIState::Idle};   ///< Estado inmediatamente anterior.
    float stateTimer{0.0f};                 ///< Tiempo acumulado en el estado actual en segundos.

    NavPath path{};                         ///< Ruta de navegación activa del agente.
    Point3D velocity{0.0f, 0.0f, 0.0f};     ///< Velocidad lineal actual en m/s.
    Point3D targetPosition{0.0f, 0.0f, 0.0f}; ///< Posición objetivo actual en mundo.
    Point3D homePosition{0.0f, 0.0f, 0.0f};   ///< Posición base o de origen del agente.
    Point3D lastKnownTargetPos{0.0f, 0.0f, 0.0f}; ///< Última posición conocida del objetivo perseguido.

    float moveSpeed{3.2f};                  ///< Velocidad crucero de patrulla en m/s.
    float chaseSpeed{4.8f};                 ///< Velocidad máxima durante persecución en m/s.
    float maxAcceleration{15.0f};           ///< Aceleración máxima de dirección en m/s^2.
    float waypointArrivalRadius{0.9f};      ///< Radio de llegada para avanzar al siguiente waypoint.
    float slowingRadius{1.5f};              ///< Radio de desaceleración para comportamiento Arrive.

    // Parámetros sensoriales (Cono de visión y proximidad)
    float perceptionRadius{8.5f};           ///< Alcance máximo de percepción visual en metros.
    float perceptionFOV{110.0f};            ///< Apertura total del campo de visión en grados.
    float loseTargetTimeout{2.0f};          ///< Tiempo sin línea de vista antes de perder el objetivo.
    float loseTargetTimer{0.0f};            ///< Temporizador acumulado sin ver al objetivo.
    float chaseCooldown{0.0f};              ///< Tiempo de enfriamiento tras desenganche antes de volver a perseguir.
    Point3D lastInspectedTargetPos{9999.0f, 9999.0f, 9999.0f}; ///< Última posición donde el objetivo fue inspeccionado.
    bool targetStationaryIgnored{false};    ///< Bandera para evitar reenganchar en Chase si el objetivo permanece detenido.

    // Control de patrulla
    uint32_t patrolStartNode{0};            ///< Identificador del nodo inicial de patrulla.
    uint32_t patrolTargetNode{0};           ///< Identificador del nodo destino de patrulla.
    bool isPatrolForward{true};             ///< Dirección actual de recorrido en la ruta de patrulla.

    bool targetVisible{false};              ///< Indica si el objetivo es visible en el frame actual.
    bool showDebugVision{true};             ///< Habilita el renderizado de depuración del cono de visión.

    /**
     * @brief Realiza una transición al nuevo estado reiniciando el temporizador si cambia.
     * @param newState Nuevo estado de la máquina de estados.
     */
    void ChangeState(AIState newState) noexcept {
        if (currentState != newState) {
            previousState = currentState;
            currentState = newState;
            stateTimer = 0.0f;
        }
    }
};

} // namespace Neleo
