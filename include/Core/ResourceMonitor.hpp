#pragma once

/**
 * @file ResourceMonitor.hpp
 * @ingroup engine_core
 * @brief Telemetría de hardware, uso de memoria y presupuesto de frame.
 */

#include <cstdint>
#include <cstddef>

namespace Neleo {

/**
 * @brief Métricas de telemetría de hardware y consumo de recursos de la máquina.
 */
struct ResourceMetrics {
    float cpuPercent{0.0f};        ///< Uso de CPU en relación al presupuesto VSync (16.667 ms = 100%).
    float cpuTimeMs{0.0f};         ///< Tiempo de CPU por frame en milisegundos.
    float gpuPercent{0.0f};        ///< Uso de GPU en relación al presupuesto VSync (16.667 ms = 100%).
    float gpuTimeMs{0.0f};         ///< Tiempo de renderizado y presentación GPU en milisegundos.
    float mem1Percent{0.0f};       ///< Porcentaje de VRAM / eDRAM activo sobre presupuesto de 32 MB.
    size_t mem1Bytes{0};           ///< Bytes ocupados por búferes y texturas GPU.
    float mem2Percent{0.0f};       ///< Porcentaje de heap Cafe OS sobre presupuesto de aplicación.
    size_t mem2Bytes{0};           ///< Bytes asignados en heap de sistema.
    float frameArenaPercent{0.0f}; ///< Porcentaje consumido de LinearFrameArena (sobre 128 KB).
    size_t frameArenaBytes{0};     ///< Bytes consumidos en LinearFrameArena.
    float sceneArenaPercent{0.0f}; ///< Porcentaje consumido de SceneArena (sobre 2 MB).
    size_t sceneArenaBytes{0};     ///< Bytes consumidos en SceneArena.
    float audioPercent{0.0f};      ///< Porcentaje de voces de audio activas (sobre 32 canales).
    uint32_t activeVoices{0};      ///< Conteo de voces activas en el Voice Pool.
    float rhiBypassPercent{0.0f};  ///< Eficiencia del RHIPipelineCache (bypasses frente a solicitudes).
    uint32_t rhiBypasses{0};       ///< Total de cambios redundantes evitados en GPU.
    uint32_t rhiStateChanges{0};   ///< Total de cambios reales de estado de registro en GPU.
    float fps{60.0f};              ///< Tasa de refresco en fotogramas por segundo.

    float passShadowMs{0.0f};      ///< Tiempo suavizado del pase de sombras en milisegundos.
    float passZPrepassMs{0.0f};    ///< Tiempo suavizado del pase Z-Prepass en milisegundos.
    float passOpaquePbrMs{0.0f};   ///< Tiempo suavizado del pase opaco PBR en milisegundos.
    float passSkyboxWaterMs{0.0f}; ///< Tiempo suavizado del pase de cielo y agua en milisegundos.
    float passPostFxMs{0.0f};      ///< Tiempo suavizado del pase de postprocesado en milisegundos.
    float passUi2dMs{0.0f};        ///< Tiempo suavizado del pase de interfaz 2D en milisegundos.
    float gpuPassTotalMs{0.0f};    ///< Suma total suavizada de los pases de GPU en milisegundos.
    uint32_t activeTierIndex{0u};  ///< Índice del nivel de calidad gráfico activo.
    uint32_t activeShadowRes{1024u}; ///< Resolución actual del mapa de sombras en píxeles.
};

/**
 * @brief Monitor Global de Recursos y Telemetría de Silicio para Nintendo Wii U y Framework.
 * 
 * Se activa y desactiva en cualquier momento con el botón "-" (Minus / Select):
 * - GamePad: VPAD_BUTTON_MINUS
 * - Pro Controller: WPAD_PRO_BUTTON_MINUS / WPAD_BUTTON_MINUS
 * - Teclado PC / Host: Tab o Menos (-)
 * - Mando nativo / XInput: Botón Back / View
 * 
 * Características:
 * - Capa superpuesta global (Overlay OSD) renderizada en silicio Latte (GX2) u OpenGL 3.3 Core.
 * - Mide con precisión sub-microsegundo el tiempo de CPU y GPU.
 * - Reporta porcentajes de MEM1 (eDRAM VRAM), MEM2 (Heap Cafe OS), Arenas y Audio.
 * - Cero alocaciones dinámicas en caliente (0 bytes malloc/new a 60 FPS).
 */
class ResourceMonitor {
public:
    /**
     * @brief Obtiene la instancia singleton del monitor de recursos.
     * @return Referencia a la instancia única de ResourceMonitor.
     */
    static ResourceMonitor& Instance() noexcept {
        static ResourceMonitor instance;
        return instance;
    }

    /// @brief Alterna la visibilidad del monitor OSD.
    void Toggle() noexcept { SetVisible(!m_visible); }

    /**
     * @brief Establece la visibilidad del monitor OSD y muestrea de inmediato al activarse.
     * @param visible true para mostrar el overlay; false para ocultarlo.
     */
    void SetVisible(bool visible) noexcept;

    /// @brief Indica si el monitor OSD está visible.
    /// @return true si el overlay está activo.
    [[nodiscard]] bool IsVisible() const noexcept { return m_visible; }

    /// @brief Marca el inicio de medición del fotograma actual.
    void BeginFrame();

    /// @brief Marca el fin de la fase de CPU del fotograma actual.
    void MarkCPUEnd();

    /// @brief Marca el fin de la fase de GPU del fotograma actual.
    void MarkGPUEnd();

    /**
     * @brief Actualiza los temporizadores de muestreo y animaciones del monitor.
     * @param dt Tiempo transcurrido desde el frame anterior en segundos.
     */
    void Update(float dt);

    /// @brief Renderiza el overlay OSD en pantalla sobre la escena activa.
    void Render();

    /// @brief Fuerza un muestreo inmediato de todas las métricas de hardware.
    void ForceSampleNow() noexcept { SampleMetrics(); }

    /**
     * @brief Obtiene la instantánea más reciente de métricas del sistema.
     * @return Referencia constante a la estructura ResourceMetrics.
     */
    [[nodiscard]] const ResourceMetrics& GetMetrics() const noexcept { return m_metrics; }

private:
    ResourceMonitor() noexcept;
    ~ResourceMonitor() = default;

    ResourceMonitor(const ResourceMonitor&) = delete;
    ResourceMonitor& operator=(const ResourceMonitor&) = delete;
    ResourceMonitor(ResourceMonitor&&) = delete;
    ResourceMonitor& operator=(ResourceMonitor&&) = delete;

    void SampleMetrics();

    bool m_visible{false};
    ResourceMetrics m_metrics{};

    uint64_t m_frameStartCounter{0};
    uint64_t m_cpuEndCounter{0};
    uint64_t m_gpuEndCounter{0};
    uint64_t m_perfFreq{1};

    float m_smoothedCpuMs{0.0f};
    float m_smoothedGpuMs{0.0f};
    float m_smoothedFps{60.0f};
    float m_sampleTimer{0.0f};
    float m_pulseAnim{0.0f};
};

} // namespace Neleo
