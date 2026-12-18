#pragma once

/**
 * @file RenderGraph.hpp
 * @ingroup engine_graphics
 * @brief Render Graph declarativo ligero y sin asignaciones dinámicas para pases de render.
 */

#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Platform/PlatformClock.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Nodo declarativo de pase en el RenderGraph sin asignaciones dinámicas.
 * Usa puntero a función plano y `void* userData`.
 */
struct RenderPassNode {
    /** @brief Firma del callback de ejecución de un pase. */
    using ExecuteFn = void (*)(void* userData);

    const char* name{nullptr};                        ///< Nombre descriptivo del pase.
    ProfileZone profileZone{ProfileZone::Render3D};   ///< Zona de perfilado asociada en EngineProfiler.
    ExecuteFn executeFn{nullptr};                     ///< Función de ejecución del pase.
    void* userData{nullptr};                          ///< Puntero opaco de datos de usuario.
    bool enabled{true};                               ///< Indica si el pase está habilitado para ejecutarse.
};

/**
 * @brief Render Graph declarativo ligero y sin asignaciones dinámicas.
 * Orquesta secuencias multi-pass (ShadowPass, RTT Planar, HDR Scene, PostFX)
 * con perfilado automático por zona en EngineProfiler.
 * @tparam MaxPasses Capacidad máxima de pases en el grafo.
 */
template <uint32_t MaxPasses = 16u>
class BasicRenderGraph {
    static_assert(MaxPasses > 0u, "BasicRenderGraph requiere MaxPasses > 0");
public:
    static constexpr uint32_t MAX_PASSES = MaxPasses; ///< Capacidad máxima de pases soportados.
    /** @brief Firma de hooks de inicio/fin de pase para perfilado de GPU. */
    using GpuPassHookFn = void (*)(uint32_t passIdx, const char* name, void* userData);

    /**
     * @brief Reinicia el grafo eliminando todos los pases registrados.
     */
    void Reset() noexcept {
        m_passCount = 0u;
        m_executedCount = 0u;
    }

    /**
     * @brief Configura los hooks opcionales de inicio y fin de pase para perfilado GPU.
     * @param beginFn Callback invocado antes de ejecutar cada pase.
     * @param endFn Callback invocado después de ejecutar cada pase.
     * @param userData Puntero de contexto pasado a ambos callbacks.
     */
    void SetGpuProfilerHooks(GpuPassHookFn beginFn, GpuPassHookFn endFn, void* userData = nullptr) noexcept {
        m_gpuBeginFn = beginFn;
        m_gpuEndFn = endFn;
        m_gpuHookUserData = userData;
    }

    /**
     * @brief Agrega un nuevo pase al grafo de renderizado.
     * @param name Nombre descriptivo del pase.
     * @param zone Zona de perfilado en EngineProfiler.
     * @param fn Función de ejecución del pase.
     * @param userData Datos de usuario pasados a `fn`.
     * @param enabled Indica si el pase se ejecutará en `Execute()`.
     * @return true si el pase se registró; false si el grafo está lleno o `fn` es nulo.
     */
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

    /**
     * @brief Ejecuta secuencialmente todos los pases habilitados midiendo tiempos de CPU y GPU.
     */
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

    /**
     * @brief Obtiene el número total de pases registrados en el grafo.
     * @return Cantidad de pases registrados.
     */
    [[nodiscard]] uint32_t GetPassCount() const noexcept { return m_passCount; }

    /**
     * @brief Obtiene el número de pases habilitados ejecutados en la última llamada a `Execute()`.
     * @return Cantidad de pases ejecutados.
     */
    [[nodiscard]] uint32_t GetExecutedCount() const noexcept { return m_executedCount; }

    /**
     * @brief Obtiene una referencia constante al nodo del pase en el índice indicado.
     * @param idx Índice del pase en el rango [0, GetPassCount()).
     * @return Referencia constante a RenderPassNode.
     */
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

/// Alias de grafo de render estándar con capacidad para hasta 16 pases por frame.
using RenderGraph = BasicRenderGraph<16u>;
static_assert(sizeof(RenderGraph) <= 1024u, "RenderGraph debe ser ultra-ligero en stack (<= 1 KB)");

} // namespace Neleo
