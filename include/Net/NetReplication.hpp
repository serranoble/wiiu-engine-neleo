#pragma once

/**
 * @file NetReplication.hpp
 * @ingroup engine_net
 * @brief Serialización compacta de instantáneas de transformación y predicción de red.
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
    uint32_t netId{0};                    ///< Identificador único de la entidad replicada.
    uint16_t tick{0};                     ///< Tick de simulación asociado a la instantánea.
    double timestampSec{0.0};             ///< Marca de tiempo en segundos.
    Point3D position{0.0f, 0.0f, 0.0f};   ///< Posición en mundo 3D.
    Quaternion rotation{0.0f, 0.0f, 0.0f, 1.0f}; ///< Orientación unitaria en mundo 3D.
    Point3D velocity{0.0f, 0.0f, 0.0f};   ///< Velocidad lineal en m/s.
};

/**
 * @brief Serializa una instantánea completa de transformación en el escritor binario.
 * @param writer Escritor binario de destino.
 * @param snap Instantánea a serializar.
 * @return true si se serializó sin desbordamiento.
 */
bool SerializeSnapshot(NetBitWriter& writer, const NetTransformSnapshot& snap) noexcept;

/**
 * @brief Deserializa una instantánea completa de transformación desde el lector binario.
 * @param reader Lector binario de origen.
 * @param outSnap Instantánea de salida.
 * @return true si se deserializó correctamente.
 */
bool DeserializeSnapshot(NetBitReader& reader, NetTransformSnapshot& outSnap) noexcept;

/**
 * @brief Límites y presupuesto binario del snapshot compacto (24 bytes).
 */
struct NetSnapshotQuantization {
    static constexpr size_t COMPACT_WIRE_BYTES = 24u; ///< Tamaño exacto en cable del snapshot compacto.
    static constexpr float POSITION_MIN = -512.0f;    ///< Límite inferior de cuantización para posición.
    static constexpr float POSITION_MAX = 512.0f;     ///< Límite superior de cuantización para posición.
    static constexpr float VELOCITY_MIN = -64.0f;     ///< Límite inferior de cuantización para velocidad.
    static constexpr float VELOCITY_MAX = 64.0f;      ///< Límite superior de cuantización para velocidad.
};

/**
 * @brief Serializa una instantánea de transformación cuantizada en 24 bytes.
 * @param writer Escritor binario de destino.
 * @param snap Instantánea a serializar.
 * @return true si se serializó sin desbordamiento.
 */
bool SerializeSnapshotCompact(NetBitWriter& writer, const NetTransformSnapshot& snap) noexcept;

/**
 * @brief Deserializa una instantánea de transformación cuantizada desde 24 bytes.
 * @param reader Lector binario de origen.
 * @param outSnap Instantánea reconstruida.
 * @return true si se deserializó correctamente.
 */
bool DeserializeSnapshotCompact(NetBitReader& reader, NetTransformSnapshot& outSnap) noexcept;

/**
 * @brief [Jason Gregory Cap. 20.4] Interpolador determinista de snapshots para entidades remotas.
 * Almacena hasta 16 instantáneas ordenadas en un arreglo contiguo (0 alocaciones en heap),
 * interpolando posición (LERP) y orientación (SLERP) con extrapolación acotada anti-jitter.
 */
class SnapshotInterpolator {
public:
    static constexpr size_t MAX_SNAPSHOTS = 16u;          ///< Capacidad máxima del búfer de instantáneas.
    static constexpr double MAX_EXTRAPOLATION_SEC = 0.15; ///< Tope de extrapolación en segundos ante pérdida puntual.

    /** @brief Constructor por defecto. */
    SnapshotInterpolator() noexcept = default;

    /** @brief Vacía todas las instantáneas almacenadas. */
    void Reset() noexcept;

    /**
     * @brief Inserta una nueva instantánea ordenada cronológicamente.
     * @param snap Instantánea recibida de la red.
     */
    void PushSnapshot(const NetTransformSnapshot& snap) noexcept;

    /**
     * @brief Muestrea la pose interpolada para un tiempo de render dado (habitualmente now - 0.10s).
     * @param renderTimeSec Tiempo objetivo de renderizado en segundos.
     * @param outPose Pose interpolada o extrapolada resultante.
     * @return true si hay datos suficientes para muestrear.
     */
    [[nodiscard]] bool Sample(double renderTimeSec, NetTransformSnapshot& outPose) const noexcept;

    /** @brief Obtiene la cantidad de instantáneas almacenadas actualmente. @return Número de instantáneas en el búfer. */
    [[nodiscard]] size_t GetCount() const noexcept { return m_count; }

    /** @brief Obtiene un puntero a la instantánea más reciente, o nullptr si está vacío. @return Puntero constante a la última instantánea o nullptr. */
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
    uint16_t tick{0};   ///< Número de tick de simulación.
    float moveX{0.0f};  ///< Eje de movimiento horizontal.
    float moveZ{0.0f};  ///< Eje de movimiento longitudinal.
    uint16_t buttons{0}; ///< Máscara de botones pulsados.
    float dtSec{0.0f};  ///< Paso de tiempo del tick en segundos.
};

/**
 * @brief Estado cinemático mínimo sujeto a predicción del cliente y reconciliación autoritativa.
 */
struct NetPredictedState {
    Point3D position{0.0f, 0.0f, 0.0f}; ///< Posición predicha en mundo 3D.
    Point3D velocity{0.0f, 0.0f, 0.0f}; ///< Velocidad lineal predicha en m/s.
};

/** @brief Función de paso determinista usada para simular y re-simular entradas en predicción. */
using PredictionStepFn = void(*)(NetPredictedState& state, const NetInputCommand& input, void* userData) noexcept;

/**
 * @brief Resultado de una operación de reconciliación con el estado autoritativo del servidor.
 */
struct NetReconcileResult {
    bool corrected{false};       ///< true si se aplicó una corrección al estado predicho.
    uint32_t replayedCount{0};   ///< Cantidad de entradas re-simuladas tras la corrección.
    uint32_t discardedCount{0};  ///< Cantidad de entradas confirmadas y descartadas.
    float positionError{0.0f};   ///< Distancia de error detectada respecto al servidor.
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
    /** @brief Entrada almacenada en el búfer circular de predicción. */
    struct Entry {
        NetInputCommand input{};     ///< Comando de entrada del tick.
        NetPredictedState predicted{}; ///< Estado cinemático resultante tras simular `input`.
    };

    /** @brief Constructor por defecto. */
    ClientPredictionBuffer() noexcept = default;

    /** @brief Reinicia el búfer circular descartando todas las entradas pendientes. */
    void Reset() noexcept {
        m_head = 0u;
        m_count = 0u;
    }

    /**
     * @brief Registra una entrada simulada y su estado predicho resultante.
     * @param input Comando de entrada del tick.
     * @param stateAfter Estado cinemático predicho tras aplicar `input`.
     * @return true si la entrada se registró (tick estrictamente mayor al más reciente y `dtSec` finito).
     */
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

    /**
     * @brief Reconcilia el historial de predicción contra el estado autoritativo recibido del servidor.
     * @param authTick Tick autoritativo confirmado por el servidor.
     * @param authState Estado cinemático autoritativo para `authTick`.
     * @param step Función determinista de simulación para re-ejecutar entradas pendientes.
     * @param userData Puntero opaco pasado a `step`.
     * @param inOutCurrent Estado actual del cliente que se actualiza si hay corrección.
     * @param errorEpsilon Tolerancia de error de posición antes de corregir.
     * @return Estructura NetReconcileResult con métricas de la reconciliación.
     */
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

    /** @brief Obtiene el número de entradas pendientes en el búfer. @return Cantidad de entradas almacenadas. */
    [[nodiscard]] size_t GetCount() const noexcept { return m_count; }

    /** @brief Obtiene un puntero a la entrada más antigua pendiente, o nullptr si está vacío. @return Puntero constante a la entrada más antigua o nullptr. */
    [[nodiscard]] const Entry* GetOldest() const noexcept {
        return (m_count > 0u) ? &m_entries[m_head] : nullptr;
    }

    /** @brief Obtiene un puntero a la entrada más reciente registrada, o nullptr si está vacío. @return Puntero constante a la entrada más reciente o nullptr. */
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
