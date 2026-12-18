#pragma once

/**
 * @file ModalStack.hpp
 * @ingroup engine_framework
 * @brief Pila de capas superpuestas compositables (modales, diálogos y overlays).
 */

#include <array>
#include <cstddef>
#include <memory>

namespace Neleo {

/**
 * @brief Interfaz para capas superpuestas compositables (modales, inventarios, diálogos, terminal CVar).
 */
class ISceneOverlay {
public:
    virtual ~ISceneOverlay() = default;

    /**
     * @brief Se invoca al apilar el overlay sobre la escena activa.
     */
    virtual void OnAttach() {}

    /**
     * @brief Se invoca al retirar el overlay de la pila.
     */
    virtual void OnDetach() {}

    /**
     * @brief Actualiza la lógica del overlay.
     * @param dt Delta de tiempo en segundos.
     */
    virtual void Update(float dt) = 0;

    /**
     * @brief Renderiza el contenido visual del overlay.
     */
    virtual void Render() = 0;

    /**
     * @brief Indica si este overlay bloquea la actualización de la escena subyacente.
     * @return true si bloquea el Update de la escena.
     */
    [[nodiscard]] virtual bool BlocksSceneUpdate() const noexcept { return true; }

    /**
     * @brief Indica si este overlay bloquea la entrada de la escena subyacente.
     * @return true si bloquea la entrada de la escena.
     */
    [[nodiscard]] virtual bool BlocksSceneInput() const noexcept { return true; }

    /**
     * @brief Retorna el nombre identificador del overlay para depuración.
     * @return Cadena con el nombre del overlay.
     */
    [[nodiscard]] virtual const char* GetOverlayName() const noexcept { return "Overlay"; }
};

/**
 * @brief Pila de modales y overlays compositados.
 *
 * Permite apilar hasta 8 capas UI sobre la escena activa sin destruirla ni recargar VRAM.
 * - Actualización top-down respetando BlocksSceneUpdate().
 * - Renderizado bottom-up unificado sobre Render2D / GX2.
 */
class ModalStack {
public:
    static constexpr size_t MAX_OVERLAYS = 8; ///< Capacidad máxima de overlays apilados simultáneamente.

    ModalStack() = default;
    ~ModalStack() { Clear(); }
    ModalStack(const ModalStack&) = delete;
    ModalStack& operator=(const ModalStack&) = delete;
    ModalStack(ModalStack&&) = delete;
    ModalStack& operator=(ModalStack&&) = delete;

    /**
     * @brief Apila un nuevo overlay en la cima de la pila.
     * @param overlay Puntero único al overlay a apilar.
     * @return true si se apiló correctamente, false si la pila está llena o el puntero es nulo.
     */
    bool Push(std::unique_ptr<ISceneOverlay> overlay);

    /**
     * @brief Retira el overlay superior de la pila invocando OnDetach().
     * @return true si se retiró un overlay, false si la pila estaba vacía.
     */
    bool Pop();

    /**
     * @brief Retira y destruye todos los overlays de la pila.
     */
    void Clear();

    /**
     * @brief Actualiza los overlays activos de arriba hacia abajo.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt);

    /**
     * @brief Renderiza los overlays activos de abajo hacia arriba.
     */
    void Render();

    /**
     * @brief Indica si algún overlay activo bloquea la actualización de la escena.
     * @return true si la actualización de la escena debe pausarse.
     */
    [[nodiscard]] bool IsBlockingSceneUpdate() const noexcept;

    /**
     * @brief Indica si algún overlay activo bloquea la entrada hacia la escena.
     * @return true si la entrada de la escena debe bloquearse.
     */
    [[nodiscard]] bool IsBlockingSceneInput() const noexcept;

    /**
     * @brief Obtiene la cantidad actual de overlays apilados.
     * @return Profundidad actual de la pila.
     */
    [[nodiscard]] size_t GetDepth() const noexcept { return m_count; }

    /**
     * @brief Indica si la pila de overlays está vacía.
     * @return true si no hay overlays apilados.
     */
    [[nodiscard]] bool IsEmpty() const noexcept { return m_count == 0; }

    /**
     * @brief Obtiene un puntero al overlay en la cima de la pila.
     * @return Puntero al overlay superior o nullptr si la pila está vacía.
     */
    [[nodiscard]] ISceneOverlay* GetTop() const noexcept {
        return (m_count > 0) ? m_overlays[m_count - 1].get() : nullptr;
    }

private:
    std::array<std::unique_ptr<ISceneOverlay>, MAX_OVERLAYS> m_overlays{};
    size_t m_count{0};
};

} // namespace Neleo
