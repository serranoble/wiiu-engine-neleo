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
     */
    [[nodiscard]] static std::unique_ptr<UIDialogOverlay> CreateAlert(
        std::string_view title,
        std::string_view message,
        std::string_view okLabel = "ACEPTAR",
        std::function<void()> onOk = nullptr);

    /**
     * @brief Crea un diálogo de confirmación con botones Confirmar y Cancelar.
     */
    [[nodiscard]] static std::unique_ptr<UIDialogOverlay> CreateConfirm(
        std::string_view title,
        std::string_view message,
        std::string_view confirmLabel = "CONFIRMAR",
        std::string_view cancelLabel = "CANCELAR",
        std::function<void()> onConfirm = nullptr,
        std::function<void()> onCancel = nullptr,
        bool dangerConfirm = false);

    void OnAttach() override;
    void Update(float dt) override;
    void Render() override;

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
