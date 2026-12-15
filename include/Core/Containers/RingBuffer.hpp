#pragma once

/**
 * @file RingBuffer.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de RingBuffer.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 6.3] Cola circular FIFO Zero-Alloc alineada a cache L1D (32 B).
 *
 * Opera en O(1) sin asignaciones en heap; cuando N es potencia de 2 utiliza mascara bit a bit.
 */
template <typename T, size_t N, size_t Alignment = 32>
class RingBuffer {
public:
    static_assert(N > 0u, "RingBuffer capacity N must be > 0");
    static_assert(Alignment >= alignof(T) && (Alignment & (Alignment - 1u)) == 0u,
                  "RingBuffer Alignment must be a power of 2 >= alignof(T)");

    using value_type = T;
    using size_type = size_t;

    constexpr RingBuffer() noexcept = default;

    [[nodiscard]] bool Push(const T& item) noexcept {
        if (m_count >= N) return false;
        m_data[m_tail] = item;
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
        return true;
    }

    [[nodiscard]] bool Push(T&& item) noexcept {
        if (m_count >= N) return false;
        m_data[m_tail] = std::move(item);
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
        return true;
    }

    void PushOverwrite(const T& item) noexcept {
        if (m_count >= N) {
            m_head = AdvanceIndex(m_head);
            --m_count;
        }
        m_data[m_tail] = item;
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
    }

    void PushOverwrite(T&& item) noexcept {
        if (m_count >= N) {
            m_head = AdvanceIndex(m_head);
            --m_count;
        }
        m_data[m_tail] = std::move(item);
        m_tail = AdvanceIndex(m_tail);
        ++m_count;
    }

    [[nodiscard]] bool Pop(T& outItem) noexcept {
        if (m_count == 0u) return false;
        outItem = std::move(m_data[m_head]);
        m_head = AdvanceIndex(m_head);
        --m_count;
        return true;
    }

    [[nodiscard]] T* PeekFront() noexcept {
        return (m_count > 0u) ? &m_data[m_head] : nullptr;
    }

    [[nodiscard]] const T* PeekFront() const noexcept {
        return (m_count > 0u) ? &m_data[m_head] : nullptr;
    }

    [[nodiscard]] T* PeekAt(size_t logicalIndex) noexcept {
        if (logicalIndex >= m_count) return nullptr;
        return &m_data[OffsetIndex(logicalIndex)];
    }

    [[nodiscard]] const T* PeekAt(size_t logicalIndex) const noexcept {
        if (logicalIndex >= m_count) return nullptr;
        return &m_data[OffsetIndex(logicalIndex)];
    }

    void Clear() noexcept {
        m_head = 0u;
        m_tail = 0u;
        m_count = 0u;
    }

    [[nodiscard]] size_t Size() const noexcept { return m_count; }
    [[nodiscard]] static constexpr size_t Capacity() noexcept { return N; }
    [[nodiscard]] bool Empty() const noexcept { return m_count == 0u; }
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
