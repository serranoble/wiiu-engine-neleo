#pragma once

/**
 * @file SensoryBlackboard.hpp
 * @ingroup engine_ai
 * @brief Pizarra sensorial de IA y tipos de estímulos percibidos por los agentes.
 */

#include "Core/ECS/Entity.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Tipo de estímulo sensorial percibido por un agente de IA.
 */
enum class StimulusType : uint8_t {
    None = 0, ///< Sin estímulo.
    Sight,    ///< Estímulo visual dentro del cono de visión.
    Hearing,  ///< Estímulo auditivo dentro del radio de audición.
    Damage    ///< Estímulo táctil o de daño recibido.
};

/**
 * @brief Tipo de dato almacenado en una ranura de la pizarra sensorial.
 */
enum class BlackboardValueType : uint8_t {
    Empty = 0, ///< Ranura libre sin valor asignado.
    Bool,      ///< Valor booleano.
    Int,       ///< Entero de 32 bits con signo.
    Float,     ///< Flotante de precisión simple.
    Vec3,      ///< Vector 3D (`Point3D`).
    EntityRef  ///< Referencia a una entidad ECS (`Entity`).
};

/**
 * @brief Ranura tipada de tamaño fijo dentro de `SensoryBlackboard`.
 */
struct BlackboardSlot {
    uint32_t keyHash{0};                                  ///< Hash FNV-1a de la clave asociada.
    BlackboardValueType type{BlackboardValueType::Empty}; ///< Tipo de dato almacenado actualmente.
    union {
        bool b;     ///< Valor booleano.
        int32_t i;  ///< Valor entero.
        float f;    ///< Valor flotante.
        Point3D v;  ///< Valor vectorial 3D.
        Entity e;   ///< Referencia a entidad ECS.
    } data{};       ///< Unión con el valor almacenado según `type`.

    /**
     * @brief Construye una ranura vacía inicializada a cero.
     */
    constexpr BlackboardSlot() noexcept : keyHash(0), type(BlackboardValueType::Empty) {
        data.i = 0;
    }
};

/**
 * @brief Pizarra sensorial (Sensory Blackboard) Zero-Alloc para agentes de IA.
 *
 * Almacena hechos tipados y memoria sensorial reciente del agente en un arreglo contiguo
 * compatible con la caché L1D de PowerPC Espresso (sin `std::unordered_map` ni heap).
 */
struct SensoryBlackboard {
    static constexpr size_t MAX_SLOTS = 16; ///< Número máximo de ranuras clave-valor en la pizarra.

    // Campos rápidos de percepción sensorial en caliente
    bool hasTarget{false};                            ///< Indica si el agente tiene un objetivo activo.
    Entity targetEntity{Entity::Null};                ///< Entidad objetivo actual.
    Point3D lastKnownTargetPos{0.0f, 0.0f, 0.0f};     ///< Última posición conocida del objetivo.
    float timeSinceLastStimulus{999.0f};              ///< Segundos transcurridos desde el último estímulo.
    float alertLevel{0.0f};                           ///< Nivel de alerta normalizado (`0.0` = calmado, `1.0` = alerta máxima).
    StimulusType dominantStimulus{StimulusType::None}; ///< Tipo de estímulo dominante actual.

    std::array<BlackboardSlot, MAX_SLOTS> slots{};    ///< Arreglo fijo de ranuras clave-valor.

    /**
     * @brief Calcula el hash FNV-1a de 32 bits de una clave textual.
     * @param key Clave en texto plano.
     * @return Hash no nulo de la clave.
     */
    [[nodiscard]] static constexpr uint32_t HashKey(std::string_view key) noexcept {
        uint32_t h = 2166136261u;
        for (char c : key) {
            h ^= static_cast<uint8_t>(c);
            h *= 16777619u;
        }
        return (h == 0u) ? 1u : h;
    }

    /**
     * @brief Reinicia todos los campos sensoriales y vacía todas las ranuras.
     */
    void Clear() noexcept {
        hasTarget = false;
        targetEntity = Entity::Null;
        lastKnownTargetPos = Point3D{0.0f, 0.0f, 0.0f};
        timeSinceLastStimulus = 999.0f;
        alertLevel = 0.0f;
        dominantStimulus = StimulusType::None;
        for (auto& s : slots) {
            s.keyHash = 0;
            s.type = BlackboardValueType::Empty;
        }
    }

    /**
     * @brief Busca una ranura por hash o asigna la primera ranura libre disponible.
     * @param h Hash de la clave.
     * @return Puntero a la ranura encontrada o asignada, o `nullptr` si no hay espacio.
     */
    BlackboardSlot* FindOrAlloc(uint32_t h) noexcept {
        BlackboardSlot* freeSlot = nullptr;
        for (auto& s : slots) {
            if (s.keyHash == h) return &s;
            if (!freeSlot && s.type == BlackboardValueType::Empty) freeSlot = &s;
        }
        if (freeSlot) {
            freeSlot->keyHash = h;
        }
        return freeSlot;
    }

    /**
     * @brief Busca una ranura ocupada por su hash.
     * @param h Hash de la clave.
     * @return Puntero constante a la ranura, o `nullptr` si no existe.
     */
    [[nodiscard]] const BlackboardSlot* Find(uint32_t h) const noexcept {
        for (const auto& s : slots) {
            if (s.type != BlackboardValueType::Empty && s.keyHash == h) return &s;
        }
        return nullptr;
    }

    /**
     * @brief Almacena un valor booleano asociado a una clave.
     * @param key Nombre de la clave.
     * @param v Valor booleano a guardar.
     */
    void SetBool(std::string_view key, bool v) noexcept {
        if (auto* s = FindOrAlloc(HashKey(key))) { s->type = BlackboardValueType::Bool; s->data.b = v; }
    }

    /**
     * @brief Almacena un valor entero asociado a una clave.
     * @param key Nombre de la clave.
     * @param v Valor entero a guardar.
     */
    void SetInt(std::string_view key, int32_t v) noexcept {
        if (auto* s = FindOrAlloc(HashKey(key))) { s->type = BlackboardValueType::Int; s->data.i = v; }
    }

    /**
     * @brief Almacena un valor flotante asociado a una clave.
     * @param key Nombre de la clave.
     * @param v Valor flotante a guardar.
     */
    void SetFloat(std::string_view key, float v) noexcept {
        if (auto* s = FindOrAlloc(HashKey(key))) { s->type = BlackboardValueType::Float; s->data.f = v; }
    }

    /**
     * @brief Almacena un vector 3D asociado a una clave.
     * @param key Nombre de la clave.
     * @param v Vector `Point3D` a guardar.
     */
    void SetPoint3D(std::string_view key, const Point3D& v) noexcept {
        if (auto* s = FindOrAlloc(HashKey(key))) { s->type = BlackboardValueType::Vec3; s->data.v = v; }
    }

    /**
     * @brief Almacena una referencia a entidad ECS asociada a una clave.
     * @param key Nombre de la clave.
     * @param e Entidad a guardar.
     */
    void SetEntity(std::string_view key, Entity e) noexcept {
        if (auto* s = FindOrAlloc(HashKey(key))) { s->type = BlackboardValueType::EntityRef; s->data.e = e; }
    }

    /**
     * @brief Obtiene un valor booleano de la pizarra o un valor por defecto.
     * @param key Nombre de la clave.
     * @param fallback Valor devuelto si la clave no existe o no es booleana.
     * @return Valor almacenado o `fallback`.
     */
    [[nodiscard]] bool GetBool(std::string_view key, bool fallback = false) const noexcept {
        const auto* s = Find(HashKey(key));
        return (s && s->type == BlackboardValueType::Bool) ? s->data.b : fallback;
    }

    /**
     * @brief Obtiene un valor entero de la pizarra o un valor por defecto.
     * @param key Nombre de la clave.
     * @param fallback Valor devuelto si la clave no existe o no es entera.
     * @return Valor almacenado o `fallback`.
     */
    [[nodiscard]] int32_t GetInt(std::string_view key, int32_t fallback = 0) const noexcept {
        const auto* s = Find(HashKey(key));
        return (s && s->type == BlackboardValueType::Int) ? s->data.i : fallback;
    }

    /**
     * @brief Obtiene un valor flotante de la pizarra o un valor por defecto.
     * @param key Nombre de la clave.
     * @param fallback Valor devuelto si la clave no existe o no es flotante.
     * @return Valor almacenado o `fallback`.
     */
    [[nodiscard]] float GetFloat(std::string_view key, float fallback = 0.0f) const noexcept {
        const auto* s = Find(HashKey(key));
        return (s && s->type == BlackboardValueType::Float) ? s->data.f : fallback;
    }

    /**
     * @brief Obtiene un vector 3D de la pizarra o un valor por defecto.
     * @param key Nombre de la clave.
     * @param fallback Valor devuelto si la clave no existe o no es vectorial.
     * @return Valor almacenado o `fallback`.
     */
    [[nodiscard]] Point3D GetPoint3D(std::string_view key, const Point3D& fallback = Point3D{0.0f, 0.0f, 0.0f}) const noexcept {
        const auto* s = Find(HashKey(key));
        return (s && s->type == BlackboardValueType::Vec3) ? s->data.v : fallback;
    }

    /**
     * @brief Obtiene una referencia a entidad ECS de la pizarra o un valor por defecto.
     * @param key Nombre de la clave.
     * @param fallback Valor devuelto si la clave no existe o no es una entidad.
     * @return Entidad almacenada o `fallback`.
     */
    [[nodiscard]] Entity GetEntity(std::string_view key, Entity fallback = Entity::Null) const noexcept {
        const auto* s = Find(HashKey(key));
        return (s && s->type == BlackboardValueType::EntityRef) ? s->data.e : fallback;
    }
};

} // namespace Neleo
