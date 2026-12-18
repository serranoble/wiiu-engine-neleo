#pragma once

/**
 * @file ResourceHandle.hpp
 * @ingroup engine_core
 * @brief Handles generacionales de 32 bits y pool contiguo de capacidad fija.
 */

#include <cstdint>
#include <cstddef>
#include <new>
#include <utility>
#include <array>
#include <mutex>

namespace Neleo {

/**
 * @brief Handle de índice generacional compacto de 32 bits.
 *
 * Estructura de 32 bits:
 * - Bits 0..15: Índice de ranura en el pool (hasta 65 535 ranuras).
 * - Bits 16..31: Contador de generación (evita punteros colgantes y uso tras liberación).
 *
 * @tparam T Tipo del recurso referenciado.
 */
template <typename T>
struct ResourceHandle {
    uint32_t id{0}; ///< Identificador empaquetado (0 representa un handle nulo o inválido).

    static constexpr uint32_t INDEX_MASK = 0x0000FFFF; ///< Máscara de bits para el índice de ranura.
    static constexpr uint32_t GEN_SHIFT  = 16;         ///< Desplazamiento de bits para la generación.
    static constexpr uint32_t GEN_MASK   = 0xFFFF0000; ///< Máscara de bits para la generación.

    /// @brief Construye un handle nulo inválido.
    constexpr ResourceHandle() noexcept = default;
    
    /**
     * @brief Construye un handle a partir de un índice de ranura y una generación.
     * @param index Índice de ranura en el pool.
     * @param generation Contador de generación de la ranura.
     */
    constexpr explicit ResourceHandle(uint16_t index, uint16_t generation) noexcept
        : id(static_cast<uint32_t>(index) | (static_cast<uint32_t>(generation) << GEN_SHIFT)) {}

    /// @brief Indica si el handle es distinto de nulo.
    /// @return true si el handle es válido.
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return id != 0;
    }

    /// @brief Extrae el índice de ranura del handle.
    /// @return Índice de 16 bits.
    [[nodiscard]] constexpr uint16_t GetIndex() const noexcept {
        return static_cast<uint16_t>(id & INDEX_MASK);
    }

    /// @brief Extrae el contador de generación del handle.
    /// @return Generación de 16 bits.
    [[nodiscard]] constexpr uint16_t GetGeneration() const noexcept {
        return static_cast<uint16_t>(id >> GEN_SHIFT);
    }

    /// @brief Conversión explícita a booleano equivalente a IsValid().
    /// @return true si el handle es válido.
    constexpr explicit operator bool() const noexcept {
        return IsValid();
    }

    /// @brief Operador de igualdad por valor empaquetado.
    /// @param other Handle con el que comparar.
    /// @return true si ambos handles tienen el mismo identificador.
    constexpr bool operator==(const ResourceHandle& other) const noexcept = default;
    /// @brief Operador de desigualdad por valor empaquetado.
    /// @param other Handle con el que comparar.
    /// @return true si los handles difieren en su identificador.
    constexpr bool operator!=(const ResourceHandle& other) const noexcept = default;
};

/**
 * @brief Pool de recursos contiguo de capacidad fija con generación de 16 bits por ranura.
 * 
 * Diseñado bajo filosofía Data-Oriented Design (DOD):
 * - Memoria pre-alocada contigua: CERO alocaciones dinámicas en el bucle interactivo de 60 FPS.
 * - Adquisición y liberación en O(1) mediante free-list indexada.
 * - Validación atómica/thread-safe o por exclusión mutua para entornos multihilo.
 */
template <typename T, size_t Capacity>
class ResourcePool {
public:
    static_assert(Capacity <= 0xFFFF, "ResourcePool Capacity no puede exceder 65535 ranuras (16 bits).");
    static_assert(Capacity > 0, "ResourcePool Capacity debe ser mayor que cero.");

    /// @brief Construye el pool inicializando la lista libre y las generaciones en 1.
    ResourcePool() noexcept {
        for (size_t i = 0; i < Capacity; ++i) {
            // Empezamos las generaciones en 1 para que id = 0 nunca colisione con un handle válido
            m_slots[i].generation = 1;
            m_slots[i].isAlive = false;
            m_freeIndices[i] = static_cast<uint16_t>(Capacity - 1 - i);
        }
        m_freeCount = Capacity;
    }

    /// @brief Destruye todos los recursos activos del pool.
    ~ResourcePool() {
        Clear();
    }

    ResourcePool(const ResourcePool&) = delete;
    ResourcePool& operator=(const ResourcePool&) = delete;
    ResourcePool(ResourcePool&&) = delete;
    ResourcePool& operator=(ResourcePool&&) = delete;

    /**
     * @brief Construye un nuevo objeto T en una ranura libre y retorna su handle generacional.
     * @tparam Args Tipos de los argumentos de construcción de T.
     * @param args Argumentos reenviados al constructor de T.
     * @return Handle generacional al recurso creado, o handle nulo si el pool está lleno.
     */
    template <typename... Args>
    [[nodiscard]] ResourceHandle<T> Emplace(Args&&... args) {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (m_freeCount == 0) {
            return ResourceHandle<T>(); // Pool saturado, retorna handle inválido
        }

        const uint16_t index = m_freeIndices[m_freeCount - 1];
        Slot& slot = m_slots[index];
        new (slot.storage) T(std::forward<Args>(args)...);
        --m_freeCount;
        slot.isAlive = true;
        ++m_activeCount;

        return ResourceHandle<T>(index, slot.generation);
    }

    /**
     * @brief Resuelve un handle a un puntero crudo de solo-lectura / modificación.
     * Si el handle es nulo o expiró (generación obsoleta), retorna nullptr en O(1).
     * @param handle Handle generacional del recurso a consultar.
     * @return Puntero al objeto T si está vivo y coincide su generación, o nullptr en caso contrario.
     */
    [[nodiscard]] T* Get(ResourceHandle<T> handle) noexcept {
        if (!handle.IsValid()) return nullptr;

        uint16_t index = handle.GetIndex();
        if (index >= Capacity) return nullptr;

        std::lock_guard<std::mutex> lock(m_mutex);
        Slot& slot = m_slots[index];

        if (!slot.isAlive || slot.generation != handle.GetGeneration()) {
            return nullptr; // Handle obsoleto (Use-After-Free prevenido deterministamente)
        }

        return std::launder(reinterpret_cast<T*>(slot.storage));
    }

    /**
     * @brief Versión constante de resolución de handle.
     * @param handle Handle generacional del recurso a consultar.
     * @return Puntero constante al objeto T si está vivo y coincide su generación, o nullptr en caso contrario.
     */
    [[nodiscard]] const T* Get(ResourceHandle<T> handle) const noexcept {
        if (!handle.IsValid()) return nullptr;

        uint16_t index = handle.GetIndex();
        if (index >= Capacity) return nullptr;

        std::lock_guard<std::mutex> lock(m_mutex);
        const Slot& slot = m_slots[index];

        if (!slot.isAlive || slot.generation != handle.GetGeneration()) {
            return nullptr;
        }

        return std::launder(reinterpret_cast<const T*>(slot.storage));
    }

    /**
     * @brief Destruye el recurso asociado al handle, incrementa la generación de la ranura
     * y anula el handle llamador por referencia.
     * @param handle Handle del recurso a destruir (se anula tras la operación).
     */
    void Destroy(ResourceHandle<T>& handle) noexcept {
        if (!handle.IsValid()) return;

        uint16_t index = handle.GetIndex();
        if (index >= Capacity) return;

        std::lock_guard<std::mutex> lock(m_mutex);
        Slot& slot = m_slots[index];

        if (slot.isAlive && slot.generation == handle.GetGeneration()) {
            std::launder(reinterpret_cast<T*>(slot.storage))->~T();
            slot.isAlive = false;

            // Incremento de generación: Toda copia previa del handle queda invalidada instantáneamente
            slot.generation++;
            if (slot.generation == 0) {
                slot.generation = 1; // Evitar que generation quede en 0
            }

            if (m_freeCount < Capacity) {
                m_freeIndices[m_freeCount++] = index;
            }
            if (m_activeCount > 0) {
                --m_activeCount;
            }
        }

        // Anulación del handle del llamador
        handle = ResourceHandle<T>();
    }

    /**
     * @brief Comprueba si el handle apunta a un objeto vivo válido.
     * @param handle Handle generacional a validar.
     * @return true si el recurso sigue vivo y su generación coincide.
     */
    [[nodiscard]] bool IsAlive(ResourceHandle<T> handle) const noexcept {
        return Get(handle) != nullptr;
    }

    /**
     * @brief Destruye todos los recursos activos del pool y resetea las ranuras.
     */
    void Clear() noexcept {
        std::lock_guard<std::mutex> lock(m_mutex);

        for (size_t i = 0; i < Capacity; ++i) {
            Slot& slot = m_slots[i];
            if (slot.isAlive) {
                std::launder(reinterpret_cast<T*>(slot.storage))->~T();
                slot.isAlive = false;
                slot.generation++;
                if (slot.generation == 0) slot.generation = 1;
            }
            m_freeIndices[i] = static_cast<uint16_t>(Capacity - 1 - i);
        }

        m_freeCount = Capacity;
        m_activeCount = 0;
    }

    /// @brief Devuelve el número de recursos activos actualmente en el pool.
    /// @return Conteo de ranuras vivas.
    [[nodiscard]] size_t GetActiveCount() const noexcept {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_activeCount;
    }

    /**
     * @brief Itera sobre todos los recursos activos ejecutando una función sobre cada uno.
     * @tparam Fn Tipo invocable que acepta T&.
     * @param fn Función a ejecutar por cada recurso activo.
     */
    template <typename Fn>
    void ForEachActive(Fn&& fn) noexcept {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (size_t i = 0; i < Capacity; ++i) {
            if (m_slots[i].isAlive) {
                fn(*std::launder(reinterpret_cast<T*>(m_slots[i].storage)));
            }
        }
    }

    /// @brief Devuelve la capacidad máxima del pool en número de ranuras.
    /// @return Capacidad fija del pool.
    [[nodiscard]] constexpr size_t GetCapacity() const noexcept {
        return Capacity;
    }

private:
    struct Slot {
        alignas(alignof(T)) uint8_t storage[sizeof(T)];
        uint16_t generation{1};
        bool isAlive{false};
    };

    mutable std::mutex m_mutex;
    std::array<Slot, Capacity> m_slots{};
    std::array<uint16_t, Capacity> m_freeIndices{};
    size_t m_freeCount{0};
    size_t m_activeCount{0};
};

} // namespace Neleo
