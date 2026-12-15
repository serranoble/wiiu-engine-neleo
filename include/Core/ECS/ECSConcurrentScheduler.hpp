#pragma once

/**
 * @file ECSConcurrentScheduler.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de ECSConcurrentScheduler.
 */

#include "Core/ECS/ECSWorld.hpp"

#include <array>
#include <atomic>
#include <cstdint>

namespace Neleo {

using ECSSystemTaskFn = void (*)(ECSWorld& world, float dt, void* userData);

/**
 * @brief Retorna la mascara de bit unica [0..63] para el componente T dentro de ECSConcurrentScheduler.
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
    uint32_t phaseCount{0u};
    uint32_t totalTasks{0u};
    uint32_t lastExecutedTasks{0u};
    uint32_t lastParallelDispatches{0u};
    uint32_t rejectedHazardCount{0u};
};

/**
 * @brief [GEA 4a Ed. Cap. 17.7] Planificador por Fases Concurrentes ECS sobre JobSystem SMP.
 *
 * - Agrupa tareas de sistemas en hasta MAX_PHASES fases secuenciales con barrera implicita entre fases.
 * - Valida estaticamente al registrar que ninguna pareja de tareas en la misma fase comparta
 *   conflictos Read-Write o Write-Write (HasDataHazard sobre mascaras de 64 bits de componentes).
 * - Despacha tareas disjuntas a JobSystem (Core 2 / workers) con aislamiento L1D alignas(32)
 *   y ejecucion cooperativa de la tarea 0 en Core 1. Cero alocaciones y cero locks en caliente.
 */
class ECSConcurrentScheduler {
public:
    static constexpr uint32_t MAX_PHASES = 8u;
    static constexpr uint32_t MAX_TASKS_PER_PHASE = 8u;

    ECSConcurrentScheduler() noexcept = default;
    ~ECSConcurrentScheduler() noexcept = default;

    ECSConcurrentScheduler(const ECSConcurrentScheduler&) = delete;
    ECSConcurrentScheduler& operator=(const ECSConcurrentScheduler&) = delete;
    ECSConcurrentScheduler(ECSConcurrentScheduler&&) = delete;
    ECSConcurrentScheduler& operator=(ECSConcurrentScheduler&&) = delete;

    [[nodiscard]] static constexpr bool HasDataHazard(uint64_t readA,
                                                      uint64_t writeA,
                                                      uint64_t readB,
                                                      uint64_t writeB) noexcept {
        return ((writeA & (readB | writeB)) != 0ULL) || ((writeB & readA) != 0ULL);
    }

    void Clear() noexcept;

    [[nodiscard]] bool AddTask(uint32_t phaseIndex,
                               ECSSystemTaskFn fn,
                               uint64_t readMask,
                               uint64_t writeMask,
                               void* userData = nullptr,
                               const char* name = nullptr) noexcept;

    void Execute(ECSWorld& world, float dt) noexcept;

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
