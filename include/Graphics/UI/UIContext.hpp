#pragma once

/**
 * @file UIContext.hpp
 * @ingroup engine_graphics
 * @brief Contexto inmediato Zero-Alloc para foco, navegación, popups diferidos y toasts.
 */

#include "Graphics/UI/UIStyle.hpp"
#include "Graphics/UI/UILayout.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace Neleo::UI {

/**
 * @brief Hash FNV-1a de 32 bits en tiempo de compilación o ejecución (nunca retorna 0).
 * @param key Cadena identificadora del widget.
 * @param seed Semilla opcional para desambiguar scopes.
 * @return Identificador entero no nulo.
 */
[[nodiscard]] constexpr uint32_t HashId(std::string_view key, uint32_t seed = 2166136261u) noexcept {
    uint32_t hash = seed;
    for (char c : key) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 16777619u;
    }
    return (hash == 0u) ? 1u : hash;
}

/**
 * @brief Snapshot POD de entrada por fotograma para UIContext (desacoplado de engine_input).
 */
struct UIInputFrame {
    float dt{1.0f / 60.0f};
    bool pointerActive{false};
    bool pointerJustPressed{false};
    bool pointerJustReleased{false};
    float pointerX{0.0f};
    float pointerY{0.0f};
    float scrollWheelDelta{0.0f};

    bool navUp{false};
    bool navDown{false};
    bool navLeft{false};
    bool navRight{false};
    bool navUpHold{false};
    bool navDownHold{false};
    bool navLeftHold{false};
    bool navRightHold{false};

    bool confirmPressed{false};
    bool cancelPressed{false};
    bool tabPrevPressed{false};
    bool tabNextPressed{false};
};

/**
 * @brief Solicitud diferida de teclado virtual para TextInput.
 */
struct UITextInputRequest {
    bool requested{false};
    uint32_t widgetId{0u};
    char hint[64]{};
    char initialText[128]{};
    int32_t maxLength{32};
    bool numericOnly{false};
};

/**
 * @brief Notificación temporal (Toast) en memoria fija.
 */
struct UIToastEntry {
    char message[96]{};
    UIVariant variant{UIVariant::Primary};
    float timeRemaining{0.0f};
    float duration{3.0f};
    bool active{false};
};

/**
 * @brief Estado diferido de un Dropdown abierto para dibujarse sobre el resto de la UI.
 */
struct UIDeferredDropdown {
    static constexpr int MAX_OPTIONS = 16;
    uint32_t openId{0u};
    UIRect anchorRect{};
    std::array<std::string_view, MAX_OPTIONS> options{};
    int optionCount{0};
    int selectedIndex{0};
    int hoveredIndex{-1};
    bool resultReady{false};
    uint32_t resultId{0u};
    int resultIndex{0};
};

/**
 * @brief Estado diferido de Tooltip.
 */
struct UIDeferredTooltip {
    bool active{false};
    float x{0.0f};
    float y{0.0f};
    char text[128]{};
};

/**
 * @brief Entrada de widget interactivo registrada para navegación espacial de foco.
 */
struct UIFocusableEntry {
    uint32_t id{0u};
    UIRect rect{};
    uint32_t scrollContainerId{0u};
    float scrollLocalY{0.0f};
};

/**
 * @brief Slot de estado persistente por ID (scroll, drag, temporizadores).
 */
struct UIWidgetStateSlot {
    uint32_t id{0u};
    float scrollY{0.0f};
    float contentHeight{0.0f};
    bool dragging{false};
};

/**
 * @brief Contexto central de interfaz de usuario inmediata Zero-Alloc (Neleo::UI).
 */
class UIContext {
public:
    static constexpr uint32_t MAX_FOCUSABLES  = 128u;
    static constexpr uint32_t MAX_STATE_SLOTS = 64u;
    static constexpr uint32_t MAX_TOASTS      = 6u;

    /**
     * @brief Inicia un fotograma de UI, procesa navegación de foco y reinicia el layout raíz.
     */
    void BeginFrame(const UIInputFrame& input,
                    const UIRect& canvas = UIRect(0.0f, 0.0f, CANVAS_WIDTH, CANVAS_HEIGHT)) noexcept;

    /**
     * @brief Finaliza el fotograma dibujando overlays diferidos (Dropdown, Tooltip, Toasts).
     */
    void EndFrame() noexcept;

    void SetStyle(const UIStyleTokens& style) noexcept { m_style = style; }
    void SetThemePreset(UIThemePreset preset) noexcept { m_style = GetPresetStyle(preset); }
    [[nodiscard]] const UIStyleTokens& GetStyle() const noexcept { return m_style; }

    /**
     * @brief Encola una notificación Toast temporal.
     */
    void PushToast(std::string_view message,
                   UIVariant variant = UIVariant::Primary,
                   float durationSec = 3.0f) noexcept;

    void SetFocus(uint32_t id) noexcept { m_focusedId = id; }
    [[nodiscard]] uint32_t GetFocusedId() const noexcept { return m_focusedId; }
    [[nodiscard]] uint32_t GetLastWidgetId() const noexcept { return m_lastWidgetId; }
    [[nodiscard]] const UIRect& GetLastWidgetRect() const noexcept { return m_lastWidgetRect; }
    [[nodiscard]] bool IsLastWidgetHoveredOrFocused() const noexcept { return m_lastWidgetHotOrFocused; }

    [[nodiscard]] const UIInputFrame& GetInput() const noexcept { return m_input; }
    [[nodiscard]] UILayoutStack& Layout() noexcept { return m_layout; }
    [[nodiscard]] const UILayoutStack& Layout() const noexcept { return m_layout; }

    [[nodiscard]] UIWidgetStateSlot* GetOrCreateStateSlot(uint32_t id) noexcept;

    void RegisterFocusable(uint32_t id, const UIRect& rect, bool hoveredOrFocused) noexcept;
    [[nodiscard]] bool IsPointInActiveDropdown(float px, float py) const noexcept;
    void OpenDropdown(uint32_t id, const UIRect& anchor,
                      const std::string_view* options, int count, int selectedIndex) noexcept;
    [[nodiscard]] bool ConsumeDropdownResult(uint32_t id, int& outIndex) noexcept;
    [[nodiscard]] bool IsDropdownOpen(uint32_t id) const noexcept { return m_dropdown.openId == id; }

    void SetDeferredTooltip(float x, float y, std::string_view text) noexcept;

    void RequestTextInput(uint32_t id, std::string_view hint, std::string_view initialText,
                          int32_t maxLength, bool numericOnly) noexcept;
    [[nodiscard]] const UITextInputRequest& GetTextInputRequest() const noexcept { return m_textRequest; }
    void ClearTextInputRequest() noexcept { m_textRequest.requested = false; }

    [[nodiscard]] bool ConsumeNavSoundFlag() noexcept {
        const bool v = m_navSoundFlag;
        m_navSoundFlag = false;
        return v;
    }
    [[nodiscard]] bool ConsumeConfirmSoundFlag() noexcept {
        const bool v = m_confirmSoundFlag;
        m_confirmSoundFlag = false;
        return v;
    }
    void MarkConfirmSound() noexcept { m_confirmSoundFlag = true; }

private:
    void ProcessSpatialNavigation(bool up, bool down, bool left, bool right) noexcept;
    void RenderDropdownOverlay() noexcept;
    void RenderTooltipOverlay() noexcept;
    void RenderToasts() noexcept;

    UIStyleTokens m_style{};
    UIInputFrame m_input{};
    UILayoutStack m_layout{};

    std::array<UIFocusableEntry, MAX_FOCUSABLES> m_prevFocusables{};
    std::array<UIFocusableEntry, MAX_FOCUSABLES> m_currFocusables{};
    uint32_t m_prevFocusCount{0u};
    uint32_t m_currFocusCount{0u};
    uint32_t m_focusedId{0u};

    uint32_t m_lastWidgetId{0u};
    UIRect m_lastWidgetRect{};
    bool m_lastWidgetHotOrFocused{false};

    float m_repeatTimer{0.0f};
    int m_repeatDir{0}; // 1=up, 2=down, 3=left, 4=right

    std::array<UIWidgetStateSlot, MAX_STATE_SLOTS> m_stateSlots{};
    uint32_t m_stateSlotCount{0u};

    std::array<UIToastEntry, MAX_TOASTS> m_toasts{};
    UIDeferredDropdown m_dropdown{};
    UIDeferredTooltip m_tooltip{};
    UITextInputRequest m_textRequest{};

    bool m_navSoundFlag{false};
    bool m_confirmSoundFlag{false};
};

} // namespace Neleo::UI
