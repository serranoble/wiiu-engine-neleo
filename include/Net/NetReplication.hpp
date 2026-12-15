#pragma once

/**
 * @file NetReplication.hpp
 * @ingroup engine_net
 * @brief Declaraciones públicas de NetReplication.
 */

#include "Graphics/Math3D.hpp"
#include "Net/NetBitStream.hpp"
#include "Net/NetTypes.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 20.4] Instantánea compacta de transformación para replicación de red.
 */
struct NetTransformSnapshot {
    uint32_t netId{0};
    uint16_t tick{0};
    double timestampSec{0.0};
    Point3D position{0.0f, 0.0f, 0.0f};
    Quaternion rotation{0.0f, 0.0f, 0.0f, 1.0f};
    Point3D velocity{0.0f, 0.0f, 0.0f};
};

bool SerializeSnapshot(NetBitWriter& writer, const NetTransformSnapshot& snap) noexcept;
bool DeserializeSnapshot(NetBitReader& reader, NetTransformSnapshot& outSnap) noexcept;

/**
 * @brief [Jason Gregory Cap. 20.3] Límites y presupuesto binario del snapshot compacto (24 bytes).
 */
struct NetSnapshotQuantization {
    static constexpr size_t COMPACT_WIRE_BYTES = 24u;
    static constexpr float POSITION_MIN = -512.0f;
    static constexpr float POSITION_MAX = 512.0f;
    static constexpr float VELOCITY_MIN = -64.0f;
    static constexpr float VELOCITY_MAX = 64.0f;
};

bool SerializeSnapshotCompact(NetBitWriter& writer, const NetTransformSnapshot& snap) noexcept;
bool DeserializeSnapshotCompact(NetBitReader& reader, NetTransformSnapshot& outSnap) noexcept;

/**
 * @brief [Jason Gregory Cap. 20.4] Interpolador determinista de snapshots para entidades remotas.
 * Almacena hasta 16 instantáneas ordenadas en un arreglo contiguo (0 alocaciones en heap),
 * interpolando posición (LERP) y orientación (SLERP) con extrapolación acotada anti-jitter.
 */
class SnapshotInterpolator {
public:
    static constexpr size_t MAX_SNAPSHOTS = 16u;
    static constexpr double MAX_EXTRAPOLATION_SEC = 0.15; // Tope 150 ms ante pérdida puntual

    SnapshotInterpolator() noexcept = default;

    void Reset() noexcept;
    void PushSnapshot(const NetTransformSnapshot& snap) noexcept;

    /**
     * @brief Muestrea la pose interpolada para un tiempo de render dado (habitualmente now - 0.10s).
     */
    [[nodiscard]] bool Sample(double renderTimeSec, NetTransformSnapshot& outPose) const noexcept;

    [[nodiscard]] size_t GetCount() const noexcept { return m_count; }
    [[nodiscard]] const NetTransformSnapshot* GetLatest() const noexcept {
        return (m_count > 0) ? &m_snapshots[m_count - 1] : nullptr;
    }

private:
    std::array<NetTransformSnapshot, MAX_SNAPSHOTS> m_snapshots{};
    size_t m_count{0};
};

/**
 * @brief [Jason Gregory Cap. 20.4] Entrada de jugador muestreada por tick de simulación.
 */
struct NetInputCommand {
    uint16_t tick{0};
    float moveX{0.0f};
    float moveZ{0.0f};
    uint16_t buttons{0};
    float dtSec{0.0f};
};

/**
 * @brief Estado cinemático mínimo sujeto a predicción del cliente y reconciliación autoritativa.
 */
struct NetPredictedState {
    Point3D position{0.0f, 0.0f, 0.0f};
    Point3D velocity{0.0f, 0.0f, 0.0f};
};

using PredictionStepFn = void(*)(NetPredictedState& state, const NetInputCommand& input, void* userData) noexcept;

struct NetReconcileResult {
    bool corrected{false};
    uint32_t replayedCount{0};
    uint32_t discardedCount{0};
    float positionError{0.0f};
};

/**
 * @brief [Jason Gregory Cap. 20.4] Buffer circular de predicción en cliente y reconciliación determinista.
 * Mantiene hasta Capacity entradas en stack (0 alocaciones en heap).
 */
template <size_t Capacity = 64u>
class ClientPredictionBuffer {
    static_assert(Capacity > 0u && (Capacity & (Capacity - 1u)) == 0u,
                  "ClientPredictionBuffer Capacity must be a power of two");

public:
    struct Entry {
        NetInputCommand input{};
        NetPredictedState predicted{};
    };

    ClientPredictionBuffer() noexcept = default;

    void Reset() noexcept {
        m_head = 0u;
        m_count = 0u;
    }

    bool Record(const NetInputCommand& input, const NetPredictedState& stateAfter) noexcept {
        if (!std::isfinite(input.dtSec)) {
            return false;
        }
        if (m_count > 0u) {
            const uint16_t newestTick = GetNewest()->input.tick;
            if (!SequenceGreaterThan(input.tick, newestTick)) {
                return false;
            }
        }
        if (m_count == Capacity) {
            m_head = (m_head + 1u) & (Capacity - 1u);
            --m_count;
        }
        const size_t insertIdx = (m_head + m_count) & (Capacity - 1u);
        m_entries[insertIdx] = Entry{input, stateAfter};
        ++m_count;
        return true;
    }

    NetReconcileResult ReconcileWithAuthority(uint16_t authTick,
                                              const NetPredictedState& authState,
                                              PredictionStepFn step,
                                              void* userData,
                                              NetPredictedState& inOutCurrent,
                                              float errorEpsilon = 0.01f) noexcept {
        NetReconcileResult result{};
        if (!step || !IsFiniteState(authState)) {
            return result;
        }

        while (m_count > 0u &&
               m_entries[m_head].input.tick != authTick &&
               SequenceGreaterThan(authTick, m_entries[m_head].input.tick)) {
            m_head = (m_head + 1u) & (Capacity - 1u);
            --m_count;
            ++result.discardedCount;
        }

        if (m_count > 0u) {
            if (m_entries[m_head].input.tick != authTick) {
                // authTick es anterior al tick más antiguo pendiente (paquete UDP duplicado/tardío o desalojado)
                return result;
            }
            const float err = ComputeDistance(m_entries[m_head].predicted.position, authState.position);
            m_head = (m_head + 1u) & (Capacity - 1u);
            --m_count;
            ++result.discardedCount;
            result.positionError = err;

            if (std::isfinite(err) && err <= errorEpsilon) {
                result.corrected = false;
                return result;
            }
        } else {
            result.positionError = ComputeDistance(inOutCurrent.position, authState.position);
        }

        NetPredictedState simState = authState;
        for (size_t i = 0u; i < m_count; ++i) {
            Entry& entry = m_entries[(m_head + i) & (Capacity - 1u)];
            step(simState, entry.input, userData);
            entry.predicted = simState;
            ++result.replayedCount;
        }
        inOutCurrent = simState;
        result.corrected = true;
        return result;
    }

    [[nodiscard]] size_t GetCount() const noexcept { return m_count; }

    [[nodiscard]] const Entry* GetOldest() const noexcept {
        return (m_count > 0u) ? &m_entries[m_head] : nullptr;
    }

    [[nodiscard]] const Entry* GetNewest() const noexcept {
        return (m_count > 0u) ? &m_entries[(m_head + m_count - 1u) & (Capacity - 1u)] : nullptr;
    }

private:
    [[nodiscard]] static bool IsFiniteState(const NetPredictedState& state) noexcept {
        return std::isfinite(state.position.x) && std::isfinite(state.position.y) && std::isfinite(state.position.z) &&
               std::isfinite(state.velocity.x) && std::isfinite(state.velocity.y) && std::isfinite(state.velocity.z);
    }

    [[nodiscard]] static float ComputeDistance(const Point3D& a, const Point3D& b) noexcept {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        const float dz = a.z - b.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    std::array<Entry, Capacity> m_entries{};
    size_t m_head{0u};
    size_t m_count{0u};
};

} // namespace Neleo
