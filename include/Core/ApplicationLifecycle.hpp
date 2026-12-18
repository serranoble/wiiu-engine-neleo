#pragma once

/**
 * @file ApplicationLifecycle.hpp
 * @ingroup engine_core
 * @brief Máquina de estados y telemetría del ciclo de vida de la aplicación (ALSM).
 */

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief Máquina de estados del ciclo de vida de la aplicación (ALSM).
 */
enum class AppLifecycleState : uint8_t {
    Boot = 0,   ///< Estado inicial previo a la entrada en primer plano.
    Foreground, ///< Aplicación activa en primer plano con permiso de renderizado.
    Background, ///< Aplicación en segundo plano (p. ej. menú HOME abierto).
    Suspending, ///< Transición de suspensión en curso.
    Exiting     ///< Solicitud de salida limpia de la aplicación.
};

/**
 * @brief Obtiene el nombre legible de un estado del ciclo de vida.
 * @param state Estado del ciclo de vida a consultar.
 * @return Cadena constante con el nombre del estado.
 */
[[nodiscard]] inline const char* GetAppLifecycleStateName(AppLifecycleState state) noexcept {
    switch (state) {
        case AppLifecycleState::Boot:       return "BOOT";
        case AppLifecycleState::Foreground: return "FOREGROUND";
        case AppLifecycleState::Background: return "BACKGROUND";
        case AppLifecycleState::Suspending: return "SUSPENDING";
        case AppLifecycleState::Exiting:    return "EXITING";
        default:                            return "UNKNOWN";
    }
}

/**
 * @brief Puntero a función observadora de transiciones de estado del ciclo de vida.
 * @param oldState Estado anterior.
 * @param newState Nuevo estado.
 * @param userData Puntero de contexto proporcionado al registrar el observador.
 */
using LifecycleObserverFn = void (*)(AppLifecycleState oldState, AppLifecycleState newState, void* userData);

/**
 * @brief Observador agnóstico de hardware para ciclo de vida y ProcUI.
 *
 * Desacopla la gestión de primer plano, suspensión del menú HOME y cierre limpio de Cafe OS
 * (y plataformas de escritorio), proporcionando una señal preventiva de aborto de frame
 * sin asignaciones dinámicas.
 */
class ApplicationLifecycle {
public:
    static constexpr size_t MAX_OBSERVERS = 16; ///< Número máximo de observadores registrados simultáneamente.

    /**
     * @brief Obtiene la instancia singleton del gestor de ciclo de vida.
     * @return Referencia a la instancia única de ApplicationLifecycle.
     */
    static ApplicationLifecycle& Instance() noexcept;

    ApplicationLifecycle(const ApplicationLifecycle&) = delete;
    ApplicationLifecycle& operator=(const ApplicationLifecycle&) = delete;
    ApplicationLifecycle(ApplicationLifecycle&&) = delete;
    ApplicationLifecycle& operator=(ApplicationLifecycle&&) = delete;

    /**
     * @brief Inicializa el gestor de ciclo de vida y registra el estado inicial.
     */
    void Initialize() noexcept;

    /**
     * @brief Libera los observadores y finaliza el gestor de ciclo de vida.
     */
    void Shutdown() noexcept;

    /**
     * @brief Sondea el estado nativo del SO (ProcUI en Wii U / eventos de ventana) y dispara transiciones.
     * @param externalExitRequested Indica si la plataforma solicitó salida externa.
     */
    void PollPlatformState(bool externalExitRequested) noexcept;

    /**
     * @brief Solicita la transición inmediata hacia el estado de salida.
     */
    void RequestExit() noexcept;

    /**
     * @brief Registra un observador de transiciones de estado.
     * @param fn Función callback a invocar en cada transición.
     * @param userData Puntero opaco de usuario pasado al callback.
     * @return Identificador del observador, o 0 si no hay ranuras disponibles.
     */
    uint32_t AddObserver(LifecycleObserverFn fn, void* userData = nullptr) noexcept;

    /**
     * @brief Elimina un observador previamente registrado.
     * @param observerId Identificador devuelto por AddObserver().
     */
    void RemoveObserver(uint32_t observerId) noexcept;

    /**
     * @brief Obtiene el estado actual del ciclo de vida de forma thread-safe.
     * @return Estado actual.
     */
    [[nodiscard]] AppLifecycleState GetState() const noexcept {
        return static_cast<AppLifecycleState>(m_state.load(std::memory_order_acquire));
    }

    /**
     * @brief Indica si la aplicación se encuentra en primer plano.
     * @return true si el estado actual es AppLifecycleState::Foreground.
     */
    [[nodiscard]] bool IsForeground() const noexcept { return GetState() == AppLifecycleState::Foreground; }

    /**
     * @brief Indica si la aplicación está en proceso de salida.
     * @return true si el estado actual es AppLifecycleState::Exiting.
     */
    [[nodiscard]] bool IsExiting() const noexcept { return GetState() == AppLifecycleState::Exiting; }

    /**
     * @brief Indica si el bucle principal debe seguir ejecutándose.
     * @return true mientras no se haya solicitado la salida.
     */
    [[nodiscard]] bool ShouldContinueRunning() const noexcept { return !IsExiting(); }

    /**
     * @brief Señal preventiva para abortar pases de GPU/renderizado cuando el proceso pierde primer plano.
     * @return true si el estado actual es distinto de Foreground.
     */
    [[nodiscard]] bool IsFrameAbortRequested() const noexcept {
        const AppLifecycleState st = GetState();
        return st != AppLifecycleState::Foreground;
    }

private:
    ApplicationLifecycle() noexcept = default;
    ~ApplicationLifecycle() noexcept = default;

    void TransitionTo(AppLifecycleState nextState) noexcept;

    struct ObserverSlot {
        uint32_t id{0};
        LifecycleObserverFn fn{nullptr};
        void* userData{nullptr};
    };

    std::atomic<uint8_t> m_state{static_cast<uint8_t>(AppLifecycleState::Boot)};
    std::array<ObserverSlot, MAX_OBSERVERS> m_observers{};
    uint32_t m_nextObserverId{1};
};

} // namespace Neleo
