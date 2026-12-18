#pragma once

/**
 * @file HierarchyComponent.hpp
 * @ingroup engine_core
 * @brief Componente de jerarquía espacial padre-hijo orientado a datos (Flat Scene Graph).
 */

#include "Core/ECS/Entity.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Componente de jerarquía espacial de escena orientado a datos (Flat Scene Graph).
 * 
 * Modela relaciones jerárquicas padre-hijo sin punteros recursivos ni asignaciones en heap.
 * Utiliza handles Entity generacionales en lista doblemente enlazada de hermanos.
 */
struct HierarchyComponent {
    Entity parent{Entity::Null};      ///< Entidad padre en la jerarquía (Entity::Null si es raíz).
    Entity firstChild{Entity::Null};  ///< Primer hijo en la lista enlazada de descendientes.
    Entity nextSibling{Entity::Null}; ///< Siguiente hermano en el mismo nivel jerárquico.
    Entity prevSibling{Entity::Null}; ///< Hermano anterior en el mismo nivel jerárquico.
    uint16_t depth{0};                ///< Profundidad del nodo en el árbol (0 para raíz).

    /** @brief Constructor por defecto. */
    constexpr HierarchyComponent() noexcept = default;
    /**
     * @brief Construye un componente de jerarquía con padre y profundidad inicial.
     * @param parentEntity Entidad padre.
     * @param entityDepth Profundidad en el árbol.
     */
    constexpr explicit HierarchyComponent(Entity parentEntity, uint16_t entityDepth = 0) noexcept
        : parent(parentEntity), firstChild(Entity::Null), nextSibling(Entity::Null),
          prevSibling(Entity::Null), depth(entityDepth) {}

    /**
     * @brief Indica si la entidad tiene un padre válido asignado.
     * @return true si parent es válido.
     */
    [[nodiscard]] constexpr bool HasParent() const noexcept {
        return parent.IsValid();
    }

    /**
     * @brief Indica si la entidad posee al menos un hijo.
     * @return true si firstChild es válido.
     */
    [[nodiscard]] constexpr bool HasChildren() const noexcept {
        return firstChild.IsValid();
    }
};

} // namespace Neleo
