#pragma once

/**
 * @file RenderGraph.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de RenderGraph.
 */

#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Platform/PlatformClock.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief [OPT-465] Nodo declarativo de pase en el RenderGraph (Frostbite GDC 2017 / RTR4 Cap. 20).
 * Usa puntero a funcion plano + void* userData (Zero-Alloc, 0 std::function, 0 heap).
 */
struct RenderPassNode {
    using ExecuteFn = void (*)(void* userData);

    const char* name{nullptr};
    ProfileZone profileZone{ProfileZone::Render3D};
    ExecuteFn executeFn{nullptr};
    void* userData{nullptr};
    bool enabled{true};
};

/**
 * @brief [OPT-465] Render Graph / Frame Graph declarativo ligero y Zero-Alloc.
 * Orquesta secuencias multi-pass (ShadowPass, RTT Planar, HDR Scene, PostFX)
 * con perfilado automatico por zona en EngineProfiler.
 */
template <uint32_t MaxPasses = 16u>
class BasicRenderGraph {
    static_assert(MaxPasses > 0u, "BasicRenderGraph requiere MaxPasses > 0");
public:
    static constexpr uint32_t MAX_PASSES = MaxPasses;
    using GpuPassHookFn = void (*)(uint32_t passIdx, const char* name, void* userData);

    void Reset() noexcept {
        m_passCount = 0u;
        m_executedCount = 0u;
    }

    void SetGpuProfilerHooks(GpuPassHookFn beginFn, GpuPassHookFn endFn, void* userData = nullptr) noexcept {
        m_gpuBeginFn = beginFn;
        m_gpuEndFn = endFn;
        m_gpuHookUserData = userData;
    }

    [[nodiscard]] bool AddPass(const char* name,
                               ProfileZone zone,
                               RenderPassNode::ExecuteFn fn,
                               void* userData = nullptr,
                               bool enabled = true) noexcept {
        if (m_passCount >= MAX_PASSES || !fn) {
            return false;
        }
        RenderPassNode& node = m_passes[m_passCount++];
        node.name = name;
        node.profileZone = zone;
        node.executeFn = fn;
        node.userData = userData;
        node.enabled = enabled;
        return true;
    }

    void Execute() noexcept {
        m_executedCount = 0u;
        auto& profiler = EngineProfiler::Instance();
        for (uint32_t i = 0u; i < m_passCount; ++i) {
            const RenderPassNode& node = m_passes[i];
            if (!node.enabled || !node.executeFn) {
                continue;
            }
            const uint64_t startTicks = PlatformClock::GetPerformanceCounter();
            if (m_gpuBeginFn) {
                m_gpuBeginFn(m_executedCount, node.name, m_gpuHookUserData);
            }
            node.executeFn(node.userData);
            if (m_gpuEndFn) {
                m_gpuEndFn(m_executedCount, node.name, m_gpuHookUserData);
            }
            const uint64_t endTicks = PlatformClock::GetPerformanceCounter();
            const uint64_t deltaTicks = (endTicks >= startTicks) ? (endTicks - startTicks) : 0u;
            profiler.AddZoneTicks(node.profileZone, deltaTicks);
            profiler.RecordPassExecution(node.name, node.profileZone, deltaTicks, node.enabled);
            ++m_executedCount;
        }
    }

    [[nodiscard]] uint32_t GetPassCount() const noexcept { return m_passCount; }
    [[nodiscard]] uint32_t GetExecutedCount() const noexcept { return m_executedCount; }
    [[nodiscard]] const RenderPassNode& GetPass(uint32_t idx) const noexcept {
        static constexpr RenderPassNode kEmpty{};
        return (idx < m_passCount) ? m_passes[idx] : kEmpty;
    }

private:
    std::array<RenderPassNode, MAX_PASSES> m_passes{};
    uint32_t m_passCount{0u};
    uint32_t m_executedCount{0u};
    GpuPassHookFn m_gpuBeginFn{nullptr};
    GpuPassHookFn m_gpuEndFn{nullptr};
    void* m_gpuHookUserData{nullptr};
};

using RenderGraph = BasicRenderGraph<16u>;
static_assert(sizeof(RenderGraph) <= 1024u, "RenderGraph debe ser ultra-ligero en stack (<= 1 KB)");

} // namespace Neleo
