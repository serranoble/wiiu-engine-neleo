#pragma once

/**
 * @file ECSConcurrentScheduler.hpp
 * @ingroup engine_core
 * @brief Planificador concurrente de tareas ECS por fases con detección de conflictos de lectura/escritura.
 */

#include "Core/ECS/ECSWorld.hpp"

#include <array>
#include <atomic>
#include <cstdint>

namespace Neleo {

/** @brief Puntero a función de tarea ejecutable por el planificador concurrente ECS. */
using ECSSystemTaskFn = void (*)(ECSWorld& world, float dt, void* userData);

/**
 * @brief Retorna la máscara de bit única [0..63] para el componente T dentro de ECSConcurrentScheduler.
 * @tparam T Tipo de componente ECS.
 * @return Máscara de 64 bits con el bit correspondiente a T activo, o 0 si excede 63.
 */
template <typename T>
[[nodiscard]] inline uint64_t ECSComponentBit() noexcept {
    const ComponentTypeID id = GetComponentTypeID<T>();
    return (id < 64u) ? (uint64_t(1) << id) : 0ULL;
}

/**
 * @brief Telemetria Zero-Alloc de planificacion y ejecucion concurrente ECS.
 */
struct ECSSchedulerStats {
    uint32_t phaseCount{0u};             ///< Número de fases con al menos una tarea registrada.
    uint32_t totalTasks{0u};             ///< Total de tareas registradas en todas las fases.
    uint32_t lastExecutedTasks{0u};      ///< Tareas ejecutadas en el último ciclo Execute().
    uint32_t lastParallelDispatches{0u}; ///< Despachos paralelos realizados en el último ciclo.
    uint32_t rejectedHazardCount{0u};    ///< Tareas rechazadas por conflicto de datos Read-Write o Write-Write.
};

/**
 * @brief Planificador por fases concurrentes ECS sobre JobSystem SMP.
 *
 * - Agrupa tareas de sistemas en hasta MAX_PHASES fases secuenciales con barrera implicita entre fases.
 * - Valida estaticamente al registrar que ninguna pareja de tareas en la misma fase comparta
 *   conflictos Read-Write o Write-Write (HasDataHazard sobre mascaras de 64 bits de componentes).
 * - Despacha tareas disjuntas a JobSystem (Core 2 / workers) con aislamiento L1D alignas(32)
 *   y ejecucion cooperativa de la tarea 0 en Core 1. Cero alocaciones y cero locks en caliente.
 */
class ECSConcurrentScheduler {
public:
    static constexpr uint32_t MAX_PHASES = 8u;          ///< Número máximo de fases secuenciales soportadas.
    static constexpr uint32_t MAX_TASKS_PER_PHASE = 8u; ///< Número máximo de tareas concurrentes por fase.

    /** @brief Constructor por defecto. */
    ECSConcurrentScheduler() noexcept = default;
    /** @brief Destructor por defecto. */
    ~ECSConcurrentScheduler() noexcept = default;

    ECSConcurrentScheduler(const ECSConcurrentScheduler&) = delete;
    ECSConcurrentScheduler& operator=(const ECSConcurrentScheduler&) = delete;
    ECSConcurrentScheduler(ECSConcurrentScheduler&&) = delete;
    ECSConcurrentScheduler& operator=(ECSConcurrentScheduler&&) = delete;

    /**
     * @brief Evalúa si dos tareas presentan conflictos de datos Read-Write o Write-Write.
     * @param readA Máscara de lectura de la tarea A.
     * @param writeA Máscara de escritura de la tarea A.
     * @param readB Máscara de lectura de la tarea B.
     * @param writeB Máscara de escritura de la tarea B.
     * @return true si existe conflicto de datos; false si son disjuntas.
     */
    [[nodiscard]] static constexpr bool HasDataHazard(uint64_t readA,
                                                      uint64_t writeA,
                                                      uint64_t readB,
                                                      uint64_t writeB) noexcept {
        return ((writeA & (readB | writeB)) != 0ULL) || ((writeB & readA) != 0ULL);
    }

    /** @brief Elimina todas las tareas registradas en todas las fases. */
    void Clear() noexcept;

    /**
     * @brief Registra una tarea en una fase verificando ausencia de conflictos de datos.
     * @param phaseIndex Índice de fase destino [0..MAX_PHASES-1].
     * @param fn Función de tarea a ejecutar.
     * @param readMask Máscara de bits de componentes leídos.
     * @param writeMask Máscara de bits de componentes escritos.
     * @param userData Puntero de contexto opcional pasado a la función.
     * @param name Nombre descriptivo opcional para depuración.
     * @return true si la tarea fue aceptada; false si excede límites o tiene conflicto.
     */
    [[nodiscard]] bool AddTask(uint32_t phaseIndex,
                               ECSSystemTaskFn fn,
                               uint64_t readMask,
                               uint64_t writeMask,
                               void* userData = nullptr,
                               const char* name = nullptr) noexcept;

    /**
     * @brief Ejecuta secuencialmente todas las fases, despachando sus tareas en paralelo.
     * @param world Mundo ECS sobre el que operan las tareas.
     * @param dt Delta de tiempo del frame en segundos.
     */
    void Execute(ECSWorld& world, float dt) noexcept;

    /**
     * @brief Obtiene las estadísticas de planificación y ejecución del último ciclo.
     * @return Estructura ECSSchedulerStats con los contadores actuales.
     */
    [[nodiscard]] ECSSchedulerStats GetStats() const noexcept;

private:
    struct ScheduledTask {
        ECSSystemTaskFn fn{nullptr};
        void* userData{nullptr};
        const char* name{nullptr};
        uint64_t readMask{0ULL};
        uint64_t writeMask{0ULL};
    };

    struct PhaseBucket {
        std::array<ScheduledTask, MAX_TASKS_PER_PHASE> tasks{};
        uint32_t count{0u};
    };

    struct alignas(32) TaskDispatchContext {
        ECSSystemTaskFn fn{nullptr};
        ECSWorld* world{nullptr};
        void* userData{nullptr};
        float dt{0.0f};
    };

    static void TaskJobEntry(void* rawCtx);

    std::array<PhaseBucket, MAX_PHASES> m_phases{};
    alignas(32) std::array<TaskDispatchContext, MAX_TASKS_PER_PHASE> m_dispatchCtx{};
    alignas(32) std::atomic<uint32_t> m_phaseCounter{0u};
    uint32_t m_lastExecutedTasks{0u};
    uint32_t m_lastParallelDispatches{0u};
    uint32_t m_rejectedHazardCount{0u};
};

} // namespace Neleo
