#pragma once

/**
 * @file UIDialogOverlay.hpp
 * @ingroup engine_framework
 * @brief Diálogos modales reusables (Alerta y Confirmación) sobre ModalStack.
 */

#include "Scene/ModalStack.hpp"
#include "Graphics/UI/UIContext.hpp"
#include <functional>
#include <memory>
#include <string_view>

namespace Neleo {

/**
 * @brief Overlay modal reutilizable para alertas y confirmaciones bloqueantes.
 */
class UIDialogOverlay final : public ISceneOverlay {
public:
    /**
     * @brief Crea un diálogo de alerta con un único botón de aceptación.
     * @param title Título del diálogo.
     * @param message Mensaje descriptivo de la alerta.
     * @param okLabel Etiqueta del botón de aceptación.
     * @param onOk Callback opcional invocado al aceptar.
     * @return Instancia única del overlay de alerta.
     */
    [[nodiscard]] static std::unique_ptr<UIDialogOverlay> CreateAlert(
        std::string_view title,
        std::string_view message,
        std::string_view okLabel = "ACEPTAR",
        std::function<void()> onOk = nullptr);

    /**
     * @brief Crea un diálogo de confirmación con botones Confirmar y Cancelar.
     * @param title Título del diálogo.
     * @param message Mensaje descriptivo de la confirmación.
     * @param confirmLabel Etiqueta del botón de confirmación.
     * @param cancelLabel Etiqueta del botón de cancelación.
     * @param onConfirm Callback opcional invocado al confirmar.
     * @param onCancel Callback opcional invocado al cancelar.
     * @param dangerConfirm Indica si la acción de confirmación es destructiva.
     * @return Instancia única del overlay de confirmación.
     */
    [[nodiscard]] static std::unique_ptr<UIDialogOverlay> CreateConfirm(
        std::string_view title,
        std::string_view message,
        std::string_view confirmLabel = "CONFIRMAR",
        std::string_view cancelLabel = "CANCELAR",
        std::function<void()> onConfirm = nullptr,
        std::function<void()> onCancel = nullptr,
        bool dangerConfirm = false);

    /**
     * @brief Inicializa el contexto de UI del diálogo al apilarse en ModalStack.
     */
    void OnAttach() override;

    /**
     * @brief Actualiza la entrada del usuario y la interacción con los botones del diálogo.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt) override;

    /**
     * @brief Renderiza el cuadro de diálogo modal y sus botones.
     */
    void Render() override;

    /**
     * @brief Retorna el nombre identificador del overlay de diálogo.
     * @return Cadena con el nombre del overlay.
     */
    [[nodiscard]] const char* GetOverlayName() const noexcept override { return "UIDialogOverlay"; }

private:
    UIDialogOverlay() = default;

    UI::UIContext m_ui{};
    UI::UIInputFrame m_frameInput{};
    char m_title[64]{};
    char m_message[256]{};
    char m_confirmLabel[32]{};
    char m_cancelLabel[32]{};
    bool m_isConfirm{false};
    bool m_dangerConfirm{false};
    std::function<void()> m_onConfirm{};
    std::function<void()> m_onCancel{};
};

} // namespace Neleo
