#include "Scene/UIDialogOverlay.hpp"
#include "Scene/UIInputBridge.hpp"
#include "Scene/SceneManager.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/UI/UIWidgets.hpp"
#include <algorithm>
#include <cstring>

namespace Neleo {

namespace {

void CopyDialogStr(char* dst, size_t cap, std::string_view src) noexcept {
    if (!dst || cap == 0u) return;
    const size_t n = std::min(src.size(), cap - 1u);
    if (n > 0u) std::memcpy(dst, src.data(), n);
    dst[n] = '\0';
}

} // namespace

std::unique_ptr<UIDialogOverlay> UIDialogOverlay::CreateAlert(
    std::string_view title, std::string_view message,
    std::string_view okLabel, std::function<void()> onOk) {
    auto dlg = std::unique_ptr<UIDialogOverlay>(new UIDialogOverlay());
    CopyDialogStr(dlg->m_title, sizeof(dlg->m_title), title);
    CopyDialogStr(dlg->m_message, sizeof(dlg->m_message), message);
    CopyDialogStr(dlg->m_confirmLabel, sizeof(dlg->m_confirmLabel), okLabel);
    dlg->m_isConfirm = false;
    dlg->m_onConfirm = std::move(onOk);
    return dlg;
}

std::unique_ptr<UIDialogOverlay> UIDialogOverlay::CreateConfirm(
    std::string_view title, std::string_view message,
    std::string_view confirmLabel, std::string_view cancelLabel,
    std::function<void()> onConfirm, std::function<void()> onCancel,
    bool dangerConfirm) {
    auto dlg = std::unique_ptr<UIDialogOverlay>(new UIDialogOverlay());
    CopyDialogStr(dlg->m_title, sizeof(dlg->m_title), title);
    CopyDialogStr(dlg->m_message, sizeof(dlg->m_message), message);
    CopyDialogStr(dlg->m_confirmLabel, sizeof(dlg->m_confirmLabel), confirmLabel);
    CopyDialogStr(dlg->m_cancelLabel, sizeof(dlg->m_cancelLabel), cancelLabel);
    dlg->m_isConfirm = true;
    dlg->m_dangerConfirm = dangerConfirm;
    dlg->m_onConfirm = std::move(onConfirm);
    dlg->m_onCancel = std::move(onCancel);
    return dlg;
}

void UIDialogOverlay::OnAttach() {
    m_ui.SetFocus(UI::HashId(m_confirmLabel, 0x9E3779B9u));
}

void UIDialogOverlay::Update(float dt) {
    m_frameInput = BuildUIInputFrame(dt);
    if (m_frameInput.cancelPressed) {
        auto onCancel = std::move(m_onCancel);
        SceneManager::Instance().GetModalStack().Pop();
        if (onCancel) onCancel();
    }
}

void UIDialogOverlay::Render() {
    Render2D::Begin();
    Render2D::DrawRect(0, 0, 1280, 720, ColorRGBA{6, 10, 18, 195});

    m_ui.BeginFrame(m_frameInput);
    const UI::UIRect box(340.0f, 210.0f, 600.0f, 260.0f);
    UI::BeginPanel(m_ui, m_title, box, 20.0f, 12.0f);
    UI::TextWrapped(m_ui, m_message, 560.0f, UI::TextScale::Normal, false);
    UI::Spacer(m_ui, 16.0f);

    UI::BeginHStack(m_ui, 0.0f, 42.0f, 12.0f, 0.0f);
    bool closeConfirm = false;
    bool closeCancel = false;
    if (UI::Button(m_ui, m_confirmLabel,
                   m_dangerConfirm ? UI::UIVariant::Danger : UI::UIVariant::Primary,
                   false, m_isConfirm ? 270.0f : 560.0f, 42.0f)) {
        closeConfirm = true;
    }
    if (m_isConfirm) {
        if (UI::Button(m_ui, m_cancelLabel, UI::UIVariant::Secondary, false, 270.0f, 42.0f)) {
            closeCancel = true;
        }
    }
    UI::EndStack(m_ui);
    UI::EndPanel(m_ui);
    m_ui.EndFrame();

    Render2D::End();
    DispatchUIFrameSideEffects(m_ui);

    if (closeConfirm) {
        auto cb = std::move(m_onConfirm);
        SceneManager::Instance().GetModalStack().Pop();
        if (cb) cb();
    } else if (closeCancel) {
        auto cb = std::move(m_onCancel);
        SceneManager::Instance().GetModalStack().Pop();
        if (cb) cb();
    }
}

} // namespace Neleo
