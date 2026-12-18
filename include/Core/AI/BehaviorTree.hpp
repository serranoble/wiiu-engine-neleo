#pragma once

/**
 * @file BehaviorTree.hpp
 * @ingroup engine_ai
 * @brief Definición de nodos, estados y assets de árboles de comportamiento Zero-Alloc.
 */

#include "Core/AI/SensoryBlackboard.hpp"
#include "Core/ECS/Entity.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

class ECSWorld;

/**
 * @brief Estado de ejecución de un nodo de árbol de comportamiento.
 */
enum class BTStatus : uint8_t {
    Invalid = 0, ///< Estado inválido o nodo no evaluado.
    Success,     ///< El nodo completó su ejecución con éxito.
    Failure,     ///< El nodo falló en su ejecución o condición.
    Running      ///< El nodo sigue ejecutándose y requiere continuar en el siguiente tick.
};

/**
 * @brief Tipo de nodo dentro de un árbol de comportamiento.
 */
enum class BTNodeType : uint8_t {
    Sequence = 0, ///< Ejecuta hijos en orden; falla al primer `Failure`.
    Selector,     ///< Ejecuta hijos en orden; tiene éxito al primer `Success`.
    Parallel,     ///< Evalúa todos los hijos; éxito si al menos `paramInt` tienen éxito.
    Inverter,     ///< Decorador: invierte `Success` <-> `Failure`.
    Succeeder,    ///< Decorador: convierte `Failure` en `Success` (mantiene `Running`).
    Cooldown,     ///< Decorador: bloquea re-ejecución durante `paramFloat` segundos tras `Success`.
    Repeater,     ///< Decorador: repite el hijo `paramInt` veces (0 = infinito).
    Condition,    ///< Hoja de comprobación booleana rápida.
    Action        ///< Hoja de acción con estado `Running`, `Success` o `Failure`.
};

/**
 * @brief Tipo de puntero a función para hojas (`Condition` o `Action`) de un árbol de comportamiento.
 * @param world Mundo ECS propietario de la entidad.
 * @param entity Entidad evaluada.
 * @param blackboard Pizarra sensorial de la entidad.
 * @param dt Delta de tiempo del frame en segundos.
 * @param userData Datos de usuario opcionales del `BehaviorTreeComponent`.
 * @return Estado resultante de la evaluación de la hoja.
 */
using BTLeafCallback = BTStatus (*)(ECSWorld& world, Entity entity,
                                    SensoryBlackboard& blackboard,
                                    float dt, void* userData);

/**
 * @brief Nodo individual dentro de un `BehaviorTreeAsset`.
 */
struct BTNode {
    static constexpr size_t MAX_CHILDREN = 8; ///< Número máximo de hijos por nodo compuesto.

    BTNodeType type{BTNodeType::Action};             ///< Tipo de nodo (compuesto, decorador u hoja).
    std::array<uint16_t, MAX_CHILDREN> children{};   ///< Índices de los nodos hijos.
    uint8_t childCount{0};                           ///< Cantidad de hijos conectados.
    float paramFloat{0.0f};                          ///< Parámetro flotante (ej. duración de cooldown).
    int32_t paramInt{0};                             ///< Parámetro entero (ej. repeticiones o umbral paralelo).
    BTLeafCallback callback{nullptr};                ///< Función callback para nodos hoja.
};

/**
 * @brief Definición inmutable orientada a datos de un árbol de comportamiento en arreglo contiguo (0 heap).
 *
 * Puede compartirse como recurso Flyweight entre decenas de agentes ECS simultáneos.
 */
struct BehaviorTreeAsset {
    static constexpr size_t MAX_NODES = 64;          ///< Capacidad máxima de nodos del árbol.
    static constexpr uint16_t INVALID_NODE = 0xFFFFu; ///< Índice centinela para nodo inválido.

    std::array<BTNode, MAX_NODES> nodes{};           ///< Arreglo fijo de nodos del árbol.
    uint16_t nodeCount{0};                           ///< Cantidad de nodos registrados.
    uint16_t rootIndex{INVALID_NODE};                ///< Índice del nodo raíz del árbol.

    /**
     * @brief Reinicia el asset eliminando todos los nodos y el índice raíz.
     */
    void Clear() noexcept {
        nodeCount = 0;
        rootIndex = INVALID_NODE;
    }

    /**
     * @brief Añade un nuevo nodo al árbol y lo asigna como raíz si es el primero.
     * @param type Tipo de nodo a crear.
     * @param cb Callback opcional para nodos hoja.
     * @param paramF Parámetro flotante opcional.
     * @param paramI Parámetro entero opcional.
     * @return Índice del nodo creado, o `INVALID_NODE` si se alcanzó `MAX_NODES`.
     */
    uint16_t AddNode(BTNodeType type, BTLeafCallback cb = nullptr,
                     float paramF = 0.0f, int32_t paramI = 0) noexcept {
        if (nodeCount >= MAX_NODES) return INVALID_NODE;
        const uint16_t idx = nodeCount++;
        nodes[idx] = BTNode{};
        nodes[idx].type = type;
        nodes[idx].callback = cb;
        nodes[idx].paramFloat = paramF;
        nodes[idx].paramInt = paramI;
        if (rootIndex == INVALID_NODE) {
            rootIndex = idx;
        }
        return idx;
    }

    /**
     * @brief Conecta un nodo hijo a un nodo padre existente.
     * @param parentIdx Índice del nodo padre.
     * @param childIdx Índice del nodo hijo.
     * @return `true` si la conexión se realizó con éxito.
     */
    bool AttachChild(uint16_t parentIdx, uint16_t childIdx) noexcept {
        if (parentIdx >= nodeCount || childIdx >= nodeCount || parentIdx == childIdx) return false;
        BTNode& parent = nodes[parentIdx];
        if (parent.childCount >= BTNode::MAX_CHILDREN) return false;
        parent.children[parent.childCount++] = childIdx;
        return true;
    }

    /**
     * @brief Comprueba si el árbol tiene un nodo raíz válido.
     * @return `true` si el árbol es válido para evaluación.
     */
    [[nodiscard]] bool IsValid() const noexcept {
        return rootIndex != INVALID_NODE && rootIndex < nodeCount;
    }
};

} // namespace Neleo
