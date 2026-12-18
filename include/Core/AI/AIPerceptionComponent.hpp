#pragma once

/**
 * @file AIPerceptionComponent.hpp
 * @ingroup engine_ai
 * @brief Componente ECS de percepción multiestímulo y memoria sensorial de agentes IA.
 */

#include "Core/AI/SensoryBlackboard.hpp"
#include "Core/ECS/Entity.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Estímulo percibido individual en el espacio 3D.
 */
struct PerceivedStimulus {
    StimulusType type{StimulusType::None}; ///< Tipo de estímulo percibido.
    Entity sourceEntity{Entity::Null};     ///< Entidad origen del estímulo.
    Point3D position{0.0f, 0.0f, 0.0f};   ///< Última posición conocida del estímulo.
    float strength{0.0f};                  ///< Intensidad percibida.
    float age{0.0f};                       ///< Tiempo transcurrido desde la percepción en segundos.
    bool active{false};                    ///< Indica si la ranura contiene un estímulo vigente.
};

/**
 * @brief Componente ECS de percepción multiestímulo y pizarra sensorial.
 *
 * Permite que los agentes perciban vista (cono direccional), oído (radio acústico)
 * y daño con decaimiento temporal de memoria sin acoplarse a la entidad del jugador.
 */
struct AIPerceptionComponent {
    static constexpr size_t MAX_RECENT_STIMULI = 8; ///< Número máximo de estímulos recientes recordados.

    uint8_t factionId{1};          ///< Facción del agente (ignora estímulos aliados de igual facción).
    float sightRange{12.0f};       ///< Distancia máxima de visión en metros.
    float sightHalfFovCos{0.573f}; ///< Coseno del semiángulo del cono de visión (~110 grados FOV total).
    float hearingRange{14.0f};     ///< Sensibilidad auditiva máxima en metros.
    float memoryDuration{5.0f};    ///< Segundos que recuerda un estímulo tras perder contacto.
    float alertDecayRate{0.25f};   ///< Tasa de descenso del nivel de alerta por segundo.
    bool sensesEnabled{true};      ///< Habilita o deshabilita la evaluación sensorial del agente.

    SensoryBlackboard blackboard{};                                     ///< Pizarra sensorial del agente.
    std::array<PerceivedStimulus, MAX_RECENT_STIMULI> recentStimuli{}; ///< Historial reciente de estímulos percibidos.
};

} // namespace Neleo
