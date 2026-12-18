#include "Graphics/UI/UIWidgets.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Neleo::UI {

namespace {

ColorRGBA ResolveVariantBg(const UIStyleTokens& s, UIVariant variant, bool hovered) noexcept {
    switch (variant) {
        case UIVariant::Success:   return s.success;
        case UIVariant::Warning:   return s.warning;
        case UIVariant::Danger:    return hovered ? s.dangerHover : s.danger;
        case UIVariant::Secondary: return hovered ? s.secondaryHover : s.secondary;
        case UIVariant::Ghost:     return hovered ? s.surfaceElevated : ColorRGBA{0, 0, 0, 0};
        case UIVariant::Primary:
        default:                   return hovered ? s.primaryHover : s.primary;
    }
}

void DrawBoxFromRect(const UIRect& r, const ColorRGBA& fill, const ColorRGBA& border) noexcept {
    Render2D::DrawBox(static_cast<int>(r.x), static_cast<int>(r.y),
                      static_cast<int>(r.w), static_cast<int>(r.h),
                      fill, border);
}

void DrawRectFromRect(const UIRect& r, const ColorRGBA& fill) noexcept {
    Render2D::DrawRect(static_cast<int>(r.x), static_cast<int>(r.y),
                       static_cast<int>(r.w), static_cast<int>(r.h),
                       fill);
}

bool HitTestPointer(const UIContext& ctx, const UIRect& r) noexcept {
    const auto& in = ctx.GetInput();
    if (!in.pointerActive) return false;
    if (ctx.IsPointInActiveDropdown(in.pointerX, in.pointerY)) return false;
    return r.Contains(in.pointerX, in.pointerY);
}

} // namespace

// =============================================================================
// 1. LAYOUT Y CONTENEDORES
// =============================================================================

void BeginPanel(UIContext& ctx, std::string_view title, const UIRect& rect, float padding, float gap) {
    const auto& s = ctx.GetStyle();
    DrawBoxFromRect(rect, s.surface, s.border);

    UIRect bodyRect = rect;
    if (!title.empty()) {
        const float headerH = 34.0f;
        const UIRect headerRect(rect.x, rect.y, rect.w, headerH);
        DrawBoxFromRect(headerRect, s.surfaceHeader, s.border);
        Render2D::DrawPixelString(title,
                                  static_cast<int>(rect.x + padding),
                                  static_cast<int>(rect.y + 10.0f),
                                  2, s.textPrimary);
        bodyRect = UIRect(rect.x, rect.y + headerH, rect.w, std::max(0.0f, rect.h - headerH));
    }

    ctx.Layout().PushVStack(bodyRect, gap, padding);
}

void EndPanel(UIContext& ctx) {
    ctx.Layout().Pop();
}

void BeginVStack(UIContext& ctx, float width, float height, float gap, float padding) {
    const UIRect bounds = ctx.Layout().Allocate(width, height > 0.0f ? height : ctx.Layout().CurrentContentRect().h);
    ctx.Layout().PushVStack(bounds, gap, padding);
}

void BeginHStack(UIContext& ctx, float width, float height, float gap, float padding) {
    const UIRect bounds = ctx.Layout().Allocate(width, height);
    ctx.Layout().PushHStack(bounds, gap, padding);
}

void BeginGrid(UIContext& ctx, int columns, float rowHeight, float height, float gap, float padding) {
    const float h = (height > 0.0f) ? height : rowHeight;
    const UIRect bounds = ctx.Layout().Allocate(0.0f, h);
    ctx.Layout().PushGrid(bounds, columns, rowHeight, gap, padding);
}

void EndStack(UIContext& ctx) {
    ctx.Layout().Pop();
}

void BeginScrollView(UIContext& ctx, std::string_view id, float height, float gap, float padding) {
    const uint32_t scrollId = HashId(id);
    const UIRect bounds = ctx.Layout().Allocate(0.0f, height);
    const auto& s = ctx.GetStyle();
    DrawBoxFromRect(bounds, s.surface, s.border);

    UIWidgetStateSlot* slot = ctx.GetOrCreateStateSlot(scrollId);
    float scrollY = slot ? slot->scrollY : 0.0f;
    const float maxScroll = slot ? std::max(0.0f, slot->contentHeight - bounds.h) : 0.0f;

    const auto& in = ctx.GetInput();
    if (bounds.Contains(in.pointerX, in.pointerY) && std::fabs(in.scrollWheelDelta) > 0.01f) {
        scrollY -= in.scrollWheelDelta * 36.0f;
    }
    scrollY = std::clamp(scrollY, 0.0f, maxScroll);
    if (slot) slot->scrollY = scrollY;

    const UIRect clipArea(bounds.x + 2.0f, bounds.y + 2.0f,
                          std::max(0.0f, bounds.w - s.scrollbarWidth - 4.0f),
                          std::max(0.0f, bounds.h - 4.0f));
    Render2D::PushClipRect(static_cast<int>(clipArea.x), static_cast<int>(clipArea.y),
                           static_cast<int>(clipArea.w), static_cast<int>(clipArea.h));

    ctx.Layout().PushScrollView(scrollId, clipArea, scrollY, gap, padding);
}

void EndScrollView(UIContext& ctx) {
    const UILayoutContainer* top = ctx.Layout().Top();
    const UIRect bounds = top ? top->bounds : UIRect{};
    const uint32_t scrollId = top ? top->scrollId : 0u;
    float contentHeight = 0.0f;
    ctx.Layout().Pop(&contentHeight);
    Render2D::PopClipRect();

    UIWidgetStateSlot* slot = ctx.GetOrCreateStateSlot(scrollId);
    if (slot) {
        slot->contentHeight = contentHeight;
    }

    if (contentHeight > bounds.h && bounds.h > 8.0f) {
        const auto& s = ctx.GetStyle();
        const float trackX = bounds.x + bounds.w - s.scrollbarWidth + 2.0f;
        const float trackW = std::max(4.0f, s.scrollbarWidth - 4.0f);
        Render2D::DrawRect(static_cast<int>(trackX), static_cast<int>(bounds.y + 2.0f),
                           static_cast<int>(trackW), static_cast<int>(bounds.h - 4.0f),
                           s.trackBg);

        const float ratio = std::clamp(bounds.h / contentHeight, 0.1f, 1.0f);
        const float thumbH = std::max(20.0f, (bounds.h - 4.0f) * ratio);
        const float maxScroll = std::max(1.0f, contentHeight - bounds.h);
        const float scrollFrac = slot ? std::clamp(slot->scrollY / maxScroll, 0.0f, 1.0f) : 0.0f;
        const float thumbY = bounds.y + 2.0f + scrollFrac * ((bounds.h - 4.0f) - thumbH);
        Render2D::DrawRect(static_cast<int>(trackX), static_cast<int>(thumbY),
                           static_cast<int>(trackW), static_cast<int>(thumbH),
                           s.trackFill);
    }
}

void Spacer(UIContext& ctx, float size) {
    ctx.Layout().Spacer(size);
}

void Separator(UIContext& ctx, float marginY) {
    if (marginY > 0.0f) ctx.Layout().Spacer(marginY);
    const UIRect r = ctx.Layout().Allocate(0.0f, 2.0f);
    DrawRectFromRect(r, ctx.GetStyle().border);
    if (marginY > 0.0f) ctx.Layout().Spacer(marginY);
}

void SectionHeader(UIContext& ctx, std::string_view title) {
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, 28.0f);
    Render2D::DrawPixelString(title, static_cast<int>(r.x), static_cast<int>(r.y + 4.0f), 2, s.textSecondary);
    Render2D::DrawRect(static_cast<int>(r.x), static_cast<int>(r.y + 24.0f), static_cast<int>(r.w), 2, s.border);
}

// =============================================================================
// 2. TIPOGRAFÍA Y DATOS
// =============================================================================

void Heading(UIContext& ctx, std::string_view text, TextScale scale, bool useSDF) {
    const int sc = static_cast<int>(scale);
    const float h = static_cast<float>(7 * sc + 6);
    const UIRect r = ctx.Layout().Allocate(0.0f, h);
    if (useSDF) {
        Render2D::DrawTextSDF(text, r.x, r.y + 2.0f, static_cast<float>(sc), ctx.GetStyle().textPrimary);
    } else {
        Render2D::DrawPixelString(text, static_cast<int>(r.x), static_cast<int>(r.y + 2.0f), sc, ctx.GetStyle().textPrimary);
    }
}

void Text(UIContext& ctx, std::string_view text, TextScale scale, bool muted) {
    const int sc = static_cast<int>(scale);
    const float h = static_cast<float>(7 * sc + 6);
    const UIRect r = ctx.Layout().Allocate(0.0f, h);
    const ColorRGBA& col = muted ? ctx.GetStyle().textMuted : ctx.GetStyle().textPrimary;
    Render2D::DrawPixelString(text, static_cast<int>(r.x), static_cast<int>(r.y + 2.0f), sc, col);
}

void TextWrapped(UIContext& ctx, std::string_view text, float maxWidth, TextScale scale, bool muted) {
    const int sc = static_cast<int>(scale);
    const float charW = 6.0f * static_cast<float>(sc);
    const float lineH = 7.0f * static_cast<float>(sc) + 4.0f;
    const float availW = (maxWidth > 0.0f) ? maxWidth : ctx.Layout().CurrentContentRect().w;
    const size_t maxChars = std::max<size_t>(1u, static_cast<size_t>(availW / charW));
    const ColorRGBA& col = muted ? ctx.GetStyle().textMuted : ctx.GetStyle().textPrimary;

    size_t pos = 0u;
    while (pos < text.size()) {
        while (pos < text.size() && text[pos] == ' ') ++pos;
        if (pos >= text.size()) break;

        size_t end = std::min(text.size(), pos + maxChars);
        if (end < text.size()) {
            size_t space = text.rfind(' ', end);
            if (space != std::string_view::npos && space > pos) {
                end = space;
            }
        }
        const UIRect r = ctx.Layout().Allocate(availW, lineH);
        Render2D::DrawPixelString(text.substr(pos, end - pos),
                                  static_cast<int>(r.x), static_cast<int>(r.y), sc, col);
        pos = end;
    }
}

void Badge(UIContext& ctx, std::string_view text, UIVariant variant) {
    const auto& s = ctx.GetStyle();
    const float w = static_cast<float>(text.size()) * 12.0f + 16.0f;
    const UIRect r = ctx.Layout().Allocate(w, 26.0f);
    const ColorRGBA bg = ResolveVariantBg(s, variant, false);
    DrawBoxFromRect(r, bg, s.border);
    Render2D::DrawPixelString(text, static_cast<int>(r.x + 8.0f), static_cast<int>(r.y + 6.0f), 2, s.textOnAccent);
}

void ProgressBar(UIContext& ctx, std::string_view label, float fraction,
                 UIVariant variant, bool indeterminate, float animTime) {
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, 30.0f);
    DrawBoxFromRect(r, s.trackBg, s.border);

    const ColorRGBA fillCol = (variant == UIVariant::Primary) ? s.trackFill : ResolveVariantBg(s, variant, false);
    const float innerW = std::max(0.0f, r.w - 4.0f);
    if (indeterminate) {
        const float segW = innerW * 0.28f;
        const float t = 0.5f + 0.5f * std::sin(animTime * 3.5f);
        const float segX = r.x + 2.0f + t * (innerW - segW);
        Render2D::DrawRect(static_cast<int>(segX), static_cast<int>(r.y + 2.0f),
                           static_cast<int>(segW), static_cast<int>(r.h - 4.0f), fillCol);
    } else {
        const float clamped = std::clamp(fraction, 0.0f, 1.0f);
        Render2D::DrawRect(static_cast<int>(r.x + 2.0f), static_cast<int>(r.y + 2.0f),
                           static_cast<int>(innerW * clamped), static_cast<int>(r.h - 4.0f), fillCol);
    }

    if (!label.empty()) {
        Render2D::DrawPixelString(label, static_cast<int>(r.x + 10.0f), static_cast<int>(r.y + 8.0f), 2, s.textPrimary);
    }
}

bool Card(UIContext& ctx, std::string_view id, std::string_view title,
          std::string_view subtitle, std::string_view badgeText,
          UIVariant badgeVariant, bool selected, float height) {
    const uint32_t wid = HashId(id);
    const UIRect r = ctx.Layout().Allocate(0.0f, height);
    const auto& s = ctx.GetStyle();

    const bool hovered = HitTestPointer(ctx, r);
    const bool focused = (ctx.GetFocusedId() == wid);
    ctx.RegisterFocusable(wid, r, hovered || focused);

    const ColorRGBA& bg = (hovered || selected) ? s.surfaceElevated : s.surface;
    const ColorRGBA& border = focused ? s.borderFocus : (selected ? s.primaryHover : s.border);
    DrawBoxFromRect(r, bg, border);

    Render2D::DrawPixelString(title, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 12.0f), 2, s.textPrimary);
    if (!subtitle.empty()) {
        Render2D::DrawPixelString(subtitle, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 38.0f), 1, s.textMuted);
    }
    if (!badgeText.empty()) {
        const float bw = static_cast<float>(badgeText.size()) * 6.0f + 12.0f;
        const UIRect br(r.x + r.w - bw - 12.0f, r.y + 10.0f, bw, 20.0f);
        DrawBoxFromRect(br, ResolveVariantBg(s, badgeVariant, false), border);
        Render2D::DrawPixelString(badgeText, static_cast<int>(br.x + 6.0f), static_cast<int>(br.y + 6.0f), 1, s.textOnAccent);
    }

    const auto& in = ctx.GetInput();
    const bool activated = (hovered && in.pointerJustPressed) || (focused && in.confirmPressed);
    if (activated) {
        ctx.SetFocus(wid);
        ctx.MarkConfirmSound();
    }
    return activated;
}

void NineSlicePanel(const UIRect& rect, const TextureAtlas2D& atlas,
                    std::string_view regionName, const NineSliceBorders& borders,
                    ColorRGBA tint) {
    const int32_t regIdx = atlas.FindRegion(regionName);
    if (regIdx < 0 || !atlas.GetTexture()) {
        Render2D::DrawBox(static_cast<int>(rect.x), static_cast<int>(rect.y),
                          static_cast<int>(rect.w), static_cast<int>(rect.h),
                          ColorRGBA{18, 26, 42, 225}, tint);
        return;
    }
    SpriteBatch2D::Instance().DrawNineSlice(
        atlas, static_cast<uint32_t>(regIdx), borders,
        rect.x, rect.y, rect.w, rect.h,
        tint, 0, 0);
}

// =============================================================================
// 3. ACCIONES Y FORMULARIOS
// =============================================================================

bool Button(UIContext& ctx, std::string_view label, UIVariant variant,
            bool disabled, float width, float height) {
    const uint32_t wid = HashId(label, 0x9E3779B9u);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(width, (height > 0.0f) ? height : s.controlHeight);

    const bool hovered = !disabled && HitTestPointer(ctx, r);
    const bool focused = !disabled && (ctx.GetFocusedId() == wid);
    if (!disabled) {
        ctx.RegisterFocusable(wid, r, hovered || focused);
    }

    const ColorRGBA bg = disabled ? s.disabledOverlay : ResolveVariantBg(s, variant, hovered);
    const ColorRGBA border = focused ? s.borderFocus : s.border;
    DrawBoxFromRect(r, bg, border);

    const float textW = static_cast<float>(label.size()) * 12.0f;
    const float tx = SnapToPixel(r.x + std::max(8.0f, (r.w - textW) * 0.5f));
    const float ty = SnapToPixel(r.y + (r.h - 14.0f) * 0.5f);
    Render2D::DrawPixelString(label, static_cast<int>(tx), static_cast<int>(ty), 2,
                              disabled ? s.textMuted : s.textOnAccent);

    if (disabled) return false;
    const auto& in = ctx.GetInput();
    const bool clicked = (hovered && in.pointerJustPressed) || (focused && in.confirmPressed);
    if (clicked) {
        ctx.SetFocus(wid);
        ctx.MarkConfirmSound();
    }
    return clicked;
}

bool ToggleSwitch(UIContext& ctx, std::string_view label, bool& value, bool disabled) {
    const uint32_t wid = HashId(label, 0x517CC1B7u);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, s.controlHeight);

    const bool hovered = !disabled && HitTestPointer(ctx, r);
    const bool focused = !disabled && (ctx.GetFocusedId() == wid);
    if (!disabled) {
        ctx.RegisterFocusable(wid, r, hovered || focused);
    }

    DrawBoxFromRect(r, hovered ? s.surfaceElevated : s.surface, focused ? s.borderFocus : s.border);
    Render2D::DrawPixelString(label, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 12.0f),
                              2, disabled ? s.textMuted : s.textPrimary);

    const float swW = 54.0f;
    const float swH = 24.0f;
    const UIRect swRect(r.x + r.w - swW - 12.0f, r.y + (r.h - swH) * 0.5f, swW, swH);
    DrawBoxFromRect(swRect, value ? s.success : s.trackBg, focused ? s.borderFocus : s.border);

    const float knobX = value ? (swRect.x + swW - 12.0f) : (swRect.x + 12.0f);
    const float knobY = swRect.y + swH * 0.5f;
    Render2D::DrawCircle(knobX, knobY, 8.0f, s.knobColor, 14);

    if (disabled) return false;
    const auto& in = ctx.GetInput();
    const bool toggled = (hovered && in.pointerJustPressed) ||
                         (focused && (in.confirmPressed || in.navLeft || in.navRight));
    if (toggled) {
        value = !value;
        ctx.SetFocus(wid);
        ctx.MarkConfirmSound();
        return true;
    }
    return false;
}

bool Checkbox(UIContext& ctx, std::string_view label, bool& checked, bool disabled) {
    const uint32_t wid = HashId(label, 0xA5A55A5Au);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, 34.0f);

    const bool hovered = !disabled && HitTestPointer(ctx, r);
    const bool focused = !disabled && (ctx.GetFocusedId() == wid);
    if (!disabled) {
        ctx.RegisterFocusable(wid, r, hovered || focused);
    }

    if (focused || hovered) {
        DrawBoxFromRect(r, s.surfaceElevated, focused ? s.borderFocus : s.border);
    }

    const UIRect box(r.x + 8.0f, r.y + 6.0f, 22.0f, 22.0f);
    DrawBoxFromRect(box, checked ? s.primary : s.trackBg, focused ? s.borderFocus : s.border);
    if (checked) {
        Render2D::DrawRect(static_cast<int>(box.x + 5.0f), static_cast<int>(box.y + 5.0f), 12, 12, s.knobColor);
    }
    Render2D::DrawPixelString(label, static_cast<int>(box.x + 32.0f), static_cast<int>(r.y + 10.0f),
                              2, disabled ? s.textMuted : s.textPrimary);

    if (disabled) return false;
    const auto& in = ctx.GetInput();
    const bool toggled = (hovered && in.pointerJustPressed) || (focused && in.confirmPressed);
    if (toggled) {
        checked = !checked;
        ctx.SetFocus(wid);
        ctx.MarkConfirmSound();
        return true;
    }
    return false;
}

bool RadioGroup(UIContext& ctx, std::string_view id, const std::string_view* options,
                int optionCount, int& selectedIndex, bool horizontal) {
    if (!options || optionCount <= 0) return false;
    const auto& s = ctx.GetStyle();
    bool changed = false;

    if (horizontal) {
        BeginHStack(ctx, 0.0f, 34.0f, 8.0f, 0.0f);
    }

    for (int i = 0; i < optionCount; ++i) {
        const uint32_t wid = HashId(options[i], HashId(id) + static_cast<uint32_t>(i));
        const float w = horizontal ? (static_cast<float>(options[i].size()) * 12.0f + 44.0f) : 0.0f;
        const UIRect r = ctx.Layout().Allocate(w, 32.0f);
        const bool hovered = HitTestPointer(ctx, r);
        const bool focused = (ctx.GetFocusedId() == wid);
        ctx.RegisterFocusable(wid, r, hovered || focused);

        if (focused || hovered) {
            DrawBoxFromRect(r, s.surfaceElevated, focused ? s.borderFocus : s.border);
        }

        const float cx = r.x + 16.0f;
        const float cy = r.y + r.h * 0.5f;
        Render2D::DrawCircle(cx, cy, 9.0f, s.border, 14);
        Render2D::DrawCircle(cx, cy, 7.0f, s.trackBg, 14);
        if (selectedIndex == i) {
            Render2D::DrawCircle(cx, cy, 4.5f, s.knobColor, 12);
        }
        Render2D::DrawPixelString(options[i], static_cast<int>(r.x + 32.0f), static_cast<int>(r.y + 9.0f),
                                  2, s.textPrimary);

        const auto& in = ctx.GetInput();
        if ((hovered && in.pointerJustPressed) || (focused && in.confirmPressed)) {
            if (selectedIndex != i) {
                selectedIndex = i;
                changed = true;
            }
            ctx.SetFocus(wid);
            ctx.MarkConfirmSound();
        }
    }

    if (horizontal) {
        EndStack(ctx);
    }
    return changed;
}

bool SliderFloat(UIContext& ctx, std::string_view label, float& value,
                 float minVal, float maxVal, float step, const char* fmt) {
    const uint32_t wid = HashId(label, 0x3C6EF372u);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, 44.0f);
    const float clampedMin = std::min(minVal, maxVal);
    const float clampedMax = std::max(minVal, maxVal);
    value = std::clamp(value, clampedMin, clampedMax);

    const bool hovered = HitTestPointer(ctx, r);
    const bool focused = (ctx.GetFocusedId() == wid);
    ctx.RegisterFocusable(wid, r, hovered || focused);

    DrawBoxFromRect(r, hovered ? s.surfaceElevated : s.surface, focused ? s.borderFocus : s.border);

    char valBuf[32]{};
    std::snprintf(valBuf, sizeof(valBuf), fmt ? fmt : "%.2f", value);
    Render2D::DrawPixelString(label, static_cast<int>(r.x + 10.0f), static_cast<int>(r.y + 6.0f), 2, s.textPrimary);
    const float valW = static_cast<float>(std::strlen(valBuf)) * 12.0f;
    Render2D::DrawPixelString(valBuf, static_cast<int>(r.x + r.w - valW - 10.0f), static_cast<int>(r.y + 6.0f),
                              2, s.textSecondary);

    const UIRect track(r.x + 10.0f, r.y + 28.0f, std::max(20.0f, r.w - 20.0f), 8.0f);
    DrawRectFromRect(track, s.trackBg);
    const float range = std::max(1e-5f, clampedMax - clampedMin);
    const float frac = std::clamp((value - clampedMin) / range, 0.0f, 1.0f);
    Render2D::DrawRect(static_cast<int>(track.x), static_cast<int>(track.y),
                       static_cast<int>(track.w * frac), static_cast<int>(track.h), s.trackFill);
    Render2D::DrawCircle(track.x + track.w * frac, track.y + track.h * 0.5f, 7.0f, s.knobColor, 12);

    UIWidgetStateSlot* slot = ctx.GetOrCreateStateSlot(wid);
    const auto& in = ctx.GetInput();
    if (hovered && in.pointerJustPressed && slot) {
        slot->dragging = true;
        ctx.SetFocus(wid);
    }
    if (!in.pointerActive && slot) {
        slot->dragging = false;
    }

    float newVal = value;
    if (slot && slot->dragging && in.pointerActive) {
        const float t = std::clamp((in.pointerX - track.x) / track.w, 0.0f, 1.0f);
        newVal = clampedMin + t * range;
    } else if (focused) {
        if (in.navLeft)  newVal -= step;
        if (in.navRight) newVal += step;
    }

    newVal = std::clamp(newVal, clampedMin, clampedMax);
    if (std::fabs(newVal - value) > 1e-5f) {
        value = newVal;
        return true;
    }
    return false;
}

bool SliderInt(UIContext& ctx, std::string_view label, int& value, int minVal, int maxVal, int step) {
    float f = static_cast<float>(value);
    const bool changed = SliderFloat(ctx, label, f, static_cast<float>(minVal),
                                     static_cast<float>(maxVal), static_cast<float>(step), "%.0f");
    const int rounded = std::clamp(static_cast<int>(std::lround(f)), std::min(minVal, maxVal), std::max(minVal, maxVal));
    if (rounded != value) {
        value = rounded;
        return true;
    }
    (void)changed;
    return false;
}

bool OptionSelector(UIContext& ctx, std::string_view label, const std::string_view* options,
                    int optionCount, int& selectedIndex) {
    if (!options || optionCount <= 0) return false;
    selectedIndex = std::clamp(selectedIndex, 0, optionCount - 1);

    const uint32_t wid = HashId(label, 0x27D4EB2Fu);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, s.controlHeight);

    const bool hovered = HitTestPointer(ctx, r);
    const bool focused = (ctx.GetFocusedId() == wid);
    ctx.RegisterFocusable(wid, r, hovered || focused);

    DrawBoxFromRect(r, hovered ? s.surfaceElevated : s.surface, focused ? s.borderFocus : s.border);
    Render2D::DrawPixelString(label, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 12.0f), 2, s.textPrimary);

    const UIRect leftBtn(r.x + r.w - 230.0f, r.y + 4.0f, 30.0f, r.h - 8.0f);
    const UIRect rightBtn(r.x + r.w - 38.0f, r.y + 4.0f, 30.0f, r.h - 8.0f);
    DrawBoxFromRect(leftBtn, s.secondary, s.border);
    DrawBoxFromRect(rightBtn, s.secondary, s.border);
    Render2D::DrawPixelString("<", static_cast<int>(leftBtn.x + 9.0f), static_cast<int>(leftBtn.y + 8.0f), 2, s.textPrimary);
    Render2D::DrawPixelString(">", static_cast<int>(rightBtn.x + 9.0f), static_cast<int>(rightBtn.y + 8.0f), 2, s.textPrimary);

    const std::string_view curOpt = options[selectedIndex];
    const float optW = static_cast<float>(curOpt.size()) * 12.0f;
    const float optX = leftBtn.x + leftBtn.w + std::max(4.0f, (rightBtn.x - (leftBtn.x + leftBtn.w) - optW) * 0.5f);
    Render2D::DrawPixelString(curOpt, static_cast<int>(optX), static_cast<int>(r.y + 12.0f), 2, s.textSecondary);

    const auto& in = ctx.GetInput();
    int delta = 0;
    if (in.pointerJustPressed && leftBtn.Contains(in.pointerX, in.pointerY)) delta = -1;
    else if (in.pointerJustPressed && rightBtn.Contains(in.pointerX, in.pointerY)) delta = 1;
    else if (focused && in.navLeft) delta = -1;
    else if (focused && (in.navRight || in.confirmPressed)) delta = 1;

    if (delta != 0) {
        selectedIndex = (selectedIndex + optionCount + delta) % optionCount;
        ctx.SetFocus(wid);
        ctx.MarkConfirmSound();
        return true;
    }
    return false;
}

bool Dropdown(UIContext& ctx, std::string_view label, const std::string_view* options,
              int optionCount, int& selectedIndex) {
    if (!options || optionCount <= 0) return false;
    selectedIndex = std::clamp(selectedIndex, 0, optionCount - 1);

    const uint32_t wid = HashId(label, 0x165667B1u);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, s.controlHeight);

    const bool hovered = HitTestPointer(ctx, r);
    const bool focused = (ctx.GetFocusedId() == wid);
    ctx.RegisterFocusable(wid, r, hovered || focused);

    int newIdx = selectedIndex;
    bool changed = false;
    if (ctx.ConsumeDropdownResult(wid, newIdx) && newIdx != selectedIndex) {
        selectedIndex = std::clamp(newIdx, 0, optionCount - 1);
        changed = true;
    }

    DrawBoxFromRect(r, hovered ? s.surfaceElevated : s.surface,
                    (focused || ctx.IsDropdownOpen(wid)) ? s.borderFocus : s.border);
    Render2D::DrawPixelString(label, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 12.0f), 2, s.textPrimary);

    const std::string_view curOpt = options[selectedIndex];
    const float valW = static_cast<float>(curOpt.size()) * 12.0f;
    Render2D::DrawPixelString(curOpt, static_cast<int>(r.x + r.w - valW - 34.0f), static_cast<int>(r.y + 12.0f), 2, s.textSecondary);
    Render2D::DrawPixelString("v", static_cast<int>(r.x + r.w - 22.0f), static_cast<int>(r.y + 12.0f), 2, s.textPrimary);

    const auto& in = ctx.GetInput();
    if ((hovered && in.pointerJustPressed) || (focused && in.confirmPressed)) {
        ctx.SetFocus(wid);
        ctx.OpenDropdown(wid, r, options, optionCount, selectedIndex);
        ctx.MarkConfirmSound();
    }
    return changed;
}

bool TextInput(UIContext& ctx, std::string_view label, char* buffer, size_t bufferCapacity,
               std::string_view placeholder, bool numericOnly) {
    const uint32_t wid = HashId(label, 0x85EBCA6Bu);
    const auto& s = ctx.GetStyle();
    const UIRect r = ctx.Layout().Allocate(0.0f, s.controlHeight);

    const bool hovered = HitTestPointer(ctx, r);
    const bool focused = (ctx.GetFocusedId() == wid);
    ctx.RegisterFocusable(wid, r, hovered || focused);

    DrawBoxFromRect(r, hovered ? s.surfaceElevated : s.trackBg, focused ? s.borderFocus : s.border);
    Render2D::DrawPixelString(label, static_cast<int>(r.x + 12.0f), static_cast<int>(r.y + 12.0f), 2, s.textSecondary);

    const bool hasText = (buffer && buffer[0] != '\0');
    const std::string_view shown = hasText ? std::string_view(buffer) : placeholder;
    const float textW = static_cast<float>(shown.size()) * 12.0f;
    const float tx = std::max(r.x + 180.0f, r.x + r.w - textW - 14.0f);
    Render2D::DrawPixelString(shown, static_cast<int>(tx), static_cast<int>(r.y + 12.0f),
                              2, hasText ? s.textPrimary : s.textMuted);

    const auto& in = ctx.GetInput();
    if ((hovered && in.pointerJustPressed) || (focused && in.confirmPressed)) {
        ctx.SetFocus(wid);
        ctx.RequestTextInput(wid, label, hasText ? std::string_view(buffer) : std::string_view{},
                             static_cast<int32_t>(bufferCapacity > 1u ? bufferCapacity - 1u : 32u),
                             numericOnly);
        ctx.MarkConfirmSound();
        return true;
    }
    return false;
}

// =============================================================================
// 4. NAVEGACIÓN Y FEEDBACK
// =============================================================================

bool TabBar(UIContext& ctx, std::string_view id, const std::string_view* tabs, int tabCount, int& activeTab) {
    if (!tabs || tabCount <= 0) return false;
    activeTab = std::clamp(activeTab, 0, tabCount - 1);

    const auto& s = ctx.GetStyle();
    const UIRect barRect = ctx.Layout().Allocate(0.0f, 40.0f);
    const float gap = 6.0f;
    const float tabW = SnapToPixel((barRect.w - gap * static_cast<float>(tabCount - 1)) / static_cast<float>(tabCount));
    bool changed = false;

    const auto& in = ctx.GetInput();
    if (in.tabPrevPressed) {
        activeTab = (activeTab + tabCount - 1) % tabCount;
        ctx.MarkConfirmSound();
        changed = true;
    } else if (in.tabNextPressed) {
        activeTab = (activeTab + 1) % tabCount;
        ctx.MarkConfirmSound();
        changed = true;
    }

    for (int i = 0; i < tabCount; ++i) {
        const uint32_t wid = HashId(tabs[i], HashId(id) + static_cast<uint32_t>(i));
        const UIRect tr(barRect.x + static_cast<float>(i) * (tabW + gap), barRect.y, tabW, barRect.h);
        const bool hovered = HitTestPointer(ctx, tr);
        const bool focused = (ctx.GetFocusedId() == wid);
        const bool isActive = (i == activeTab);
        ctx.RegisterFocusable(wid, tr, hovered || focused);

        const ColorRGBA bg = isActive ? s.primary : (hovered ? s.secondaryHover : s.secondary);
        const ColorRGBA border = focused ? s.borderFocus : (isActive ? s.trackFill : s.border);
        DrawBoxFromRect(tr, bg, border);

        const float tw = static_cast<float>(tabs[i].size()) * 12.0f;
        const float tx = SnapToPixel(tr.x + std::max(6.0f, (tr.w - tw) * 0.5f));
        Render2D::DrawPixelString(tabs[i], static_cast<int>(tx), static_cast<int>(tr.y + 13.0f), 2,
                                  isActive ? s.textOnAccent : s.textPrimary);

        if ((hovered && in.pointerJustPressed) || (focused && in.confirmPressed)) {
            if (activeTab != i) {
                activeTab = i;
                changed = true;
            }
            ctx.SetFocus(wid);
            ctx.MarkConfirmSound();
        }
    }
    return changed;
}

void Tooltip(UIContext& ctx, std::string_view text) {
    if (text.empty() || !ctx.IsLastWidgetHoveredOrFocused()) return;
    const UIRect& r = ctx.GetLastWidgetRect();
    ctx.SetDeferredTooltip(r.x, r.y, text);
}

} // namespace Neleo::UI
