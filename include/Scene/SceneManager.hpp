#pragma once

/**
 * @file SceneManager.hpp
 * @ingroup engine_framework
 * @brief Gestor de escenas, transiciones asíncronas y pila de overlays modales.
 */

#include "Scene/IScene.hpp"
#include "Scene/ModalStack.hpp"
#include "Core/StackString.hpp"
#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <cstdint>
#include <functional>

namespace Neleo {

/**
 * @brief Fases del ciclo de vida en la máquina de estados de transición de escenas.
 */
enum class TransitionPhase : uint8_t {
    Idle = 0,          ///< Escena activa en ejecución normal.
    DrainingGPU,       ///< Espera a que la GPU concluya comandos en vuelo.
    UnloadingScene,    ///< Invocación de OnExit(), destrucción de escena y auditoría de memoria.
    LoadingScene,      ///< Validación de assets, instanciación e invocación de OnEnter().
    Finalizing         ///< Ajuste a 100%, presentación fluida y retorno a Idle.
};

/**
 * @brief Gestor central de ciclo de vida de escenas, transiciones progresivas y VSync.
 * 
 * Implementa:
 * 1. Proceso determinista de carga y descarga de escenas con máquina de estados finita.
 * 2. Pantalla de carga y liberación de recursos progresiva animada en tiempo real.
 * 3. Barrera de sincronización con la GPU (GX2DrawDone) para prevenir colisiones en VRAM.
 * 4. Auditoría estricta de memoria (MemoryManager) al cerrar o alternar escenas.
 */
class SceneManager {
public:
    /**
     * @brief Obtiene la instancia única del gestor de escenas.
     * @return Referencia al singleton SceneManager.
     */
    static SceneManager& Instance() {
        static SceneManager instance;
        return instance;
    }

    /**
     * @brief Función fábrica para instanciar escenas de menú sin parámetros.
     */
    using SceneFactoryFn = std::function<std::unique_ptr<IScene>()>;

    /**
     * @brief Función fábrica para instanciar la escena de opciones con callback de retorno.
     */
    using OptionsSceneFactoryFn = std::function<std::unique_ptr<IScene>(std::function<void()> onBack)>;

    /**
     * @brief Registra la fábrica para crear el menú principal.
     * @param factory Función fábrica del menú principal.
     */
    void SetHomeMenuFactory(SceneFactoryFn factory) { m_homeMenuFactory = std::move(factory); }

    /**
     * @brief Registra la fábrica para crear el menú de modelos 3D.
     * @param factory Función fábrica del menú de modelos.
     */
    void SetModelsMenuFactory(SceneFactoryFn factory) { m_modelsMenuFactory = std::move(factory); }

    /**
     * @brief Registra la fábrica para crear la escena de opciones.
     * @param factory Función fábrica de la escena de opciones.
     */
    void SetOptionsSceneFactory(OptionsSceneFactoryFn factory) { m_optionsSceneFactory = std::move(factory); }

    /**
     * @brief Inicia la transición hacia el menú principal si hay una fábrica registrada.
     * @return true si se inició la navegación.
     */
    bool NavigateToHomeMenu();

    /**
     * @brief Navega al menú padre correspondiente según el contexto de la escena actual.
     * @param fromPureGX2 Indica si la escena origen utiliza renderizado GX2 puro.
     * @return true si se inició la navegación.
     */
    bool NavigateToParentMenu(bool fromPureGX2 = false);

    /**
     * @brief Navega hacia la escena de opciones.
     * @param fromPureGX2 Indica si la escena origen utiliza renderizado GX2 puro.
     * @return true si se inició la navegación.
     */
    bool NavigateToOptions(bool fromPureGX2 = false);

    /**
     * @brief Solicita el cambio a una nueva escena mediante la máquina de estados de transición.
     * @param newScene Puntero único a la nueva escena destino.
     */
    void ChangeScene(std::unique_ptr<IScene> newScene);

    /**
     * @brief Actualiza la escena activa, las transiciones, la pausa y los overlays.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt);

    /**
     * @brief Renderiza la escena activa, la pantalla de transición, la pausa o los overlays.
     */
    void Render();

    /**
     * @brief Obtiene un puntero a la escena actualmente activa.
     * @return Puntero a IScene o nullptr si no hay escena activa.
     */
    [[nodiscard]] IScene* GetCurrentScene() const noexcept { return m_currentScene.get(); }

    /**
     * @brief Indica si hay una transición de escena en curso.
     * @return true si la fase de transición es distinta de Idle.
     */
    [[nodiscard]] bool IsTransitioning() const noexcept { return m_transitionPhase != TransitionPhase::Idle; }

    /**
     * @brief Obtiene la fase actual de la máquina de estados de transición.
     * @return Fase actual de transición.
     */
    [[nodiscard]] TransitionPhase GetTransitionPhase() const noexcept { return m_transitionPhase; }

    /**
     * @brief Obtiene el progreso normalizado de la transición actual.
     * @return Valor entre 0.0 y 1.0.
     */
    [[nodiscard]] float GetTransitionProgress() const noexcept { return m_transitionProgress; }

    /**
     * @brief Indica si el limitador de FPS (VSync) está habilitado.
     * @return true si el límite de FPS está activo.
     */
    bool IsFPSLimitEnabled() const noexcept { return m_fpsLimitEnabled; }

    /**
     * @brief Activa o desactiva el limitador de FPS.
     * @param enabled true para habilitar el límite de FPS, false para deshabilitarlo.
     */
    void SetFPSLimitEnabled(bool enabled);

    /**
     * @brief Alterna el estado del limitador de FPS.
     */
    void ToggleFPSLimit();

    /**
     * @brief Indica si el juego se encuentra en estado de pausa global.
     * @return true si está pausado.
     */
    [[nodiscard]] bool IsPaused() const noexcept { return m_isPaused; }

    /**
     * @brief Establece el estado de pausa global y notifica a la escena activa.
     * @param paused true para pausar, false para reanudar.
     */
    void SetPaused(bool paused);

    /**
     * @brief Alterna el estado de pausa global.
     */
    void TogglePause();

    /**
     * @brief Obtiene la pila de modales y overlays compositados.
     * @return Referencia mutable a ModalStack.
     */
    [[nodiscard]] ModalStack& GetModalStack() noexcept { return m_modalStack; }

    /**
     * @brief Obtiene la pila de modales y overlays compositados en modo solo lectura.
     * @return Referencia constante a ModalStack.
     */
    [[nodiscard]] const ModalStack& GetModalStack() const noexcept { return m_modalStack; }

    /**
     * @brief Apila un overlay en la pila modal del gestor de escenas.
     * @param overlay Puntero único al overlay a apilar.
     * @return true si se apiló correctamente.
     */
    bool PushOverlay(std::unique_ptr<ISceneOverlay> overlay) { return m_modalStack.Push(std::move(overlay)); }

    /**
     * @brief Retira el overlay superior de la pila modal.
     * @return true si se retiró un overlay.
     */
    bool PopOverlay() { return m_modalStack.Pop(); }

    /**
     * @brief Limpia la escena actual, las escenas pendientes y la pila de overlays.
     */
    void Clear();

private:
    SceneManager() = default;
    ~SceneManager() = default;

    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;
    SceneManager(SceneManager&&) = delete;
    SceneManager& operator=(SceneManager&&) = delete;

    void UpdateTransition(float dt);
    void RenderTransitionScreen();

    void UpdatePauseModal(float dt);
    void RenderPauseModal();

    std::unique_ptr<IScene> m_currentScene{nullptr};
    std::unique_ptr<IScene> m_pendingScene{nullptr};

    TransitionPhase m_transitionPhase{TransitionPhase::Idle};
    std::string m_outgoingSceneName;
    std::string m_incomingSceneName;
    bool m_outgoingWasMenu{false};

    float m_transitionProgress{0.0f};
    float m_targetProgress{0.0f};
    float m_phaseTimer{0.0f};
    float m_pulseAnim{0.0f};
    size_t m_reclaimedBytes{0};

    // Estado de Carga Asíncrona en Core 2 (Pilar 2 — Jason Gregory Cap. 7)
    std::atomic<uint32_t> m_asyncLoadCounter{0};
    bool m_asyncLoadDispatched{false};
    bool m_asyncAssetsValid{true};
    std::vector<std::string> m_asyncMissingAssets;

    bool m_fpsLimitEnabled{true};

    // Estado del Sistema de Pausa y Modal
    bool m_isPaused{false};
    float m_pauseAnimTimer{0.0f};
    bool m_resumeHovered{false};
    bool m_optionsHovered{false};
    bool m_menuHovered{false};
    StackString<64> m_pausedSceneName{};

    SceneFactoryFn m_homeMenuFactory{};
    SceneFactoryFn m_modelsMenuFactory{};
    OptionsSceneFactoryFn m_optionsSceneFactory{};
    ModalStack m_modalStack{};
};

} // namespace Neleo
