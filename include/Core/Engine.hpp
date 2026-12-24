#pragma once

/**
 * @file Engine.hpp
 * @ingroup engine_core
 * @brief Orquestador principal del bucle de juego, ventana y subsistemas del motor.
 */

#include "Core/Window.hpp"
#include "Core/Time/GameClock.hpp"
#include <memory>

namespace Neleo {

class IScene;

/**
 * @brief Orquestador principal del bucle de juego, ventana y subsistemas del motor.
 */
class Engine {
public:
    static constexpr const char* DEFAULT_WINDOW_TITLE = "WiiU Demos"; ///< Título por defecto de la ventana.
    static constexpr int DEFAULT_WINDOW_WIDTH = 1280;                 ///< Ancho por defecto de la ventana en píxeles.
    static constexpr int DEFAULT_WINDOW_HEIGHT = 720;                 ///< Alto por defecto de la ventana en píxeles.

    /**
     * @brief Construye una instancia del motor sin inicializar subsistemas.
     * @param windowTitle Título de la ventana (por defecto DEFAULT_WINDOW_TITLE).
     */
    explicit Engine(const char* windowTitle = DEFAULT_WINDOW_TITLE);

    /// @brief Destruye el motor asegurando el apagado limpio de los subsistemas.
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    /**
     * @brief Inicializa ventana, subsistemas gráficos, audio, entrada y escena inicial.
     * @param initialScene Escena inicial opcional a cargar al arrancar.
     * @return true si la inicialización fue exitosa.
     */
    bool Init(std::unique_ptr<IScene> initialScene = nullptr);

    /**
     * @brief Ejecuta el bucle principal del motor a 60 FPS hasta solicitar salida.
     */
    void Run();

    /**
     * @brief Apaga ordenadamente los subsistemas y libera los recursos del motor.
     */
    void Shutdown();

    /**
     * @brief Indica si el bucle principal del motor está activo.
     * @return true si el motor está en ejecución.
     */
    [[nodiscard]] bool IsRunning() const noexcept { return m_running; }

    /**
     * @brief Solicita la detención del bucle principal al finalizar el frame actual.
     */
    void Stop() noexcept { m_running = false; }

private:
    void Update(float dt);
    void Render();

    Window m_window;
    GameClock m_debugClock{};
    bool m_initialized{false};
    bool m_running{false};
    bool m_debugPaused{false};
    bool m_debugStepRequested{false};
    bool m_resettingTriggerCvar{false};
    int m_lastSwapInterval{-1};
};

} // namespace Neleo
