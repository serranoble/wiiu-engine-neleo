#include "Core/ECS/ECSConcurrentScheduler.hpp"
#include "Core/JobSystem.hpp"

#include <cmath>

namespace Neleo {

void ECSConcurrentScheduler::TaskJobEntry(void* rawCtx) {
    auto* ctx = static_cast<TaskDispatchContext*>(rawCtx);
    if (!ctx || !ctx->fn || !ctx->world) return;
    ctx->fn(*ctx->world, ctx->dt, ctx->userData);
}

void ECSConcurrentScheduler::Clear() noexcept {
    for (auto& phase : m_phases) {
        for (auto& t : phase.tasks) {
            t = ScheduledTask{};
        }
        phase.count = 0u;
    }
    m_lastExecutedTasks = 0u;
    m_lastParallelDispatches = 0u;
    m_rejectedHazardCount = 0u;
}

bool ECSConcurrentScheduler::AddTask(uint32_t phaseIndex,
                                     ECSSystemTaskFn fn,
                                     uint64_t readMask,
                                     uint64_t writeMask,
                                     void* userData,
                                     const char* name) noexcept {
    if (!fn || phaseIndex >= MAX_PHASES) return false;

    PhaseBucket& phase = m_phases[phaseIndex];
    if (phase.count >= MAX_TASKS_PER_PHASE) return false;

    for (uint32_t i = 0u; i < phase.count; ++i) {
        const ScheduledTask& existing = phase.tasks[i];
        if (HasDataHazard(existing.readMask, existing.writeMask, readMask, writeMask)) {
            ++m_rejectedHazardCount;
            return false;
        }
    }

    ScheduledTask& dst = phase.tasks[phase.count++];
    dst.fn = fn;
    dst.userData = userData;
    dst.name = name ? name : "ECSTask";
    dst.readMask = readMask;
    dst.writeMask = writeMask;
    return true;
}

void ECSConcurrentScheduler::Execute(ECSWorld& world, float dt) noexcept {
    if (!std::isfinite(dt) || dt < 0.0f) return;

    uint32_t executedTotal = 0u;
    uint32_t parallelTotal = 0u;
    const bool useSMP = JobSystem::Instance().IsInitialized();

    for (uint32_t p = 0u; p < MAX_PHASES; ++p) {
        PhaseBucket& phase = m_phases[p];
        if (phase.count == 0u) continue;

        if (!useSMP || phase.count == 1u) {
            for (uint32_t i = 0u; i < phase.count; ++i) {
                const ScheduledTask& t = phase.tasks[i];
                if (t.fn) {
                    t.fn(world, dt, t.userData);
                    ++executedTotal;
                }
            }
            continue;
        }

        m_phaseCounter.store(0u, std::memory_order_release);
        JobDeclaration jobs[MAX_TASKS_PER_PHASE]{};
        uint32_t remoteCount = 0u;

        for (uint32_t i = 1u; i < phase.count; ++i) {
            const ScheduledTask& t = phase.tasks[i];
            if (!t.fn) continue;
            TaskDispatchContext& ctx = m_dispatchCtx[i];
            ctx.fn = t.fn;
            ctx.world = &world;
            ctx.userData = t.userData;
            ctx.dt = dt;

            jobs[remoteCount].task = &TaskJobEntry;
            jobs[remoteCount].param = &ctx;
            jobs[remoteCount].counter = &m_phaseCounter;
            ++remoteCount;
        }

        if (remoteCount > 0u) {
            JobSystem::Instance().DispatchBatch(jobs, remoteCount, &m_phaseCounter);
            parallelTotal += remoteCount;
            executedTotal += remoteCount;
        }

        // Ejecucion cooperativa de la tarea 0 en Core 1 mientras Core 2 / workers procesan 1..N-1
        if (phase.tasks[0].fn) {
            phase.tasks[0].fn(world, dt, phase.tasks[0].userData);
            ++executedTotal;
        }

        if (remoteCount > 0u) {
            JobSystem::Instance().Wait(&m_phaseCounter);
        }
    }

    m_lastExecutedTasks = executedTotal;
    m_lastParallelDispatches = parallelTotal;
}

ECSSchedulerStats ECSConcurrentScheduler::GetStats() const noexcept {
    ECSSchedulerStats stats{};
    stats.lastExecutedTasks = m_lastExecutedTasks;
    stats.lastParallelDispatches = m_lastParallelDispatches;
    stats.rejectedHazardCount = m_rejectedHazardCount;
    for (uint32_t p = 0u; p < MAX_PHASES; ++p) {
        if (m_phases[p].count > 0u) {
            ++stats.phaseCount;
            stats.totalTasks += m_phases[p].count;
        }
    }
    return stats;
}

} // namespace Neleo
