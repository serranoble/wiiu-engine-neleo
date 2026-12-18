#pragma once

/**
 * @file GPUTimestampProfiler.hpp
 * @ingroup engine_graphics
 * @brief Profiler de tiempos GPU por pase con ring buffer de 2 frames y cero asignaciones.
 */

#include <array>
#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief Profiler de GPU por pase sin asignaciones dinámicas y con 1 frame de latencia.
 *
 * - Windows OpenGL 3.3 Core: `GL_TIMESTAMP` (`glQueryCounter`) con fallback a `GL_TIME_ELAPSED`.
 * - Wii U GX2: `GX2GetLastSubmittedTimeStamp` / `GX2GetRetiredTimeStamp` + `OSGetSystemTime` / `OSTimerClockSpeed`.
 */
class GPUTimestampProfiler {
public:
    static constexpr uint32_t MAX_PASSES = 16u;  ///< Número máximo de pases perfilados por frame.
    static constexpr uint32_t RING_FRAMES = 2u;  ///< Cantidad de frames en el ring buffer de consultas.

    /** @brief Constructor por defecto. */
    GPUTimestampProfiler() noexcept = default;
    /** @brief Destructor que libera las consultas de GPU asociadas. */
    ~GPUTimestampProfiler() { Shutdown(); }

    GPUTimestampProfiler(const GPUTimestampProfiler&) = delete;
    GPUTimestampProfiler& operator=(const GPUTimestampProfiler&) = delete;
    GPUTimestampProfiler(GPUTimestampProfiler&&) = delete;
    GPUTimestampProfiler& operator=(GPUTimestampProfiler&&) = delete;

    /**
     * @brief Inicializa el profiler y reserva las consultas de tiempo en GPU.
     * @return true si la inicialización tuvo éxito; false en caso contrario.
     */
    bool Initialize() noexcept;

    /**
     * @brief Libera las consultas de tiempo y restablece el estado del profiler.
     */
    void Shutdown() noexcept;

    /**
     * @brief Inicia la medición de un nuevo frame y recolecta los resultados del frame anterior.
     */
    void BeginFrame() noexcept;

    /**
     * @brief Marca el inicio de un pase de renderizado en la GPU.
     * @param passIndex Índice del pase en el rango [0, MAX_PASSES).
     * @param name Nombre descriptivo opcional del pase.
     */
    void BeginPass(uint32_t passIndex, const char* name = nullptr) noexcept;

    /**
     * @brief Marca el fin de un pase de renderizado en la GPU.
     * @param passIndex Índice del pase en el rango [0, MAX_PASSES).
     */
    void EndPass(uint32_t passIndex) noexcept;

    /**
     * @brief Finaliza el frame de perfilado y avanza el ring buffer.
     */
    void EndFrame() noexcept;

    /**
     * @brief Obtiene la duración del último pase completado en microsegundos.
     * @param passIndex Índice del pase consultado.
     * @return Duración en microsegundos o 0.0f si no hay datos disponibles.
     */
    [[nodiscard]] float GetLastPassGpuUs(uint32_t passIndex) const noexcept;

    /**
     * @brief Obtiene el tiempo total acumulado de GPU del último frame completado en milisegundos.
     * @return Tiempo total en milisegundos.
     */
    [[nodiscard]] float GetTotalGpuMs() const noexcept { return m_totalGpuMs; }

    /**
     * @brief Obtiene la cantidad de pases registrados en el último frame completado.
     * @return Número de pases registrados.
     */
    [[nodiscard]] uint32_t GetRecordedPassCount() const noexcept { return m_lastPassCount; }

    /**
     * @brief Obtiene el nombre descriptivo asignado a un pase.
     * @param passIndex Índice del pase consultado.
     * @return Cadena con el nombre del pase o nullptr si no tiene nombre.
     */
    [[nodiscard]] const char* GetPassName(uint32_t passIndex) const noexcept;

    /**
     * @brief Indica si el hardware/driver soporta consultas de timestamps de GPU.
     * @return true si está soportado; false en caso contrario.
     */
    [[nodiscard]] bool IsSupported() const noexcept { return m_supported; }

    /**
     * @brief Indica si el profiler ha sido inicializado.
     * @return true si está inicializado; false en caso contrario.
     */
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

private:
    bool m_initialized{false};
    bool m_supported{false};
    uint32_t m_writeRing{0u};
    uint32_t m_readRing{1u};
    uint32_t m_lastPassCount{0u};
    uint32_t m_currentPassCount{0u};
    float m_totalGpuMs{0.0f};

    std::array<float, MAX_PASSES> m_lastPassUs{};
    std::array<const char*, MAX_PASSES> m_passNames{};
    std::array<std::array<bool, MAX_PASSES>, RING_FRAMES> m_passSubmitted{};

#if defined(__WIIU__) || defined(__wiiu__)
    uint64_t m_prevRetiredTs{0u};
    uint64_t m_prevSubmittedTs{0u};
    std::array<uint64_t, MAX_PASSES> m_passStartTicks{};
    std::array<std::array<float, MAX_PASSES>, RING_FRAMES> m_ringPassUs{};
#else
    std::array<std::array<uint32_t, MAX_PASSES>, RING_FRAMES> m_glStartQueries{};
    std::array<std::array<uint32_t, MAX_PASSES>, RING_FRAMES> m_glEndQueries{};
    bool m_useTimeElapsedFallback{false};
    bool m_queriesAllocated{false};
#endif
};

} // namespace Neleo::Graphics
