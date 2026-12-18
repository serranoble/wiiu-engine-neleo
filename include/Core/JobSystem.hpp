#pragma once

/**
 * @file JobSystem.hpp
 * @ingroup engine_core
 * @brief Sistema de tareas multihilo y ejecución paralela por rangos.
 */

#include <cstdint>
#include <cstddef>
#include <array>
#include <atomic>
#include <thread>

#if defined(__WIIU__) || defined(__wiiu__)
#include <coreinit/event.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#else
#include <mutex>
#include <condition_variable>
#endif

namespace Neleo {

/**
 * @brief Puntero a función de trabajo individual para el sistema de tareas.
 * @param userData Puntero opaco de datos pasado a la tarea.
 */
using JobFunction = void (*)(void* userData);

/**
 * @brief Puntero a función para ejecución paralela por rangos.
 * @param startIdx Índice inicial inclusivo del rango.
 * @param endIdx Índice final exclusivo del rango.
 * @param userData Puntero opaco de datos compartido entre los fragmentos.
 */
using ParallelForFunc = void (*)(uint32_t startIdx, uint32_t endIdx, void* userData);

/**
 * @brief Descriptor inmutable de trabajo individual para el Job System.
 *
 * Alineado a 32 bytes para prevenir falso compartir en las líneas de caché L1D del PowerPC 750CL.
 */
struct alignas(32) JobDeclaration {
    JobFunction task{nullptr};              ///< Función a ejecutar por el trabajador.
    void* param{nullptr};                   ///< Parámetro opaco pasado a la función.
    std::atomic<uint32_t>* counter{nullptr};///< Contador atómico opcional decrementado al finalizar.
};

/**
 * @brief Sistema de tareas multihilo (Job System) para CPU Espresso Tri-Core.
 *
 * - Despacha tareas analíticas pesadas (Frustum Culling, deformación de mallas, físicas) a Core 2.
 * - Cola circular lock-free de 128 ranuras con semántica acquire-release y aislamiento de 32 bytes.
 * - Suspensión nativa en OSEvent (0% CPU en Core 2 cuando está inactivo).
 * - Ejecución cooperativa en Core 1: si Core 1 espera un contador, ayuda a vaciar la cola de jobs.
 */
class JobSystem {
public:
    /**
     * @brief Obtiene la instancia singleton del sistema de tareas.
     * @return Referencia a la instancia única de JobSystem.
     */
    static JobSystem& Instance() noexcept;

    /// @brief Inicializa los hilos trabajadores y los eventos de sincronización.
    void Init();

    /// @brief Detiene ordenadamente los hilos trabajadores y libera recursos.
    void Shutdown();

    /**
     * @brief Indica si el sistema de tareas está inicializado.
     * @return true si Init() se ejecutó correctamente.
     */
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized.load(std::memory_order_acquire); }

    /**
     * @brief Encola un trabajo individual con función y parámetro.
     * @param func Función a ejecutar.
     * @param param Puntero opaco de contexto.
     * @param counter Contador atómico opcional a incrementar al encolar y decrementar al completar.
     */
    void Dispatch(JobFunction func, void* param = nullptr, std::atomic<uint32_t>* counter = nullptr);

    /**
     * @brief Encola un trabajo mediante su descriptor.
     * @param job Descriptor del trabajo.
     */
    void Dispatch(const JobDeclaration& job);

    /**
     * @brief Encola un lote de trabajos de forma contigua.
     * @param jobs Puntero al arreglo de descriptores.
     * @param count Número de trabajos en el lote.
     * @param counter Contador atómico opcional compartido por todo el lote.
     */
    void DispatchBatch(const JobDeclaration* jobs, size_t count, std::atomic<uint32_t>* counter = nullptr);

    /**
     * @brief Ejecuta un bucle paralelo sin asignaciones dinámicas sobre los trabajadores SMP.
     * @param totalCount Número total de elementos a procesar.
     * @param grainSize Tamaño mínimo de grano por tarea.
     * @param fn Función invocada para cada subrango [startIdx, endIdx).
     * @param userData Puntero opaco compartido entre todas las invocaciones.
     */
    void ParallelFor(uint32_t totalCount, uint32_t grainSize, ParallelForFunc fn, void* userData = nullptr);

    /**
     * @brief Espera cooperativa hasta que el contador llegue a cero.
     * @param counter Puntero al contador atómico a esperar.
     */
    void Wait(std::atomic<uint32_t>* counter);

    /**
     * @brief Ejecuta una prueba de autodiagnóstico de concurrencia y sincronización.
     * @return true si todas las comprobaciones de integridad pasan.
     */
    [[nodiscard]] static bool VerifyJobSystemIntegrity();

    /**
     * @brief Obtiene el número de hilos trabajadores activos.
     * @return Cantidad de trabajadores.
     */
    [[nodiscard]] uint32_t GetWorkerCount() const noexcept { return m_workerCount; }

    /**
     * @brief Obtiene el número total de trabajos completados.
     * @return Conteo acumulado de trabajos completados.
     */
    [[nodiscard]] uint32_t GetCompletedJobsCount() const noexcept { return m_completedJobs.load(std::memory_order_relaxed); }

    /**
     * @brief Obtiene el número total de trabajos despachados.
     * @return Conteo acumulado de trabajos encolados.
     */
    [[nodiscard]] uint32_t GetTotalDispatchedCount() const noexcept { return m_totalDispatched.load(std::memory_order_relaxed); }

private:
    JobSystem() noexcept = default;
    ~JobSystem();

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;
    JobSystem(JobSystem&&) = delete;
    JobSystem& operator=(JobSystem&&) = delete;

    void WorkerLoop(uint32_t workerIdx);
    bool PushJob(const JobDeclaration& job) noexcept;
    bool PopJob(JobDeclaration& outJob) noexcept;
    void SleepUntilJobAvailable();
    void WakeWorker();
    void WakeAllWorkers();
    void SignalCounterDone();
    void WaitForJobDone();

    static constexpr size_t QUEUE_CAPACITY = 128;
    static constexpr size_t QUEUE_MASK = QUEUE_CAPACITY - 1;
    static constexpr uint32_t MAX_WORKERS = 4u;
    static constexpr uint32_t MAX_PARALLEL_CHUNKS = 32u;

    struct alignas(32) JobSlot {
        std::atomic<uint32_t> sequence{0};
        JobDeclaration job{};
    };

    alignas(32) JobSlot m_queue[QUEUE_CAPACITY]{};
    alignas(32) std::atomic<uint32_t> m_dequeuePos{0};
    alignas(32) std::atomic<uint32_t> m_enqueuePos{0};

    std::atomic<bool> m_running{false};
    std::atomic<bool> m_initialized{false};
    std::array<std::thread, MAX_WORKERS> m_workers{};
    uint32_t m_workerCount{0u};

    std::atomic<uint32_t> m_completedJobs{0};
    std::atomic<uint32_t> m_totalDispatched{0};

#if defined(__WIIU__) || defined(__wiiu__)
    alignas(32) OSEvent m_jobAvailableEvent{};
    alignas(32) OSEvent m_jobDoneEvent{};
#else
    std::mutex m_syncMutex;
    std::condition_variable m_jobAvailableCv;
    std::condition_variable m_jobDoneCv;
#endif
};

} // namespace Neleo
