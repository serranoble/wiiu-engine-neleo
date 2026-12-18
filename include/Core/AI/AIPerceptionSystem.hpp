#pragma once

/**
 * @file AIPerceptionSystem.hpp
 * @ingroup engine_ai
 * @brief Sistema ECS Zero-Alloc de percepción multiestímulo y eventos sensoriales.
 */

#include "Core/AI/AIPerceptionComponent.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief Evento de estímulo emitido hacia el sistema de percepción de IA.
 */
struct AIStimulusEvent {
    StimulusType type{StimulusType::None};    ///< Tipo de estímulo (vista, oído, daño, etc.).
    Entity sourceEntity{Entity::Null};        ///< Entidad emisora del estímulo.
    Point3D position{0.0f, 0.0f, 0.0f};      ///< Posición en el mundo donde se originó el estímulo.
    float radius{10.0f};                      ///< Radio máximo de alcance del estímulo en metros.
    float strength{1.0f};                     ///< Intensidad normalizada del estímulo.
    uint8_t factionId{0};                     ///< Identificador de facción emisora (0 = jugador/hostil respecto a facción 1).
};

/**
 * @brief Sistema ECS de percepción multiestímulo Zero-Alloc.
 *
 * Recibe estímulos emitidos durante el frame (vista, pasos/disparos, impactos) y
 * actualiza las pizarras sensoriales (`SensoryBlackboard`) de todos los agentes con
 * `AIPerceptionComponent` + `TransformComponent`.
 */
class AIPerceptionSystem {
public:
    static constexpr size_t MAX_FRAME_STIMULI = 64; ///< Capacidad máxima de estímulos encolados por frame.

    /**
     * @brief Limpia la cola de estímulos pendientes del frame.
     */
    void ClearStimuli() noexcept { m_stimulusCount = 0; }

    /**
     * @brief Encola un estímulo genérico para ser evaluado en el siguiente `Update`.
     * @param stimulus Datos del estímulo a emitir.
     * @return `true` si el estímulo se encoló; `false` si la cola está llena.
     */
    bool EmitStimulus(const AIStimulusEvent& stimulus) noexcept;

    /**
     * @brief Emite un estímulo visual asociado a una entidad objetivo.
     * @param source Entidad visible.
     * @param pos Posición actual de la entidad.
     * @param factionId Facción de la entidad emisora.
     * @param strength Intensidad del estímulo visual.
     * @return `true` si el estímulo se encoló correctamente.
     */
    bool EmitSightTarget(Entity source, const Point3D& pos, uint8_t factionId = 0, float strength = 1.0f) noexcept {
        return EmitStimulus(AIStimulusEvent{StimulusType::Sight, source, pos, 100.0f, strength, factionId});
    }

    /**
     * @brief Emite un estímulo auditivo con un radio de audición determinado.
     * @param source Entidad emisora del sonido.
     * @param pos Posición de origen del sonido.
     * @param audibleRadius Radio máximo de audición en metros.
     * @param factionId Facción de la entidad emisora.
     * @param strength Intensidad del sonido.
     * @return `true` si el estímulo se encoló correctamente.
     */
    bool EmitSound(Entity source, const Point3D& pos, float audibleRadius,
                   uint8_t factionId = 0, float strength = 0.8f) noexcept {
        return EmitStimulus(AIStimulusEvent{StimulusType::Hearing, source, pos, audibleRadius, strength, factionId});
    }

    /**
     * @brief Emite un estímulo de daño indicando el atacante y su posición.
     * @param attacker Entidad atacante.
     * @param originPos Posición desde donde se originó el ataque.
     * @param attackerFaction Facción del atacante.
     * @param strength Intensidad del impacto.
     * @return `true` si el estímulo se encoló correctamente.
     */
    bool EmitDamage(Entity attacker, const Point3D& originPos,
                    uint8_t attackerFaction = 0, float strength = 1.0f) noexcept {
        return EmitStimulus(AIStimulusEvent{StimulusType::Damage, attacker, originPos, 25.0f, strength, attackerFaction});
    }

    /**
     * @brief Evalúa todos los estímulos acumulados contra los sensores de cada agente y limpia la cola.
     * @param world Mundo ECS con los agentes perceptores.
     * @param dt Delta de tiempo del frame en segundos.
     */
    void Update(ECSWorld& world, float dt) noexcept;

    /**
     * @brief Obtiene la cantidad de estímulos actualmente encolados para el frame.
     * @return Número de estímulos en la cola.
     */
    [[nodiscard]] size_t GetQueuedStimulusCount() const noexcept { return m_stimulusCount; }

private:
    std::array<AIStimulusEvent, MAX_FRAME_STIMULI> m_stimuli{};
    size_t m_stimulusCount{0};
};

} // namespace Neleo
