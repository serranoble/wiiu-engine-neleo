#pragma once

/**
 * @file RingBuffer.hpp
 * @ingroup engine_core
 * @brief Búfer circular FIFO de capacidad fija sin asignaciones dinámicas.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Neleo {

/**
 * @brief Cola circular FIFO sin asignaciones dinámicas alineada a línea de caché L1D (32 B).
 *
 * Opera en O(1) sin asignaciones en heap; cuando N es potencia de 2 utiliza máscara bit a bit.
 *
 * @tparam T Tipo de los elementos almacenados.
 * @tparam N Capacidad fija de la cola.
 * @tparam Alignment Alineación en bytes del búfer interno.
 */
template <typename T, size_t N, size_t Alignment = 32>
class RingBuffer {
public:
    static_assert(N > 0u, "RingBuffer capacity N must be > 0");
    static_assert(Alignment >= alignof(T) && (Alignment & (Alignment - 1u)) == 0u,
                  "RingBuffer Alignment must be a power of 2 >= alignof(T)");

    using value_type = T;   ///< Tipo de los elementos almacenados.
    using size_type = size_t; ///< Tipo entero utilizado para tamaños e índices.

    /// @brief Construye una cola circular vacía.
    constexpr RingBuffer() noexcept = default;

    /**
     * @brief Inserta una copia del elemento al final de la cola si hay espacio.
     * @param item Elemento a copiar.
     * @return true si se insertó; false si la cola está llena.
     */
    [[nodiscard]] bool Push(const T& item) noexcept {
        if (m_count >= N) return false;
        m_data[m_tail] = item;
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
        return true;
    }

    /**
     * @brief Inserta un elemento moviéndolo al final de la cola si hay espacio.
     * @param item Elemento a mover.
     * @return true si se insertó; false si la cola está llena.
     */
    [[nodiscard]] bool Push(T&& item) noexcept {
        if (m_count >= N) return false;
        m_data[m_tail] = std::move(item);
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
        return true;
    }

    /**
     * @brief Inserta una copia del elemento sobrescribiendo el más antiguo si la cola está llena.
     * @param item Elemento a copiar.
     */
    void PushOverwrite(const T& item) noexcept {
        if (m_count >= N) {
            m_head = AdvanceIndex(m_head);
            --m_count;
        }
        m_data[m_tail] = item;
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
    }

    /**
     * @brief Inserta un elemento moviéndolo y sobrescribiendo el más antiguo si la cola está llena.
     * @param item Elemento a mover.
     */
    void PushOverwrite(T&& item) noexcept {
        if (m_count >= N) {
            m_head = AdvanceIndex(m_head);
            --m_count;
        }
        m_data[m_tail] = std::move(item);
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
    }

    /**
     * @brief Extrae el elemento más antiguo de la cola.
     * @param outItem Variable de salida donde se mueve el elemento extraído.
     * @return true si la cola tenía al menos un elemento; false si estaba vacía.
     */
    [[nodiscard]] bool Pop(T& outItem) noexcept {
        if (m_count == 0u) return false;
        outItem = std::move(m_data[m_head]);
        m_head = AdvanceIndex(m_head);
        --m_count;
        return true;
    }

    /// @brief Obtiene un puntero mutable al elemento más antiguo sin extraerlo.
    /// @return Puntero al frente de la cola, o nullptr si está vacía.
    [[nodiscard]] T* PeekFront() noexcept {
        return (m_count > 0u) ? &m_data[m_head] : nullptr;
    }

    /// @brief Obtiene un puntero constante al elemento más antiguo sin extraerlo.
    /// @return Puntero constante al frente de la cola, o nullptr si está vacía.
    [[nodiscard]] const T* PeekFront() const noexcept {
        return (m_count > 0u) ? &m_data[m_head] : nullptr;
    }

    /**
     * @brief Obtiene un puntero mutable al elemento en la posición lógica indicada.
     * @param logicalIndex Índice lógico desde el frente [0, Size()).
     * @return Puntero al elemento, o nullptr si está fuera de rango.
     */
    [[nodiscard]] T* PeekAt(size_t logicalIndex) noexcept {
        if (logicalIndex >= m_count) return nullptr;
        return &m_data[OffsetIndex(logicalIndex)];
    }

    /**
     * @brief Obtiene un puntero constante al elemento en la posición lógica indicada.
     * @param logicalIndex Índice lógico desde el frente [0, Size()).
     * @return Puntero constante al elemento, o nullptr si está fuera de rango.
     */
    [[nodiscard]] const T* PeekAt(size_t logicalIndex) const noexcept {
        if (logicalIndex >= m_count) return nullptr;
        return &m_data[OffsetIndex(logicalIndex)];
    }

    /// @brief Vacía la cola reiniciando índices y contador en O(1).
    void Clear() noexcept {
        m_head = 0u;
        m_tail = 0u;
        m_count = 0u;
    }

    /// @brief Devuelve el número actual de elementos en la cola.
    /// @return Cantidad de elementos en el búfer.
    [[nodiscard]] size_t Size() const noexcept { return m_count; }
    /// @brief Devuelve la capacidad máxima fija N.
    /// @return Capacidad total del búfer.
    [[nodiscard]] static constexpr size_t Capacity() noexcept { return N; }
    /// @brief Indica si la cola está vacía.
    /// @return true si no hay elementos.
    [[nodiscard]] bool Empty() const noexcept { return m_count == 0u; }
    /// @brief Indica si la cola está llena.
    /// @return true si alcanzó la capacidad N.
    [[nodiscard]] bool Full() const noexcept { return m_count >= N; }

private:
    [[nodiscard]] static constexpr size_t AdvanceIndex(size_t idx) noexcept {
        if constexpr ((N & (N - 1u)) == 0u) {
            return (idx + 1u) & (N - 1u);
        } else {
            return (idx + 1u >= N) ? 0u : (idx + 1u);
        }
    }

    [[nodiscard]] constexpr size_t OffsetIndex(size_t logicalIndex) const noexcept {
        if constexpr ((N & (N - 1u)) == 0u) {
            return (m_head + logicalIndex) & (N - 1u);
        } else {
            return (m_head + logicalIndex) % N;
        }
    }

    alignas(Alignment) std::array<T, N> m_data{};
    size_t m_head{0u};
    size_t m_tail{0u};
    size_t m_count{0u};
};

} // namespace Neleo
