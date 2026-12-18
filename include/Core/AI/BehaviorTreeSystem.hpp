#pragma once

/**
 * @file BehaviorTreeSystem.hpp
 * @ingroup engine_ai
 * @brief Sistema ECS evaluador de árboles de comportamiento conectado a pizarras sensoriales.
 */

#include "Core/AI/BehaviorTreeComponent.hpp"
#include "Core/ECS/ECSWorld.hpp"

namespace Neleo {

/**
 * @brief Evaluador ECS de árboles de comportamiento (BehaviorTreeRunner).
 *
 * Ejecuta todos los agentes con `BehaviorTreeComponent` en cada frame con 0 alocaciones en heap,
 * conectando automáticamente la `SensoryBlackboard` de `AIPerceptionComponent` si está presente.
 */
class BehaviorTreeSystem {
public:
    /**
     * @brief Actualiza todos los árboles de comportamiento activos en el mundo ECS.
     * @param world Mundo ECS que contiene las entidades con `BehaviorTreeComponent`.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt) noexcept;

    /**
     * @brief Evalúa un único tick del árbol de comportamiento de una entidad.
     * @param world Mundo ECS propietario de la entidad.
     * @param entity Entidad evaluada.
     * @param btComp Componente de árbol de comportamiento de la entidad.
     * @param blackboard Pizarra sensorial asociada a la entidad.
     * @param dt Delta de tiempo del frame en segundos.
     * @return Estado resultante de la evaluación del nodo raíz.
     */
    [[nodiscard]] static BTStatus TickEntity(ECSWorld& world, Entity entity,
                                             BehaviorTreeComponent& btComp,
                                             SensoryBlackboard& blackboard,
                                             float dt) noexcept;

private:
    static constexpr uint32_t MAX_RECURSION_DEPTH = 16;

    [[nodiscard]] static BTStatus EvaluateNode(ECSWorld& world, Entity entity,
                                               BehaviorTreeComponent& btComp,
                                               SensoryBlackboard& blackboard,
                                               uint16_t nodeIdx, float dt,
                                               uint32_t depth) noexcept;
};

} // namespace Neleo
