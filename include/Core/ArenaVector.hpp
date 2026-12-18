#pragma once

/**
 * @file ArenaVector.hpp
 * @ingroup engine_core
 * @brief Vector de capacidad fija asignado contiguamente en una arena de memoria.
 */

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>
#include <type_traits>

namespace Neleo {

/**
 * @brief Vector de capacidad fija asignado contiguamente en una arena de memoria.
 *
 * Filosofía Data-Oriented Design (DOD):
 * - Memoria continua respaldada por una arena de memoria: cero llamadas a malloc/free en el heap.
 * - Alineación estricta en silicio (configurable hasta 256 bytes para hardware GX2).
 * - Semántica de vector para inserción y acceso (push_back, operator[], data, size, empty, clear).
 * - Erradica la fragmentación y la necesidad de invocar shrink_to_fit() en el heap.
 *
 * @tparam T Tipo de elemento almacenado (debe ser trivialmente destructible).
 */
template <typename T>
class ArenaVector {
public:
    static_assert(std::is_trivially_destructible_v<T>,
                  "ArenaVector requiere tipos trivialmente destructibles para reset O(1) en arenas.");

    /// @brief Construye un ArenaVector vacío sin respaldo de memoria.
    constexpr ArenaVector() noexcept = default;

    /**
     * @brief Construye un ArenaVector respaldado por un bloque de memoria preasignado.
     * @param memory Puntero al inicio del bloque en la arena.
     * @param capacity Capacidad máxima en número de elementos.
     */
    constexpr ArenaVector(T* memory, size_t capacity) noexcept
        : m_data(memory)
        , m_capacity(capacity)
        , m_count(0) {}

    /**
     * @brief Inserta una copia de un elemento al final si hay capacidad disponible.
     * @param item Elemento a copiar.
     */
    void push_back(const T& item) noexcept {
        if (m_data && m_count < m_capacity) {
            new (&m_data[m_count++]) T(item);
        }
    }

    /**
     * @brief Construye un elemento in-place al final si hay capacidad disponible.
     * @tparam Args Tipos de los argumentos de construcción.
     * @param args Argumentos reenviados al constructor de T.
     * @return Puntero al elemento construido, o nullptr si el vector está lleno.
     */
    template <typename... Args>
    T* try_emplace_back(Args&&... args) noexcept {
        if (m_data && m_count < m_capacity) {
            return new (&m_data[m_count++]) T(std::forward<Args>(args)...);
        }
        return nullptr;
    }

    /**
     * @brief Construye un elemento in-place al final y devuelve una referencia.
     * @tparam Args Tipos de los argumentos de construcción.
     * @param args Argumentos reenviados al constructor de T.
     * @return Referencia al elemento construido (o al último válido si está lleno).
     */
    template <typename... Args>
    T& emplace_back(Args&&... args) noexcept {
        if (m_data && m_count < m_capacity) {
            return *new (&m_data[m_count++]) T(std::forward<Args>(args)...);
        }
        return m_data[m_count > 0 ? m_count - 1 : 0];
    }

    /// @brief Devuelve el número actual de elementos almacenados.
    /// @return Cantidad de elementos activos.
    [[nodiscard]] constexpr size_t size() const noexcept { return m_count; }

    /// @brief Devuelve la capacidad máxima del vector.
    /// @return Capacidad total en elementos.
    [[nodiscard]] constexpr size_t capacity() const noexcept { return m_capacity; }

    /// @brief Indica si el vector no contiene elementos.
    /// @return true si size() == 0.
    [[nodiscard]] constexpr bool empty() const noexcept { return m_count == 0; }

    /// @brief Devuelve un puntero al búfer subyacente de elementos.
    /// @return Puntero mutable al primer elemento.
    [[nodiscard]] T* data() noexcept { return m_data; }

    /// @brief Devuelve un puntero constante al búfer subyacente de elementos.
    /// @return Puntero constante al primer elemento.
    [[nodiscard]] const T* data() const noexcept { return m_data; }

    /// @brief Iterador mutable al inicio del vector.
    /// @return Puntero al primer elemento.
    [[nodiscard]] T* begin() noexcept { return m_data; }

    /// @brief Iterador constante al inicio del vector.
    /// @return Puntero constante al primer elemento.
    [[nodiscard]] const T* begin() const noexcept { return m_data; }

    /// @brief Iterador mutable al final del vector.
    /// @return Puntero más allá del último elemento.
    [[nodiscard]] T* end() noexcept { return m_data + m_count; }

    /// @brief Iterador constante al final del vector.
    /// @return Puntero constante más allá del último elemento.
    [[nodiscard]] const T* end() const noexcept { return m_data + m_count; }

    /**
     * @brief Acceso indexado mutable sin comprobación de límites.
     * @param index Índice del elemento.
     * @return Referencia al elemento en la posición indicada.
     */
    T& operator[](size_t index) noexcept { return m_data[index]; }

    /**
     * @brief Acceso indexado constante sin comprobación de límites.
     * @param index Índice del elemento.
     * @return Referencia constante al elemento en la posición indicada.
     */
    const T& operator[](size_t index) const noexcept { return m_data[index]; }

    /// @brief Reinicia el contador de elementos a cero en O(1) sin liberar memoria.
    void clear() noexcept { m_count = 0; }

private:
    T* m_data{nullptr};
    size_t m_capacity{0};
    size_t m_count{0};
};

} // namespace Neleo
