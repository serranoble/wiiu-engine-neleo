#pragma once

/**
 * @file FixedVector.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de FixedVector.
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 6.3] Vector de capacidad fija Zero-Alloc alineado a cache L1D (32 B).
 *
 * Almacena hasta N elementos contiguos en memoria inline sin usar el heap.
 * Soporta tipos triviales y no triviales mediante std::construct_at / std::destroy_at.
 */
template <typename T, size_t N, size_t Alignment = 32>
class FixedVector {
public:
    static_assert(N > 0u, "FixedVector capacity N must be > 0");
    static_assert(Alignment >= alignof(T) && (Alignment & (Alignment - 1u)) == 0u,
                  "FixedVector Alignment must be a power of 2 >= alignof(T)");

    using value_type = T;
    using size_type = size_t;

    constexpr FixedVector() noexcept = default;

    ~FixedVector() noexcept { Clear(); }

    FixedVector(const FixedVector& other) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), *other.Ptr(i));
            ++m_size;
        }
    }

    FixedVector& operator=(const FixedVector& other) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        if (this == &other) return *this;
        Clear();
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), *other.Ptr(i));
            ++m_size;
        }
        return *this;
    }

    FixedVector(FixedVector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        for (size_t i = 0u; i < other.m_size; ++i) {
            std::construct_at(RawPtr(i), std::move(*other.Ptr(i)));
            ++m_size;
        }
        other.Clear();
    }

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

    [[nodiscard]] bool PushBack(const T& item) noexcept(std::is_nothrow_copy_constructible_v<T>) {
        if (m_size >= N) return false;
        std::construct_at(RawPtr(m_size), item);
        ++m_size;
        return true;
    }

    [[nodiscard]] bool PushBack(T&& item) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (m_size >= N) return false;
        std::construct_at(RawPtr(m_size), std::move(item));
        ++m_size;
        return true;
    }

    template <typename... Args>
    [[nodiscard]] T* TryEmplaceBack(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
        if (m_size >= N) return nullptr;
        T* ptr = std::construct_at(RawPtr(m_size), std::forward<Args>(args)...);
        ++m_size;
        return ptr;
    }

    bool PopBack() noexcept {
        if (m_size == 0u) return false;
        --m_size;
        std::destroy_at(Ptr(m_size));
        return true;
    }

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

    void Clear() noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (size_t i = m_size; i > 0u; --i) {
                std::destroy_at(Ptr(i - 1u));
            }
        }
        m_size = 0u;
    }

    [[nodiscard]] size_t Size() const noexcept { return m_size; }
    [[nodiscard]] static constexpr size_t Capacity() noexcept { return N; }
    [[nodiscard]] bool Empty() const noexcept { return m_size == 0u; }
    [[nodiscard]] bool Full() const noexcept { return m_size >= N; }

    [[nodiscard]] T* Data() noexcept { return (m_size > 0u) ? Ptr(0u) : nullptr; }
    [[nodiscard]] const T* Data() const noexcept { return (m_size > 0u) ? Ptr(0u) : nullptr; }

    [[nodiscard]] T& Front() noexcept { return *Ptr(0u); }
    [[nodiscard]] const T& Front() const noexcept { return *Ptr(0u); }
    [[nodiscard]] T& Back() noexcept { return *Ptr(m_size - 1u); }
    [[nodiscard]] const T& Back() const noexcept { return *Ptr(m_size - 1u); }

    [[nodiscard]] T& operator[](size_t index) noexcept { return *Ptr(index); }
    [[nodiscard]] const T& operator[](size_t index) const noexcept { return *Ptr(index); }

    [[nodiscard]] T* begin() noexcept { return Data(); }
    [[nodiscard]] const T* begin() const noexcept { return Data(); }
    [[nodiscard]] T* end() noexcept { return (m_size > 0u) ? (Ptr(0u) + m_size) : nullptr; }
    [[nodiscard]] const T* end() const noexcept { return (m_size > 0u) ? (Ptr(0u) + m_size) : nullptr; }

    // Alias compatibles con STL
    bool push_back(const T& item) noexcept(std::is_nothrow_copy_constructible_v<T>) { return PushBack(item); }
    bool push_back(T&& item) noexcept(std::is_nothrow_move_constructible_v<T>) { return PushBack(std::move(item)); }
    void pop_back() noexcept { (void)PopBack(); }
    [[nodiscard]] size_t size() const noexcept { return Size(); }
    [[nodiscard]] static constexpr size_t capacity() noexcept { return Capacity(); }
    [[nodiscard]] bool empty() const noexcept { return Empty(); }
    void clear() noexcept { Clear(); }
    [[nodiscard]] T* data() noexcept { return Data(); }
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
