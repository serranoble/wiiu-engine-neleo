#pragma once

/**
 * @file RHIPipelineCache.hpp
 * @ingroup engine_graphics
 * @brief Caché de estados de pipeline (PSO) para evitar cambios redundantes en GPU.
 */

#include "Graphics/RHI/RHIPipelineState.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Gestor de caché y registro de estados de pipeline (PSO Cache).
 *
 * Previene el despacho repetitivo de comandos de cambio de registro de hardware
 * a la GPU AMD Latte (`GX2SetDepthOnlyControl`, `GX2SetBlendControl`, etc.)
 * cuando el estado solicitado coincide con el actualmente configurado en silicio.
 */
class RHIPipelineCache {
public:
    /** @brief Devuelve la instancia singleton de RHIPipelineCache. @return Referencia al singleton. */
    static RHIPipelineCache& Instance() noexcept;

    /** @brief Aplica el estado de pipeline solicitado suprimiendo llamadas redundantes. @param state Estado deseado. */
    void BindState(const RHIPipelineState& state);

    /** @brief Invalida el estado en caché forzando reconfiguración en la próxima llamada. */
    void Invalidate() noexcept;

    /** @brief Devuelve el hash de 64 bits del estado actual en caché. @return Hash FNV-1a del estado. */
    [[nodiscard]] uint64_t GetCurrentHash() const noexcept { return m_currentHash; }
    /** @brief Devuelve una referencia constante al estado de pipeline actual. @return Estado actual. */
    [[nodiscard]] const RHIPipelineState& GetCurrentState() const noexcept { return m_currentState; }
    /** @brief Devuelve el conteo de cambios de estado redundantes omitidos. @return Número de bypasses. */
    [[nodiscard]] uint32_t GetRedundantBypasses() const noexcept { return m_redundantBypasses; }
    /** @brief Devuelve el conteo de cambios de estado efectivos aplicados a GPU. @return Número de cambios. */
    [[nodiscard]] uint32_t GetStateChanges() const noexcept { return m_stateChanges; }
    /** @brief Devuelve la máscara de bits modificados en la última transición de estado. @return Máscara RHIStateBits. */
    [[nodiscard]] RHIStateBits GetLastDirtyBits() const noexcept { return m_lastDirtyBits; }

    /** @brief Reinicia los contadores de estadísticas de la caché de pipeline. */
    void ResetStats() noexcept {
        m_redundantBypasses = 0;
        m_stateChanges = 0;
        m_lastDirtyBits = RHIStateBits::None;
    }

private:
    RHIPipelineCache() noexcept = default;
    ~RHIPipelineCache() = default;

    RHIPipelineCache(const RHIPipelineCache&) = delete;
    RHIPipelineCache& operator=(const RHIPipelineCache&) = delete;
    RHIPipelineCache(RHIPipelineCache&&) = delete;
    RHIPipelineCache& operator=(RHIPipelineCache&&) = delete;

    RHIPipelineState m_currentState{};
    uint64_t m_currentHash{0xFFFFFFFFFFFFFFFFULL}; // Hash inválido inicial
    uint32_t m_redundantBypasses{0};
    uint32_t m_stateChanges{0};
    RHIStateBits m_lastDirtyBits{RHIStateBits::None};
};

} // namespace Neleo
