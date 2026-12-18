#include "Graphics/UI/UIContext.hpp"
#include "Graphics/Render2D.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Neleo::UI {

namespace {

void CopyStringTruncated(char* dst, size_t dstSize, std::string_view src) noexcept {
    if (!dst || dstSize == 0u) return;
    const size_t n = std::min(src.size(), dstSize - 1u);
    if (n > 0u) {
        std::memcpy(dst, src.data(), n);
    }
    dst[n] = '\0';
}

ColorRGBA VariantColor(const UIStyleTokens& s, UIVariant v) noexcept {
    switch (v) {
        case UIVariant::Success:   return s.success;
        case UIVariant::Warning:   return s.warning;
        case UIVariant::Danger:    return s.danger;
        case UIVariant::Secondary: return s.secondary;
        case UIVariant::Ghost:     return s.surfaceElevated;
        case UIVariant::Primary:
        default:                   return s.primary;
    }
}

} // namespace

void UIContext::BeginFrame(const UIInputFrame& input, const UIRect& canvas) noexcept {
    m_input = input;
    m_layout.Reset(canvas);
    m_currFocusCount = 0u;
    m_lastWidgetId = 0u;
    m_lastWidgetRect = UIRect{};
    m_lastWidgetHotOrFocused = false;
    m_tooltip.active = false;

    // Actualizar temporizadores de Toasts
    for (auto& toast : m_toasts) {
        if (!toast.active) continue;
        toast.timeRemaining -= input.dt;
        if (toast.timeRemaining <= 0.0f) {
            toast.active = false;
            toast.timeRemaining = 0.0f;
        }
    }

    // Auto-repeat para navegación direccional
    bool repUp = input.navUp;
    bool repDown = input.navDown;
    bool repLeft = input.navLeft;
    bool repRight = input.navRight;

    const int holdDir = input.navUpHold ? 1 : (input.navDownHold ? 2 : (input.navLeftHold ? 3 : (input.navRightHold ? 4 : 0)));
    if (holdDir == 0) {
        m_repeatDir = 0;
        m_repeatTimer = 0.0f;
    } else if (holdDir != m_repeatDir) {
        m_repeatDir = holdDir;
        m_repeatTimer = 0.35f;
    } else {
        m_repeatTimer -= input.dt;
        if (m_repeatTimer <= 0.0f) {
            m_repeatTimer = 0.10f;
            if (holdDir == 1) repUp = true;
            else if (holdDir == 2) repDown = true;
            else if (holdDir == 3) repLeft = true;
            else if (holdDir == 4) repRight = true;
        }
    }

    // Si hay un Dropdown abierto, intercepta la navegación y los clics
    if (m_dropdown.openId != 0u) {
        const float itemH = 32.0f;
        const float popX = m_dropdown.anchorRect.x;
        const float popY = m_dropdown.anchorRect.y + m_dropdown.anchorRect.h + 2.0f;
        const float popW = m_dropdown.anchorRect.w;
        const float popH = static_cast<float>(m_dropdown.optionCount) * itemH;
        const UIRect popRect(popX, popY, popW, popH);

        if (repUp) {
            m_dropdown.hoveredIndex = (m_dropdown.hoveredIndex <= 0) ? (m_dropdown.optionCount - 1) : (m_dropdown.hoveredIndex - 1);
            m_navSoundFlag = true;
        } else if (repDown) {
            m_dropdown.hoveredIndex = (m_dropdown.hoveredIndex + 1) % std::max(1, m_dropdown.optionCount);
            m_navSoundFlag = true;
        } else if (input.confirmPressed) {
            if (m_dropdown.hoveredIndex >= 0 && m_dropdown.hoveredIndex < m_dropdown.optionCount) {
                m_dropdown.resultReady = true;
                m_dropdown.resultId = m_dropdown.openId;
                m_dropdown.resultIndex = m_dropdown.hoveredIndex;
            }
            m_dropdown.openId = 0u;
            m_confirmSoundFlag = true;
        } else if (input.cancelPressed) {
            m_dropdown.openId = 0u;
            m_navSoundFlag = true;
        } else if (input.pointerActive && popRect.Contains(input.pointerX, input.pointerY)) {
            const int idx = static_cast<int>((input.pointerY - popY) / itemH);
            if (idx >= 0 && idx < m_dropdown.optionCount) {
                m_dropdown.hoveredIndex = idx;
                if (input.pointerJustPressed) {
                    m_dropdown.resultReady = true;
                    m_dropdown.resultId = m_dropdown.openId;
                    m_dropdown.resultIndex = idx;
                    m_dropdown.openId = 0u;
                    m_confirmSoundFlag = true;
                }
            }
        } else if (input.pointerJustPressed && !m_dropdown.anchorRect.Contains(input.pointerX, input.pointerY)) {
            m_dropdown.openId = 0u;
        }
        return;
    }

    if (repUp || repDown || repLeft || repRight) {
        ProcessSpatialNavigation(repUp, repDown, repLeft, repRight);
    }
}

void UIContext::EndFrame() noexcept {
    if (m_dropdown.openId != 0u) {
        RenderDropdownOverlay();
    }
    if (m_tooltip.active) {
        RenderTooltipOverlay();
    }
    RenderToasts();

    m_prevFocusCount = m_currFocusCount;
    for (uint32_t i = 0u; i < m_currFocusCount; ++i) {
        m_prevFocusables[i] = m_currFocusables[i];
    }
}

void UIContext::PushToast(std::string_view message, UIVariant variant, float durationSec) noexcept {
    int targetIdx = -1;
    float minRemaining = 1e9f;
    for (int i = 0; i < static_cast<int>(MAX_TOASTS); ++i) {
        if (!m_toasts[i].active) {
            targetIdx = i;
            break;
        }
        if (m_toasts[i].timeRemaining < minRemaining) {
            minRemaining = m_toasts[i].timeRemaining;
            targetIdx = i;
        }
    }
    if (targetIdx >= 0) {
        UIToastEntry& t = m_toasts[targetIdx];
        CopyStringTruncated(t.message, sizeof(t.message), message);
        t.variant = variant;
        t.duration = (durationSec > 0.2f) ? durationSec : 0.2f;
        t.timeRemaining = t.duration;
        t.active = true;
    }
}

UIWidgetStateSlot* UIContext::GetOrCreateStateSlot(uint32_t id) noexcept {
    for (uint32_t i = 0u; i < m_stateSlotCount; ++i) {
        if (m_stateSlots[i].id == id) {
            return &m_stateSlots[i];
        }
    }
    if (m_stateSlotCount < MAX_STATE_SLOTS) {
        UIWidgetStateSlot& slot = m_stateSlots[m_stateSlotCount++];
        slot = UIWidgetStateSlot{};
        slot.id = id;
        return &slot;
    }
    return nullptr;
}

void UIContext::RegisterFocusable(uint32_t id, const UIRect& rect, bool hoveredOrFocused) noexcept {
    m_lastWidgetId = id;
    m_lastWidgetRect = rect;
    m_lastWidgetHotOrFocused = hoveredOrFocused;

    if (m_focusedId == 0u) {
        m_focusedId = id;
    }

    if (m_currFocusCount < MAX_FOCUSABLES) {
        const UILayoutContainer* top = m_layout.Top();
        UIFocusableEntry& e = m_currFocusables[m_currFocusCount++];
        e.id = id;
        e.rect = rect;
        e.scrollContainerId = (top && top->kind == UILayoutKind::ScrollView) ? top->scrollId : 0u;
        e.scrollLocalY = (top && top->kind == UILayoutKind::ScrollView) ? (rect.y - top->contentRect.y + top->scrollOffsetY) : 0.0f;
    }
}

bool UIContext::IsPointInActiveDropdown(float px, float py) const noexcept {
    if (m_dropdown.openId == 0u) return false;
    const float popH = static_cast<float>(m_dropdown.optionCount) * 32.0f;
    const UIRect popRect(m_dropdown.anchorRect.x, m_dropdown.anchorRect.y + m_dropdown.anchorRect.h + 2.0f,
                         m_dropdown.anchorRect.w, popH);
    return popRect.Contains(px, py);
}

void UIContext::OpenDropdown(uint32_t id, const UIRect& anchor,
                             const std::string_view* options, int count, int selectedIndex) noexcept {
    m_dropdown.openId = id;
    m_dropdown.anchorRect = anchor;
    m_dropdown.optionCount = std::clamp(count, 0, UIDeferredDropdown::MAX_OPTIONS);
    for (int i = 0; i < m_dropdown.optionCount; ++i) {
        m_dropdown.options[i] = options[i];
    }
    m_dropdown.selectedIndex = std::clamp(selectedIndex, 0, std::max(0, m_dropdown.optionCount - 1));
    m_dropdown.hoveredIndex = m_dropdown.selectedIndex;
    m_dropdown.resultReady = false;
}

bool UIContext::ConsumeDropdownResult(uint32_t id, int& outIndex) noexcept {
    if (m_dropdown.resultReady && m_dropdown.resultId == id) {
        outIndex = m_dropdown.resultIndex;
        m_dropdown.resultReady = false;
        m_dropdown.resultId = 0u;
        return true;
    }
    return false;
}

void UIContext::SetDeferredTooltip(float x, float y, std::string_view text) noexcept {
    m_tooltip.active = true;
    m_tooltip.x = SnapToPixel(x);
    m_tooltip.y = SnapToPixel(y);
    CopyStringTruncated(m_tooltip.text, sizeof(m_tooltip.text), text);
}

void UIContext::RequestTextInput(uint32_t id, std::string_view hint, std::string_view initialText,
                                 int32_t maxLength, bool numericOnly) noexcept {
    m_textRequest.requested = true;
    m_textRequest.widgetId = id;
    CopyStringTruncated(m_textRequest.hint, sizeof(m_textRequest.hint), hint);
    CopyStringTruncated(m_textRequest.initialText, sizeof(m_textRequest.initialText), initialText);
    m_textRequest.maxLength = (maxLength > 0) ? maxLength : 32;
    m_textRequest.numericOnly = numericOnly;
}

void UIContext::ProcessSpatialNavigation(bool up, bool down, bool left, bool right) noexcept {
    if (m_prevFocusCount == 0u) return;

    int curIdx = -1;
    for (uint32_t i = 0u; i < m_prevFocusCount; ++i) {
        if (m_prevFocusables[i].id == m_focusedId) {
            curIdx = static_cast<int>(i);
            break;
        }
    }

    if (curIdx < 0) {
        m_focusedId = m_prevFocusables[0].id;
        m_navSoundFlag = true;
        return;
    }

    const UIRect& cur = m_prevFocusables[curIdx].rect;
    const float cx = cur.x + cur.w * 0.5f;
    const float cy = cur.y + cur.h * 0.5f;

    int bestIdx = -1;
    float bestScore = 1e12f;

    for (uint32_t i = 0u; i < m_prevFocusCount; ++i) {
        if (static_cast<int>(i) == curIdx) continue;
        const UIRect& cand = m_prevFocusables[i].rect;
        const float tx = cand.x + cand.w * 0.5f;
        const float ty = cand.y + cand.h * 0.5f;
        const float dx = tx - cx;
        const float dy = ty - cy;

        bool valid = false;
        float primary = 0.0f;
        float secondary = 0.0f;

        if (up && dy < -4.0f) { valid = true; primary = -dy; secondary = std::fabs(dx); }
        else if (down && dy > 4.0f) { valid = true; primary = dy; secondary = std::fabs(dx); }
        else if (left && dx < -4.0f) { valid = true; primary = -dx; secondary = std::fabs(dy); }
        else if (right && dx > 4.0f) { valid = true; primary = dx; secondary = std::fabs(dy); }

        if (!valid) continue;
        const float score = primary + secondary * 2.25f;
        if (score < bestScore) {
            bestScore = score;
            bestIdx = static_cast<int>(i);
        }
    }

    // Fallback secuencial wrap-around para listas verticales
    if (bestIdx < 0) {
        if (down || right) {
            bestIdx = (curIdx + 1) % static_cast<int>(m_prevFocusCount);
        } else if (up || left) {
            bestIdx = (curIdx + static_cast<int>(m_prevFocusCount) - 1) % static_cast<int>(m_prevFocusCount);
        }
    }

    if (bestIdx >= 0 && m_prevFocusables[bestIdx].id != m_focusedId) {
        m_focusedId = m_prevFocusables[bestIdx].id;
        m_navSoundFlag = true;
    }
}

void UIContext::RenderDropdownOverlay() noexcept {
    const float itemH = 32.0f;
    const float popX = m_dropdown.anchorRect.x;
    const float popY = m_dropdown.anchorRect.y + m_dropdown.anchorRect.h + 2.0f;
    const float popW = m_dropdown.anchorRect.w;
    const float popH = static_cast<float>(m_dropdown.optionCount) * itemH;

    Render2D::DrawBox(static_cast<int>(popX), static_cast<int>(popY),
                      static_cast<int>(popW), static_cast<int>(popH),
                      m_style.surfaceElevated, m_style.borderFocus);

    for (int i = 0; i < m_dropdown.optionCount; ++i) {
        const float iy = popY + static_cast<float>(i) * itemH;
        const bool isHover = (i == m_dropdown.hoveredIndex);
        const bool isSel = (i == m_dropdown.selectedIndex);
        if (isHover) {
            Render2D::DrawRect(static_cast<int>(popX + 2.0f), static_cast<int>(iy + 2.0f),
                               static_cast<int>(popW - 4.0f), static_cast<int>(itemH - 4.0f),
                               m_style.primaryHover);
        } else if (isSel) {
            Render2D::DrawRect(static_cast<int>(popX + 2.0f), static_cast<int>(iy + 2.0f),
                               static_cast<int>(popW - 4.0f), static_cast<int>(itemH - 4.0f),
                               m_style.primary);
        }
        Render2D::DrawPixelString(m_dropdown.options[i],
                                  static_cast<int>(popX + 12.0f),
                                  static_cast<int>(iy + 9.0f),
                                  2,
                                  isHover ? m_style.textOnAccent : m_style.textPrimary);
    }
}

void UIContext::RenderTooltipOverlay() noexcept {
    const float textW = static_cast<float>(std::strlen(m_tooltip.text)) * 6.0f * 2.0f;
    const float boxW = std::min(520.0f, textW + 20.0f);
    const float boxH = 30.0f;
    float x = m_tooltip.x;
    float y = m_tooltip.y - boxH - 6.0f;
    if (y < 8.0f) y = m_tooltip.y + 42.0f;
    if (x + boxW > CANVAS_WIDTH - 8.0f) x = CANVAS_WIDTH - boxW - 8.0f;
    if (x < 8.0f) x = 8.0f;

    Render2D::DrawBox(static_cast<int>(x), static_cast<int>(y),
                      static_cast<int>(boxW), static_cast<int>(boxH),
                      m_style.surfaceElevated, m_style.borderFocus);
    Render2D::DrawPixelString(m_tooltip.text, static_cast<int>(x + 10.0f), static_cast<int>(y + 8.0f),
                              2, m_style.textPrimary);
}

void UIContext::RenderToasts() noexcept {
    float curY = 20.0f;
    for (const auto& toast : m_toasts) {
        if (!toast.active) continue;
        const size_t len = std::strlen(toast.message);
        const float boxW = std::clamp(static_cast<float>(len) * 12.0f + 28.0f, 180.0f, 460.0f);
        const float boxH = 36.0f;
        const float boxX = CANVAS_WIDTH - boxW - 20.0f;
        const ColorRGBA accent = VariantColor(m_style, toast.variant);

        Render2D::DrawBox(static_cast<int>(boxX), static_cast<int>(curY),
                          static_cast<int>(boxW), static_cast<int>(boxH),
                          m_style.surfaceElevated, accent);
        Render2D::DrawRect(static_cast<int>(boxX), static_cast<int>(curY),
                           6, static_cast<int>(boxH), accent);
        Render2D::DrawPixelString(toast.message, static_cast<int>(boxX + 14.0f), static_cast<int>(curY + 11.0f),
                                  2, m_style.textPrimary);
        curY += boxH + 8.0f;
    }
}

} // namespace Neleo::UI
