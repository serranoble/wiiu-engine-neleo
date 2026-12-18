#pragma once

/**
 * @file ComponentPool.hpp
 * @ingroup engine_core
 * @brief Contenedor denso (Sparse Set) Zero-Alloc para almacenamiento contiguo de componentes ECS.
 */

#include <cstddef>
#include <cstdint>
#include <utility>
#include <array>
#include "Core/ECS/Entity.hpp"

namespace Neleo {

/**
 * @brief Interfaz polimórfica para contenedores de componentes heterogéneos en ECSWorld.
 */
class IComponentPool {
public:
    /** @brief Destructor virtual por defecto. */
    virtual ~IComponentPool() = default;

    /**
     * @brief Comprueba si la entidad posee un componente en este pool.
     * @param entity Entidad a consultar.
     * @return true si la entidad tiene componente; false en caso contrario.
     */
    [[nodiscard]] virtual bool Has(Entity entity) const noexcept = 0;

    /**
     * @brief Elimina el componente asociado a la entidad.
     * @param entity Entidad cuyo componente se eliminará.
     * @return true si existía y fue eliminado; false en caso contrario.
     */
    virtual bool Remove(Entity entity) noexcept = 0;

    /** @brief Elimina todos los componentes del pool. */
    virtual void Clear() noexcept = 0;

    /**
     * @brief Obtiene la cantidad de componentes activos en el pool.
     * @return Número de componentes almacenados.
     */
    [[nodiscard]] virtual size_t Size() const noexcept = 0;

    /**
     * @brief Obtiene la capacidad máxima de componentes del pool.
     * @return Capacidad máxima.
     */
    [[nodiscard]] virtual size_t Capacity() const noexcept = 0;
};

/**
 * @brief Contenedor de componentes Sparse-Set orientado a datos (Data-Oriented Design).
 * 
 * Estructura de almacenamiento dual:
 * 1. Arreglo Denso (Dense Data & Dense Entities): Almacena los componentes de forma compacta y contigua.
 *    Garantiza que la iteración de los sistemas en el bucle a 60 FPS sature al 100% las líneas de caché L1D
 *    (32 bytes) del procesador PowerPC 750CL Espresso mediante hardware prefetch secuencial.
 * 2. Arreglo Disperso (Sparse Array): Mapea el índice de la entidad a su ranura en el arreglo denso.
 * 
 * Complejidad de Operaciones:
 * - Has(Entity): O(1) tiempo constante (doble verificación de índice e identidad).
 * - Get(Entity): O(1) acceso directo.
 * - Emplace(Entity, ...): O(1) inserción al final del arreglo denso.
 * - Remove(Entity): O(1) eliminación mediante intercambio con el último elemento (Swap-and-Pop).
 * - Iteración: O(N) lineal y contigua sin huecos ni saltos indirectos de punteros.
 */
template <typename T, size_t MaxCapacity = 2048>
class ComponentPool final : public IComponentPool {
public:
    static constexpr uint32_t INVALID_INDEX = 0xFFFFFFFF; ///< Índice centinela que indica ranura vacía en el arreglo disperso.

    /** @brief Construye el pool inicializando el arreglo disperso con INVALID_INDEX. */
    ComponentPool() {
        m_sparse.fill(INVALID_INDEX);
    }

    /** @brief Destructor por defecto. */
    ~ComponentPool() override = default;

    ComponentPool(const ComponentPool&) = delete;
    ComponentPool& operator=(const ComponentPool&) = delete;
    /** @brief Constructor de movimiento por defecto. */
    ComponentPool(ComponentPool&&) noexcept = default;
    /**
     * @brief Operador de asignación por movimiento por defecto.
     * @return Referencia a este pool.
     */
    ComponentPool& operator=(ComponentPool&&) noexcept = default;

    /**
     * @brief Comprueba si la entidad posee un componente en este pool.
     * @param entity Entidad a consultar.
     * @return true si la entidad tiene componente válido; false en caso contrario.
     */
    [[nodiscard]] bool Has(Entity entity) const noexcept override {
        if (!entity.IsValid() || entity.Index() >= MaxCapacity) {
            return false;
        }
        uint32_t denseIdx = m_sparse[entity.Index()];
        return (denseIdx < m_denseCount) && (m_denseToEntity[denseIdx] == entity);
    }

    /**
     * @brief Obtiene un puntero mutable al componente de la entidad.
     * @param entity Entidad a consultar.
     * @return Puntero al componente, o nullptr si la entidad no lo posee.
     */
    [[nodiscard]] T* Get(Entity entity) noexcept {
        if (!Has(entity)) {
            return nullptr;
        }
        return &m_denseData[m_sparse[entity.Index()]];
    }

    /**
     * @brief Obtiene un puntero constante al componente de la entidad.
     * @param entity Entidad a consultar.
     * @return Puntero constante al componente, o nullptr si la entidad no lo posee.
     */
    [[nodiscard]] const T* Get(Entity entity) const noexcept {
        if (!Has(entity)) {
            return nullptr;
        }
        return &m_denseData[m_sparse[entity.Index()]];
    }

    /**
     * @brief Construye o reemplaza in-place el componente de una entidad.
     * @tparam Args Tipos de argumentos para el constructor de T.
     * @param entity Entidad destino.
     * @param args Argumentos reenviados al constructor de T.
     * @return Referencia al componente almacenado en el arreglo denso.
     */
    template <typename... Args>
    T& Emplace(Entity entity, Args&&... args) {
        if (Has(entity)) {
            uint32_t denseIdx = m_sparse[entity.Index()];
            m_denseData[denseIdx] = T(std::forward<Args>(args)...);
            return m_denseData[denseIdx];
        }

        if (m_denseCount >= MaxCapacity || entity.Index() >= MaxCapacity) {
            static T fallback{};
            return fallback;
        }

        uint32_t denseIdx = m_denseCount++;
        m_denseData[denseIdx] = T(std::forward<Args>(args)...);
        m_denseToEntity[denseIdx] = entity;
        m_sparse[entity.Index()] = denseIdx;

        return m_denseData[denseIdx];
    }

    /**
     * @brief Elimina el componente de la entidad mediante swap-and-pop.
     * @param entity Entidad cuyo componente se eliminará.
     * @return true si existía y fue eliminado; false en caso contrario.
     */
    bool Remove(Entity entity) noexcept override {
        if (!Has(entity)) {
            return false;
        }

        uint32_t denseIdxToRemove = m_sparse[entity.Index()];
        uint32_t lastDenseIdx = m_denseCount - 1;

        if (denseIdxToRemove != lastDenseIdx) {
            // Mover el último componente al hueco liberado
            m_denseData[denseIdxToRemove] = std::move(m_denseData[lastDenseIdx]);
            Entity lastEntity = m_denseToEntity[lastDenseIdx];
            m_denseToEntity[denseIdxToRemove] = lastEntity;
            m_sparse[lastEntity.Index()] = denseIdxToRemove;
        }

        m_sparse[entity.Index()] = INVALID_INDEX;
        --m_denseCount;
        return true;
    }

    /** @brief Vacía el pool reiniciando el arreglo disperso y el contador denso. */
    void Clear() noexcept override {
        m_sparse.fill(INVALID_INDEX);
        m_denseCount = 0;
    }

    /**
     * @brief Obtiene la cantidad de componentes activos.
     * @return Número de componentes almacenados.
     */
    [[nodiscard]] size_t Size() const noexcept override { return m_denseCount; }

    /**
     * @brief Obtiene la capacidad máxima del pool.
     * @return Capacidad máxima (MaxCapacity).
     */
    [[nodiscard]] size_t Capacity() const noexcept override { return MaxCapacity; }

    /**
     * @brief Obtiene un puntero mutable al arreglo denso de componentes.
     * @return Puntero al primer componente del arreglo denso.
     */
    [[nodiscard]] T* Data() noexcept { return m_denseData.data(); }

    /**
     * @brief Obtiene un puntero constante al arreglo denso de componentes.
     * @return Puntero constante al primer componente del arreglo denso.
     */
    [[nodiscard]] const T* Data() const noexcept { return m_denseData.data(); }

    /**
     * @brief Obtiene el arreglo paralelo de entidades correspondientes al arreglo denso.
     * @return Puntero constante al arreglo de entidades.
     */
    [[nodiscard]] const Entity* Entities() const noexcept { return m_denseToEntity.data(); }

    /**
     * @brief Iterador inicial mutable para bucles basados en rango.
     * @return Puntero al primer componente del arreglo denso.
     */
    [[nodiscard]] T* begin() noexcept { return m_denseData.data(); }
    /**
     * @brief Iterador final mutable para bucles basados en rango.
     * @return Puntero al final del arreglo denso.
     */
    [[nodiscard]] T* end() noexcept { return m_denseData.data() + m_denseCount; }
    /**
     * @brief Iterador inicial constante para bucles basados en rango.
     * @return Puntero constante al primer componente del arreglo denso.
     */
    [[nodiscard]] const T* begin() const noexcept { return m_denseData.data(); }
    /**
     * @brief Iterador final constante para bucles basados en rango.
     * @return Puntero constante al final del arreglo denso.
     */
    [[nodiscard]] const T* end() const noexcept { return m_denseData.data() + m_denseCount; }

private:
    std::array<T, MaxCapacity> m_denseData{};
    std::array<Entity, MaxCapacity> m_denseToEntity{};
    std::array<uint32_t, MaxCapacity> m_sparse{};
    uint32_t m_denseCount{0};
};

} // namespace Neleo
