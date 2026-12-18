#pragma once

/**
 * @file Entity.hpp
 * @ingroup engine_core
 * @brief Identificadores tipados (StrongId) y tipo Entity generacional para el sistema ECS.
 */

#include <compare>
#include <cstdint>
#include <cstddef>
#include <functional>
#include <type_traits>

namespace Neleo {

/**
 * @brief Envoltorio de coste cero con tipado fuerte (StrongId / Phantom Type).
 * @tparam Tag Tipo etiqueta que distingue dominios de identificadores.
 * @tparam Underlying Tipo entero subyacente.
 */
template <typename Tag, typename Underlying = uint32_t>
struct StrongId {
    Underlying value{ static_cast<Underlying>(~Underlying{0}) }; ///< Valor entero subyacente del identificador.

    /** @brief Constructor por defecto que inicializa un identificador inválido. */
    constexpr StrongId() noexcept = default;
    /**
     * @brief Construye un StrongId a partir de un valor subyacente.
     * @param val Valor entero inicial.
     */
    constexpr explicit StrongId(Underlying val) noexcept : value(val) {}

    /**
     * @brief Obtiene el valor entero subyacente.
     * @return Valor almacenado.
     */
    [[nodiscard]] constexpr Underlying Get() const noexcept { return value; }

    /**
     * @brief Comprueba si el identificador es válido.
     * @return true si es distinto del valor centinela inválido.
     */
    [[nodiscard]] constexpr bool IsValid() const noexcept { return value != static_cast<Underlying>(~Underlying{0}); }

    /**
     * @brief Conversión explícita a booleano equivalente a IsValid().
     * @return true si el identificador es válido.
     */
    constexpr explicit operator bool() const noexcept { return IsValid(); }

    /**
     * @brief Operador de igualdad por defecto.
     * @param other Identificador con el cual comparar.
     * @return true si ambos identificadores son iguales.
     */
    constexpr bool operator==(const StrongId& other) const noexcept = default;
    /**
     * @brief Operador de desigualdad por defecto.
     * @param other Identificador con el cual comparar.
     * @return true si ambos identificadores son distintos.
     */
    constexpr bool operator!=(const StrongId& other) const noexcept = default;
    /**
     * @brief Operador de comparación de tres vías por defecto.
     * @param other Identificador con el cual comparar.
     * @return Resultado de la comparación de orden.
     */
    constexpr auto operator<=>(const StrongId& other) const noexcept = default;

    /**
     * @brief Retorna un identificador StrongId inválido.
     * @return Instancia con valor centinela.
     */
    [[nodiscard]] static constexpr StrongId Invalid() noexcept {
        return StrongId{ static_cast<Underlying>(~Underlying{0}) };
    }
};

/** @brief Etiqueta de tipo para identificadores de entidades ECS. */
struct EntityTag {};

/** @brief Identificador de entidad con tipado fuerte de 32 bits. */
using StrongEntityId = StrongId<EntityTag, uint32_t>;

/**
 * @brief Identificador generacional de entidad para arquitectura ECS (Entity Component System).
 * 
 * Empaquetado compacto de 32 bits:
 * - Bits 0..19 (20 bits): Índice de ranura en el mundo ECS (hasta 1,048,575 entidades).
 * - Bits 20..31 (12 bits): Contador generacional (hasta 4,095 reutilizaciones por ranura).
 * 
 * Si una entidad es destruida y su ranura reciclada, su generación se incrementa.
 * Cualquier sistema o referencia externa que retenga un handle obsoleto detectará la
 * desincronización en O(1) y fallará de forma segura, erradicando al 100% los errores
 * de Use-After-Free y punteros colgantes en el motor.
 */
struct Entity {
    uint32_t id{ 0xFFFFFFFF }; ///< Valor empaquetado de 32 bits (20 bits índice + 12 bits generación).

    static constexpr uint32_t INDEX_MASK = 0x000FFFFF; ///< Máscara de 20 bits para el índice de ranura.
    static constexpr uint32_t GEN_SHIFT  = 20;         ///< Desplazamiento en bits del contador generacional.
    static constexpr uint32_t GEN_MASK   = 0x00000FFF; ///< Máscara de 12 bits para el contador generacional.
    static constexpr uint32_t NULL_ID    = 0xFFFFFFFF; ///< Valor centinela que representa una entidad nula.

    /** @brief Constructor por defecto (entidad nula). */
    constexpr Entity() noexcept = default;
    /**
     * @brief Construye una entidad a partir de su identificador crudo de 32 bits.
     * @param rawId Identificador empaquetado.
     */
    constexpr explicit Entity(uint32_t rawId) noexcept : id(rawId) {}
    /**
     * @brief Construye una entidad a partir de índice y generación.
     * @param index Índice de ranura (20 bits).
     * @param generation Contador generacional (12 bits).
     */
    constexpr Entity(uint32_t index, uint32_t generation) noexcept
        : id((index & INDEX_MASK) | ((generation & GEN_MASK) << GEN_SHIFT)) {}

    /**
     * @brief Comprueba si la entidad es válida.
     * @return true si id es distinto de NULL_ID.
     */
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return id != NULL_ID;
    }

    /**
     * @brief Extrae el índice de ranura de la entidad.
     * @return Índice de 20 bits.
     */
    [[nodiscard]] constexpr uint32_t Index() const noexcept {
        return id & INDEX_MASK;
    }

    /**
     * @brief Extrae el contador generacional de la entidad.
     * @return Generación de 12 bits.
     */
    [[nodiscard]] constexpr uint32_t Generation() const noexcept {
        return (id >> GEN_SHIFT) & GEN_MASK;
    }

    /**
     * @brief Conversión explícita a booleano equivalente a IsValid().
     * @return true si la entidad es válida.
     */
    constexpr explicit operator bool() const noexcept {
        return IsValid();
    }

    /**
     * @brief Convierte la entidad a StrongEntityId.
     * @return Identificador con tipado fuerte equivalente.
     */
    [[nodiscard]] constexpr StrongEntityId ToStrongId() const noexcept {
        return StrongEntityId{ id };
    }

    /**
     * @brief Construye una Entity a partir de un StrongEntityId.
     * @param strongId Identificador con tipado fuerte.
     * @return Entidad equivalente.
     */
    [[nodiscard]] static constexpr Entity FromStrongId(StrongEntityId strongId) noexcept {
        return Entity{ strongId.Get() };
    }

    /**
     * @brief Operador de igualdad por defecto.
     * @param other Entidad con la cual comparar.
     * @return true si ambas entidades tienen el mismo identificador.
     */
    constexpr bool operator==(const Entity& other) const noexcept = default;
    /**
     * @brief Operador de desigualdad por defecto.
     * @param other Entidad con la cual comparar.
     * @return true si ambas entidades tienen distinto identificador.
     */
    constexpr bool operator!=(const Entity& other) const noexcept = default;

    /**
     * @brief Retorna una entidad inválida.
     * @return Entidad nula.
     */
    [[nodiscard]] static constexpr Entity Invalid() noexcept {
        return Entity{ NULL_ID };
    }

    static const Entity Null; ///< Constante estática que representa la entidad nula.
};

inline constexpr Entity Entity::Null{ 0xFFFFFFFF };

// [OPT-266] Verificaciones estáticas de diseño de memoria de coste cero
static_assert(sizeof(Entity) == sizeof(uint32_t), "Entity must be zero-cost 32-bit scalar wrapper");
static_assert(std::is_standard_layout_v<Entity>, "Entity must have standard layout");
static_assert(std::is_trivially_copyable_v<Entity>, "Entity must be trivially copyable");
static_assert(sizeof(StrongEntityId) == sizeof(uint32_t), "StrongEntityId must be zero-cost 32-bit wrapper");
static_assert(std::is_standard_layout_v<StrongEntityId>, "StrongEntityId must have standard layout");

} // namespace Neleo

namespace std {
/** @brief Especialización de std::hash para Neleo::Entity. */
template <>
struct hash<Neleo::Entity> {
    /**
     * @brief Calcula el hash de una entidad a partir de su identificador numérico.
     * @param entity Entidad a hashear.
     * @return Valor hash.
     */
    [[nodiscard]] size_t operator()(const Neleo::Entity& entity) const noexcept {
        return static_cast<size_t>(entity.id);
    }
};

/** @brief Especialización de std::hash para Neleo::StrongId. */
template <typename Tag, typename Underlying>
struct hash<Neleo::StrongId<Tag, Underlying>> {
    /**
     * @brief Calcula el hash de un identificador fuerte a partir de su valor subyacente.
     * @param id Identificador fuerte a hashear.
     * @return Valor hash.
     */
    [[nodiscard]] size_t operator()(const Neleo::StrongId<Tag, Underlying>& id) const noexcept {
        return static_cast<size_t>(id.Get());
    }
};
} // namespace std
