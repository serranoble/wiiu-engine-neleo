#pragma once

/**
 * @file FlatHashMap.hpp
 * @ingroup engine_core
 * @brief Tabla hash plana de capacidad fija con direccionamiento abierto y sin heap.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <type_traits>

namespace Neleo {

/**
 * @brief Hash por defecto determinista para claves enteras y std::string_view en FlatHashMap.
 */
template <typename K>
struct DefaultFlatHash {
    /**
     * @brief Calcula el hash de la clave proporcionada.
     * @param key Clave de entrada.
     * @return Valor hash de tamaño size_t.
     */
    [[nodiscard]] size_t operator()(const K& key) const noexcept {
        if constexpr (std::is_integral_v<K>) {
            uint64_t x = static_cast<uint64_t>(key);
            x ^= x >> 30;
            x *= 0xbf58476d1ce4e5b9ULL;
            x ^= x >> 27;
            x *= 0x94d049bb133111ebULL;
            x ^= x >> 31;
            return static_cast<size_t>(x);
        } else if constexpr (std::is_convertible_v<K, std::string_view>) {
            const std::string_view sv(key);
            uint32_t h = 2166136261u;
            for (const char ch : sv) {
                h ^= static_cast<uint8_t>(ch);
                h *= 16777619u;
            }
            return static_cast<size_t>(h);
        } else {
            return std::hash<K>{}(key);
        }
    }
};

/**
 * @brief Tabla Hash abierta (open-addressing, linear probing) sin asignaciones dinámicas.
 *
 * Almacenamiento contiguo alineado a 32 bytes (L1D Espresso), capacidad fija potencia de 2
 * y borrado mediante marcadores Tombstone para preservar cadenas de sondeo.
 *
 * @tparam K Tipo de clave.
 * @tparam V Tipo de valor asociado.
 * @tparam N Capacidad fija (potencia de 2 >= 4).
 * @tparam Hash Functor de hashing.
 * @tparam Alignment Alineación en bytes del arreglo de ranuras.
 */
template <typename K,
          typename V,
          size_t N,
          typename Hash = DefaultFlatHash<K>,
          size_t Alignment = 32>
class FlatHashMap {
public:
    static_assert(N >= 4u && (N & (N - 1u)) == 0u,
                  "FlatHashMap capacity N must be a power of 2 >= 4");
    static_assert((Alignment & (Alignment - 1u)) == 0u && Alignment >= 8u &&
                  Alignment >= alignof(K) && Alignment >= alignof(V),
                  "FlatHashMap Alignment must be a power of 2 >= max(8, alignof(K), alignof(V))");

    /// @brief Construye una tabla hash vacía.
    FlatHashMap() noexcept = default;

    /**
     * @brief Inserta o actualiza un par clave-valor.
     * @param key Clave a insertar o actualizar.
     * @param value Valor asociado.
     * @return true si se insertó o actualizó; false si la tabla está llena.
     */
    [[nodiscard]] bool Insert(const K& key, const V& value) noexcept {
        const size_t start = Hash{}(key) & MASK;
        size_t firstTombstone = N;

        for (size_t step = 0u; step < N; ++step) {
            const size_t idx = (start + step) & MASK;
            Slot& slot = m_slots[idx];

            if (slot.state == SlotState::Empty) {
                const size_t target = (firstTombstone < N) ? firstTombstone : idx;
                Slot& dst = m_slots[target];
                if (dst.state == SlotState::Tombstone && m_tombstones > 0u) {
                    --m_tombstones;
                }
                dst.key = key;
                dst.value = value;
                dst.state = SlotState::Occupied;
                ++m_size;
                return true;
            }

            if (slot.state == SlotState::Tombstone) {
                if (firstTombstone == N) {
                    firstTombstone = idx;
                }
                continue;
            }

            if (slot.key == key) {
                slot.value = value;
                return true;
            }
        }

        if (firstTombstone < N) {
            Slot& dst = m_slots[firstTombstone];
            if (m_tombstones > 0u) {
                --m_tombstones;
            }
            dst.key = key;
            dst.value = value;
            dst.state = SlotState::Occupied;
            ++m_size;
            return true;
        }
        return false;
    }

    /**
     * @brief Busca una clave y devuelve un puntero mutable a su valor.
     * @param key Clave a buscar.
     * @return Puntero al valor si existe, o nullptr.
     */
    [[nodiscard]] V* Find(const K& key) noexcept {
        const size_t idx = FindSlotIndex(key);
        return (idx < N) ? &m_slots[idx].value : nullptr;
    }

    /**
     * @brief Busca una clave y devuelve un puntero constante a su valor.
     * @param key Clave a buscar.
     * @return Puntero constante al valor si existe, o nullptr.
     */
    [[nodiscard]] const V* Find(const K& key) const noexcept {
        const size_t idx = FindSlotIndex(key);
        return (idx < N) ? &m_slots[idx].value : nullptr;
    }

    /**
     * @brief Indica si una clave está presente en la tabla.
     * @param key Clave a consultar.
     * @return true si la clave existe.
     */
    [[nodiscard]] bool Contains(const K& key) const noexcept {
        return FindSlotIndex(key) < N;
    }

    /**
     * @brief Elimina una clave marcando su ranura como Tombstone.
     * @param key Clave a eliminar.
     * @return true si la clave existía y fue eliminada.
     */
    bool Erase(const K& key) noexcept {
        const size_t idx = FindSlotIndex(key);
        if (idx >= N) return false;
        m_slots[idx].key = K{};
        m_slots[idx].value = V{};
        m_slots[idx].state = SlotState::Tombstone;
        --m_size;
        ++m_tombstones;
        return true;
    }

    /// @brief Vacía todas las ranuras y reinicia los contadores.
    void Clear() noexcept {
        for (auto& slot : m_slots) {
            slot.key = K{};
            slot.value = V{};
            slot.state = SlotState::Empty;
        }
        m_size = 0u;
        m_tombstones = 0u;
    }

    /// @brief Devuelve el número de entradas activas.
    /// @return Cantidad de elementos almacenados.
    [[nodiscard]] size_t Size() const noexcept { return m_size; }
    /// @brief Devuelve el número actual de marcadores Tombstone.
    /// @return Cantidad de ranuras marcadas como borradas.
    [[nodiscard]] size_t TombstoneCount() const noexcept { return m_tombstones; }
    /// @brief Devuelve la capacidad fija N de la tabla.
    /// @return Capacidad máxima de entradas.
    [[nodiscard]] static constexpr size_t Capacity() noexcept { return N; }
    /// @brief Indica si la tabla no contiene entradas activas.
    /// @return true si Size() es cero.
    [[nodiscard]] bool Empty() const noexcept { return m_size == 0u; }
    /// @brief Indica si la tabla alcanzó su capacidad máxima.
    /// @return true si Size() >= N.
    [[nodiscard]] bool Full() const noexcept { return m_size >= N; }

private:
    static constexpr size_t MASK = N - 1u;

    enum class SlotState : uint8_t {
        Empty = 0,
        Occupied = 1,
        Tombstone = 2
    };

    struct Slot {
        K key{};
        V value{};
        SlotState state{SlotState::Empty};
    };

    [[nodiscard]] size_t FindSlotIndex(const K& key) const noexcept {
        const size_t start = Hash{}(key) & MASK;
        for (size_t step = 0u; step < N; ++step) {
            const size_t idx = (start + step) & MASK;
            const Slot& slot = m_slots[idx];
            if (slot.state == SlotState::Empty) {
                return N;
            }
            if (slot.state == SlotState::Occupied && slot.key == key) {
                return idx;
            }
        }
        return N;
    }

    alignas(Alignment) std::array<Slot, N> m_slots{};
    size_t m_size{0u};
    size_t m_tombstones{0u};
};

} // namespace Neleo
