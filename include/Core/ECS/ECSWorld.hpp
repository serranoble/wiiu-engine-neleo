#pragma once

/**
 * @file ECSWorld.hpp
 * @ingroup engine_core
 * @brief Mundo ECS principal para creación de entidades, registro de componentes y consultas tipadas.
 */

#include <atomic>
#include <memory>
#include <array>
#include <utility>
#include <cstdint>
#include <cstddef>
#include "Core/ECS/Entity.hpp"
#include "Core/ECS/ComponentPool.hpp"

namespace Neleo {

/**
 * @brief Identificador numérico único por tipo de componente.
 */
using ComponentTypeID = uint32_t;

/**
 * @brief Genera y retorna el siguiente identificador único de tipo de componente.
 * @return Nuevo ComponentTypeID incremental.
 */
inline ComponentTypeID GetNextComponentTypeID() noexcept {
    static std::atomic<ComponentTypeID> s_counter{0};
    return s_counter.fetch_add(1, std::memory_order_relaxed);
}

/**
 * @brief Obtiene el identificador único asociado al tipo de componente T.
 * @tparam T Tipo de componente.
 * @return Identificador único de T.
 */
template <typename T>
inline ComponentTypeID GetComponentTypeID() noexcept {
    static const ComponentTypeID s_id = GetNextComponentTypeID();
    return s_id;
}

/**
 * @brief Registro central de entidades, pools de componentes y despacho de vistas (ECSWorld).
 * 
 * Diseñado bajo los principios de Data-Oriented Design (DOD) para consolas:
 * - Capacidad pre-alocada de 2,048 entidades: CERO fragmentación de memoria ni alocaciones en caliente.
 * - Validación generacional O(1) en cada acceso, erradicando al 100% referencias obsoletas (Use-After-Free).
 * - Consulta por vistas (Views) de múltiples componentes con optimización Sparse-Set (iterando siempre el
 *   pool de menor tamaño para minimizar accesos).
 */
class ECSWorld {
public:
    static constexpr size_t MAX_ENTITIES = 2048;        ///< Capacidad máxima simultánea de entidades vivas.
    static constexpr size_t MAX_COMPONENT_TYPES = 64;   ///< Número máximo de tipos de componentes registrables.

    /** @brief Construye un mundo ECS vacío pre-alocando los arreglos de entidades. */
    ECSWorld();
    /** @brief Destructor por defecto. */
    ~ECSWorld();

    ECSWorld(const ECSWorld&) = delete;
    ECSWorld& operator=(const ECSWorld&) = delete;
    /** @brief Constructor de movimiento por defecto. */
    ECSWorld(ECSWorld&&) noexcept = default;
    /**
     * @brief Operador de asignación por movimiento por defecto.
     * @return Referencia a este mundo ECS.
     */
    ECSWorld& operator=(ECSWorld&&) noexcept = default;

    /**
     * @brief Crea una nueva entidad adquiriendo una ranura libre y su generación actual.
     * @return Nueva entidad válida o Entity::Invalid() si se alcanzó la capacidad máxima.
     */
    [[nodiscard]] Entity CreateEntity();

    /**
     * @brief Destruye una entidad, removiendo todos sus componentes e incrementando su generación.
     * @param entity Entidad a destruir.
     * @return true si la entidad estaba viva y fue destruida; false en caso contrario.
     */
    bool DestroyEntity(Entity entity);

    /**
     * @brief Verifica si una entidad está viva y su generación coincide.
     * @param entity Entidad a consultar.
     * @return true si la entidad está viva y su generación es válida.
     */
    [[nodiscard]] bool IsAlive(Entity entity) const noexcept;

    /**
     * @brief Retorna el número de entidades vivas en el mundo.
     * @return Cantidad de entidades activas.
     */
    [[nodiscard]] size_t GetLivingEntityCount() const noexcept { return m_livingCount; }

    /**
     * @brief Alias de GetLivingEntityCount().
     * @return Cantidad de entidades activas.
     */
    [[nodiscard]] size_t GetEntityCount() const noexcept { return m_livingCount; }

    /**
     * @brief Retorna la capacidad máxima de entidades soportadas.
     * @return Capacidad máxima de entidades (MAX_ENTITIES).
     */
    [[nodiscard]] static constexpr size_t GetMaxEntities() noexcept { return MAX_ENTITIES; }

    /**
     * @brief Limpia todas las entidades y componentes activos.
     */
    void Clear();

    // -------------------------------------------------------------------------
    // Gestión de Componentes
    // -------------------------------------------------------------------------

    /**
     * @brief Añade o reemplaza un componente de tipo T en la entidad indicada.
     * @tparam T Tipo de componente.
     * @tparam Args Tipos de argumentos para el constructor de T.
     * @param entity Entidad destino.
     * @param args Argumentos reenviados al constructor de T.
     * @return Referencia al componente creado o actualizado.
     */
    template <typename T, typename... Args>
    T& AddComponent(Entity entity, Args&&... args) {
        if (!IsAlive(entity)) {
            static T fallback{};
            return fallback;
        }
        auto& pool = GetOrCreatePool<T>();
        return pool.Emplace(entity, std::forward<Args>(args)...);
    }

    /**
     * @brief Alias de AddComponent() para construir in-place un componente de tipo T.
     * @tparam T Tipo de componente.
     * @tparam Args Tipos de argumentos para el constructor de T.
     * @param entity Entidad destino.
     * @param args Argumentos reenviados al constructor de T.
     * @return Referencia al componente creado o actualizado.
     */
    template <typename T, typename... Args>
    T& EmplaceComponent(Entity entity, Args&&... args) {
        return AddComponent<T>(entity, std::forward<Args>(args)...);
    }

    /**
     * @brief Elimina el componente de tipo T de la entidad indicada.
     * @tparam T Tipo de componente.
     * @param entity Entidad objetivo.
     * @return true si el componente existía y fue eliminado; false en caso contrario.
     */
    template <typename T>
    bool RemoveComponent(Entity entity) noexcept {
        if (!IsAlive(entity)) return false;
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return false;
        return m_pools[id]->Remove(entity);
    }

    /**
     * @brief Obtiene un puntero mutable al componente de tipo T de una entidad.
     * @tparam T Tipo de componente.
     * @param entity Entidad objetivo.
     * @return Puntero al componente, o nullptr si no existe o la entidad no está viva.
     */
    template <typename T>
    [[nodiscard]] T* GetComponent(Entity entity) noexcept {
        if (!IsAlive(entity)) return nullptr;
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return nullptr;
        auto* pool = static_cast<ComponentPool<T, MAX_ENTITIES>*>(m_pools[id].get());
        return pool->Get(entity);
    }

    /**
     * @brief Obtiene un puntero constante al componente de tipo T de una entidad.
     * @tparam T Tipo de componente.
     * @param entity Entidad objetivo.
     * @return Puntero constante al componente, o nullptr si no existe o la entidad no está viva.
     */
    template <typename T>
    [[nodiscard]] const T* GetComponent(Entity entity) const noexcept {
        if (!IsAlive(entity)) return nullptr;
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return nullptr;
        const auto* pool = static_cast<const ComponentPool<T, MAX_ENTITIES>*>(m_pools[id].get());
        return pool->Get(entity);
    }

    /**
     * @brief Comprueba si una entidad viva posee un componente de tipo T.
     * @tparam T Tipo de componente.
     * @param entity Entidad objetivo.
     * @return true si la entidad está viva y posee el componente; false en caso contrario.
     */
    template <typename T>
    [[nodiscard]] bool HasComponent(Entity entity) const noexcept {
        if (!IsAlive(entity)) return false;
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return false;
        return m_pools[id]->Has(entity);
    }

    /**
     * @brief Obtiene o crea el ComponentPool asociado al tipo T.
     * @tparam T Tipo de componente.
     * @return Referencia al pool de componentes de tipo T.
     */
    template <typename T>
    ComponentPool<T, MAX_ENTITIES>& GetOrCreatePool() {
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES) {
            static ComponentPool<T, MAX_ENTITIES> fallbackPool;
            return fallbackPool;
        }
        if (!m_pools[id]) {
            m_pools[id] = std::make_unique<ComponentPool<T, MAX_ENTITIES>>();
        }
        return *static_cast<ComponentPool<T, MAX_ENTITIES>*>(m_pools[id].get());
    }

    /**
     * @brief Obtiene un puntero mutable al ComponentPool de tipo T si ya existe.
     * @tparam T Tipo de componente.
     * @return Puntero al pool, o nullptr si aún no ha sido creado.
     */
    template <typename T>
    [[nodiscard]] ComponentPool<T, MAX_ENTITIES>* GetPool() noexcept {
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return nullptr;
        return static_cast<ComponentPool<T, MAX_ENTITIES>*>(m_pools[id].get());
    }

    /**
     * @brief Obtiene un puntero constante al ComponentPool de tipo T si ya existe.
     * @tparam T Tipo de componente.
     * @return Puntero constante al pool, o nullptr si aún no ha sido creado.
     */
    template <typename T>
    [[nodiscard]] const ComponentPool<T, MAX_ENTITIES>* GetPool() const noexcept {
        ComponentTypeID id = GetComponentTypeID<T>();
        if (id >= MAX_COMPONENT_TYPES || !m_pools[id]) return nullptr;
        return static_cast<const ComponentPool<T, MAX_ENTITIES>*>(m_pools[id].get());
    }

    // -------------------------------------------------------------------------
    // Vistas e Iteración Rápida de Sistemas (Sparse-Set View Queries)
    // -------------------------------------------------------------------------

    /**
     * @brief Itera sobre todas las entidades que poseen el componente T.
     * @tparam T Tipo de componente a consultar.
     * @tparam Func Tipo de función/lambda invocada por cada entidad.
     * @param func Función invocada con (Entity, T&).
     */
    template <typename T, typename Func>
    void ForEach(Func&& func) {
        auto* pool = GetPool<T>();
        if (!pool) return;
        T* data = pool->Data();
        const Entity* entities = pool->Entities();
        size_t count = pool->Size();
        for (size_t i = 0; i < count; ++i) {
            func(entities[i], data[i]);
        }
    }

    /**
     * @brief Itera sobre todas las entidades que poseen conjuntamente T1 y T2.
     * Optimización Sparse-Set: Recorre el arreglo denso del pool más pequeño y consulta el segundo en O(1).
     * @tparam T1 Primer tipo de componente.
     * @tparam T2 Segundo tipo de componente.
     * @tparam Func Tipo de función/lambda invocada por cada entidad.
     * @param func Función invocada con (Entity, T1&, T2&).
     */
    template <typename T1, typename T2, typename Func>
    void ForEach(Func&& func) {
        auto* pool1 = GetPool<T1>();
        auto* pool2 = GetPool<T2>();
        if (!pool1 || !pool2) return;

        if (pool1->Size() <= pool2->Size()) {
            T1* data1 = pool1->Data();
            const Entity* entities1 = pool1->Entities();
            size_t count1 = pool1->Size();
            for (size_t i = 0; i < count1; ++i) {
                Entity e = entities1[i];
                if (T2* c2 = pool2->Get(e)) {
                    func(e, data1[i], *c2);
                }
            }
        } else {
            T2* data2 = pool2->Data();
            const Entity* entities2 = pool2->Entities();
            size_t count2 = pool2->Size();
            for (size_t i = 0; i < count2; ++i) {
                Entity e = entities2[i];
                if (T1* c1 = pool1->Get(e)) {
                    func(e, *c1, data2[i]);
                }
            }
        }
    }

    /**
     * @brief Itera sobre todas las entidades que poseen conjuntamente T1, T2 y T3.
     * @tparam T1 Primer tipo de componente.
     * @tparam T2 Segundo tipo de componente.
     * @tparam T3 Tercer tipo de componente.
     * @tparam Func Tipo de función/lambda invocada por cada entidad.
     * @param func Función invocada con (Entity, T1&, T2&, T3&).
     */
    template <typename T1, typename T2, typename T3, typename Func>
    void ForEach(Func&& func) {
        auto* pool1 = GetPool<T1>();
        auto* pool2 = GetPool<T2>();
        auto* pool3 = GetPool<T3>();
        if (!pool1 || !pool2 || !pool3) return;

        size_t s1 = pool1->Size();
        size_t s2 = pool2->Size();
        size_t s3 = pool3->Size();

        if (s1 <= s2 && s1 <= s3) {
            T1* d1 = pool1->Data();
            const Entity* ents = pool1->Entities();
            for (size_t i = 0; i < s1; ++i) {
                Entity e = ents[i];
                T2* c2 = pool2->Get(e);
                T3* c3 = pool3->Get(e);
                if (c2 && c3) func(e, d1[i], *c2, *c3);
            }
        } else if (s2 <= s1 && s2 <= s3) {
            T2* d2 = pool2->Data();
            const Entity* ents = pool2->Entities();
            for (size_t i = 0; i < s2; ++i) {
                Entity e = ents[i];
                T1* c1 = pool1->Get(e);
                T3* c3 = pool3->Get(e);
                if (c1 && c3) func(e, *c1, d2[i], *c3);
            }
        } else {
            T3* d3 = pool3->Data();
            const Entity* ents = pool3->Entities();
            for (size_t i = 0; i < s3; ++i) {
                Entity e = ents[i];
                T1* c1 = pool1->Get(e);
                T2* c2 = pool2->Get(e);
                if (c1 && c2) func(e, *c1, *c2, d3[i]);
            }
        }
    }

    /**
     * @brief Itera sobre todas las entidades vivas registradas en el mundo.
     * @tparam Func Tipo de función/lambda invocada por cada entidad.
     * @param func Función invocada con (Entity).
     */
    template <typename Func>
    void ForEachLivingEntity(Func&& func) const {
        uint32_t visited = 0;
        for (uint32_t i = 0; i < MAX_ENTITIES && visited < m_livingCount; ++i) {
            if (m_alive[i]) {
                func(Entity(i, m_generations[i]));
                ++visited;
            }
        }
    }

    // -------------------------------------------------------------------------
    // Autodiagnóstico y Verificación Unitaria
    // -------------------------------------------------------------------------

    /**
     * @brief Ejecuta el autodiagnóstico integral de integridad de la arquitectura ECS en el arranque.
     * @return true si todas las pruebas de integridad ECS pasaron correctamente.
     */
    [[nodiscard]] static bool VerifyECSIntegrity();

private:
    std::array<uint32_t, MAX_ENTITIES> m_freeIndices{};
    uint32_t m_freeCount{MAX_ENTITIES};
    std::array<uint16_t, MAX_ENTITIES> m_generations{};
    std::array<bool, MAX_ENTITIES> m_alive{};
    uint32_t m_livingCount{0};

    std::array<std::unique_ptr<IComponentPool>, MAX_COMPONENT_TYPES> m_pools{};
};

} // namespace Neleo
