#pragma once

/**
 * @file BehaviorTreeComponent.hpp
 * @ingroup engine_ai
 * @brief Componente ECS de instancia de árbol de comportamiento en memoria POD plana.
 */

#include "Core/AI/BehaviorTree.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Componente ECS que vincula una entidad con un `BehaviorTreeAsset` compartido.
 *
 * Almacena el estado de ejecución por instancia (temporizadores de cooldown y contadores
 * de repetición) en memoria POD plana con 0 alocaciones dinámicas.
 */
struct BehaviorTreeComponent {
    const BehaviorTreeAsset* tree{nullptr}; ///< Puntero al asset de árbol de comportamiento compartido.
    void* userData{nullptr};                ///< Datos de usuario opcionales pasados a los callbacks del árbol.

    std::array<float, BehaviorTreeAsset::MAX_NODES> cooldownTimers{};   ///< Temporizadores de enfriamiento por índice de nodo.
    std::array<uint16_t, BehaviorTreeAsset::MAX_NODES> repeatCounters{}; ///< Contadores de repetición por índice de nodo.

    BTStatus lastRootStatus{BTStatus::Invalid};                 ///< Último estado devuelto por el nodo raíz.
    uint16_t lastActiveNode{BehaviorTreeAsset::INVALID_NODE};   ///< Índice del último nodo activo o en ejecución.
    bool enabled{true};                                         ///< Indica si la evaluación del árbol está habilitada.

    /**
     * @brief Reinicia el estado de ejecución por instancia sin desvincular el asset.
     */
    void ResetRuntimeState() noexcept {
        cooldownTimers.fill(0.0f);
        repeatCounters.fill(0u);
        lastRootStatus = BTStatus::Invalid;
        lastActiveNode = BehaviorTreeAsset::INVALID_NODE;
    }
};

} // namespace Neleo
