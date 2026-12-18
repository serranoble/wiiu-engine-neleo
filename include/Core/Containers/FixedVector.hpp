#pragma once

/**
 * @file FixedVector.hpp
 * @ingroup engine_core
 * @brief Vector de capacidad fija en línea sin asignaciones en heap.
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace Neleo {

/**
 * @brief Vector de capacidad fija sin asignaciones dinámicas alineado a línea de caché L1D (32 B).
 *
 * Almacena hasta N elementos contiguos en memoria inline sin usar el heap.
 * Soporta tipos triviales y no triviales mediante std::construct_at y std::destroy_at.
 *
 * @tparam T Tipo de los elementos almacenados.
 * @tparam N Capacidad máxima fija en elementos.
 * @tparam Alignment Alineación en bytes del almacenamiento interno (potencia de 2).
 */
template <typename T, size_t N, size_t Alignment = 32>
class FixedVector {
public:
    static_assert(N > 0u, "FixedVector capacity N must be > 0");
    static_assert(Alignment >= alignof(T) && (Alignment & (Alignment - 1u)) == 0u,
                  "FixedVector Alignment must be a power of 2 >= alignof(T)");

    using value_type = T;     ///< Tipo de los elementos almacenados.
    using size_type = size_t; ///< Tipo entero utilizado para tamaños e índices.

    /// @brief Construye un vector vacío.
    constexpr FixedVector() noexcept = default;

    /// @brief Destruye todos los elementos contenidos.
    ~FixedVector() noexcept { Clear(); }

    /**
     * @brief Constructor de copia.
     * @param other Vector origen a copiar elemento a elemento.
     */
    FixedVector(const FixedVector& other) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), *other.Ptr(i));
            ++m_size;
        }
    }

    /**
     * @brief Operador de asignación por copia.
     * @param other Vector origen a copiar.
     * @return Referencia a *this.
     */
    FixedVector& operator=(const FixedVector& other) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        if (this == &other) return *this;
        Clear();
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), *other.Ptr(i));
            ++m_size;
        }
        return *this;
    }

    /**
     * @brief Constructor por movimiento.
     * @param other Vector origen cuyos elementos se mueven y queda vacío.
     */
    FixedVector(FixedVector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), std::move(*other.Ptr(i)));
            ++m_size;
        }
        other.Clear();
    }

    /**
     * @brief Operador de asignación por movimiento.
     * @param other Vector origen cuyos elementos se mueven y queda vacío.
     * @return Referencia a *this.
     */
    FixedVector& operator=(FixedVector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (this == &other) return *this;
        Clear();
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), std::move(*other.Ptr(i)));
            ++m_size;
        }
        other.Clear();
        return *this;
    }

    /**
     * @brief Inserta una copia del elemento al final si hay espacio disponible.
     * @param item Elemento a copiar.
     * @return true si se insertó; false si el vector estaba lleno.
     */
    [[nodiscard]] bool PushBack(const T& item) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        if (m_size >= N) return false;
        std::construct_at(RawPtr(m_size), item);
        ++m_size;
        return true;
    }

    /**
     * @brief Inserta un elemento moviéndolo al final si hay espacio disponible.
     * @param item Elemento a mover.
     * @return true si se insertó; false si el vector estaba lleno.
     */
    [[nodiscard]] bool PushBack(T&& item) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (m_size >= N) return false;
        std::construct_at(RawPtr(m_size), std::move(item));
        ++m_size;
        return true;
    }

    /**
     * @brief Construye un elemento in-place al final si hay espacio disponible.
     * @tparam Args Tipos de los argumentos de construcción.
     * @param args Argumentos reenviados al constructor de T.
     * @return Puntero al elemento construido, o nullptr si está lleno.
     */
    template <typename... Args>
    [[nodiscard]] T* TryEmplaceBack(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
        if (m_size >= N) return nullptr;
        T* ptr = std::construct_at(RawPtr(m_size), std::forward<Args>(args)...);
        ++m_size;
        return ptr;
    }

    /**
     * @brief Elimina y destruye el último elemento del vector.
     * @return true si había al menos un elemento; false si estaba vacío.
     */
    bool PopBack() noexcept {
        if (m_size == 0u) return false;
        --m_size;
        std::destroy_at(Ptr(m_size));
        return true;
    }

    /**
     * @brief Elimina un elemento en O(1) intercambiándolo con el último.
     * @param index Índice del elemento a eliminar.
     * @return true si el índice era válido.
     */
    [[nodiscard]] bool EraseSwap(size_t index) noexcept(std::is_nothrow_move_assignable_v<T>) {
        if (index >= m_size) return false;
        const size_t last = m_size - 1u;
        if (index != last) {
            *Ptr(index) = std::move(*Ptr(last));
        }
        std::destroy_at(Ptr(last));
        --m_size;
        return true;
    }

    /// @brief Destruye todos los elementos y reinicia el tamaño a cero.
    void Clear() noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (size_t i = m_size; i > 0u; --i) {
                std::destroy_at(Ptr(i - 1u));
            }
        }
        m_size = 0u;
    }

    /// @brief Devuelve el número actual de elementos.
    /// @return Cantidad de elementos almacenados.
    [[nodiscard]] size_t Size() const noexcept { return m_size; }
    /// @brief Devuelve la capacidad máxima fija N.
    /// @return Capacidad máxima del vector.
    [[nodiscard]] static constexpr size_t Capacity() noexcept { return N; }
    /// @brief Indica si el vector está vacío.
    /// @return true si Size() es cero.
    [[nodiscard]] bool Empty() const noexcept { return m_size == 0u; }
    /// @brief Indica si el vector alcanzó su capacidad máxima.
    /// @return true si Size() >= N.
    [[nodiscard]] bool Full() const noexcept { return m_size >= N; }

    /// @brief Devuelve un puntero mutable al primer elemento, o nullptr si está vacío.
    /// @return Puntero mutable al búfer interno o nullptr.
    [[nodiscard]] T* Data() noexcept { return (m_size > 0u) ? Ptr(0u) : nullptr; }
    /// @brief Devuelve un puntero constante al primer elemento, o nullptr si está vacío.
    /// @return Puntero constante al búfer interno o nullptr.
    [[nodiscard]] const T* Data() const noexcept { return (m_size > 0u) ? Ptr(0u) : nullptr; }

    /// @brief Devuelve una referencia mutable al primer elemento.
    /// @return Referencia mutable al primer elemento.
    [[nodiscard]] T& Front() noexcept { return *Ptr(0u); }
    /// @brief Devuelve una referencia constante al primer elemento.
    /// @return Referencia constante al primer elemento.
    [[nodiscard]] const T& Front() const noexcept { return *Ptr(0u); }
    /// @brief Devuelve una referencia mutable al último elemento.
    /// @return Referencia mutable al último elemento.
    [[nodiscard]] T& Back() noexcept { return *Ptr(m_size - 1u); }
    /// @brief Devuelve una referencia constante al último elemento.
    /// @return Referencia constante al último elemento.
    [[nodiscard]] const T& Back() const noexcept { return *Ptr(m_size - 1u); }

    /// @brief Acceso indexado mutable.
    /// @param index Índice del elemento.
    /// @return Referencia mutable al elemento en `index`.
    [[nodiscard]] T& operator[](size_t index) noexcept { return *Ptr(index); }
    /// @brief Acceso indexado constante.
    /// @param index Índice del elemento.
    /// @return Referencia constante al elemento en `index`.
    [[nodiscard]] const T& operator[](size_t index) const noexcept { return *Ptr(index); }

    /// @brief Iterador mutable al inicio.
    /// @return Puntero al primer elemento o nullptr.
    [[nodiscard]] T* begin() noexcept { return Data(); }
    /// @brief Iterador constante al inicio.
    /// @return Puntero constante al primer elemento o nullptr.
    [[nodiscard]] const T* begin() const noexcept { return Data(); }
    /// @brief Iterador mutable al final.
    /// @return Puntero al final del rango o nullptr.
    [[nodiscard]] T* end() noexcept { return (m_size > 0u) ? (Ptr(0u) + m_size) : nullptr; }
    /// @brief Iterador constante al final.
    /// @return Puntero constante al final del rango o nullptr.
    [[nodiscard]] const T* end() const noexcept { return (m_size > 0u) ? (Ptr(0u) + m_size) : nullptr; }

    /// @brief Alias STL para PushBack(const T&).
    /// @param item Elemento a copiar al final del vector.
    /// @return true si se insertó; false si el vector estaba lleno.
    bool push_back(const T& item) noexcept(std::is_nothrow_copy_constructible_v<T>) { return PushBack(item); }
    /// @brief Alias STL para PushBack(T&&).
    /// @param item Elemento a mover al final del vector.
    /// @return true si se insertó; false si el vector estaba lleno.
    bool push_back(T&& item) noexcept(std::is_nothrow_move_constructible_v<T>) { return PushBack(std::move(item)); }
    /// @brief Alias STL para PopBack().
    void pop_back() noexcept { (void)PopBack(); }
    /// @brief Alias STL para Size().
    /// @return Cantidad de elementos almacenados.
    [[nodiscard]] size_t size() const noexcept { return Size(); }
    /// @brief Alias STL para Capacity().
    /// @return Capacidad máxima del vector.
    [[nodiscard]] static constexpr size_t capacity() noexcept { return Capacity(); }
    /// @brief Alias STL para Empty().
    /// @return true si está vacío.
    [[nodiscard]] bool empty() const noexcept { return Empty(); }
    /// @brief Alias STL para Clear().
    void clear() noexcept { Clear(); }
    /// @brief Alias STL para Data().
    /// @return Puntero mutable al búfer interno o nullptr.
    [[nodiscard]] T* data() noexcept { return Data(); }
    /// @brief Alias STL para Data() const.
    /// @return Puntero constante al búfer interno o nullptr.
    [[nodiscard]] const T* data() const noexcept { return Data(); }

private:
    [[nodiscard]] T* RawPtr(size_t index) noexcept {
        return reinterpret_cast<T*>(m_storage + index * sizeof(T));
    }
    [[nodiscard]] T* Ptr(size_t index) noexcept {
        return std::launder(reinterpret_cast<T*>(m_storage + index * sizeof(T)));
    }
    [[nodiscard]] const T* Ptr(size_t index) const noexcept {
        return std::launder(reinterpret_cast<const T*>(m_storage + index * sizeof(T)));
    }

    alignas(Alignment) unsigned char m_storage[sizeof(T) * N]{};
    size_t m_size{0u};
};

} // namespace Neleo
