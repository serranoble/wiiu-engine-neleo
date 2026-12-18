#pragma once

/**
 * @file UIStyle.hpp
 * @ingroup engine_graphics
 * @brief Tokens de diseño, variantes semánticas y presets de tema para Neleo::UI.
 */

#include "Graphics/Color.hpp"
#include <cstdint>

namespace Neleo::UI {

/**
 * @brief Variantes semánticas de color para botones, badges y notificaciones.
 */
enum class UIVariant : uint8_t {
    Primary   = 0,
    Secondary = 1,
    Success   = 2,
    Warning   = 3,
    Danger    = 4,
    Ghost     = 5
};

/**
 * @brief Alineación dentro de celdas o contenedores de layout.
 */
enum class UIAlign : uint8_t {
    Start   = 0,
    Center  = 1,
    End     = 2,
    Stretch = 3
};

/**
 * @brief Presets de paleta visual integrados en el motor.
 */
enum class UIThemePreset : uint8_t {
    DarkNeon     = 0,
    LightClean   = 1,
    HighContrast = 2
};

/**
 * @brief Tokens de diseño POD (Zero-Alloc) que definen colores y métricas de UI.
 */
struct UIStyleTokens {
    ColorRGBA surface{14, 20, 32, 232};
    ColorRGBA surfaceElevated{22, 32, 50, 244};
    ColorRGBA surfaceHeader{18, 26, 44, 245};
    ColorRGBA border{0, 200, 240, 160};
    ColorRGBA borderFocus{255, 220, 0, 255};

    ColorRGBA primary{24, 96, 156, 240};
    ColorRGBA primaryHover{38, 132, 208, 250};
    ColorRGBA secondary{28, 38, 58, 235};
    ColorRGBA secondaryHover{48, 66, 98, 245};
    ColorRGBA success{25, 118, 68, 240};
    ColorRGBA warning{175, 120, 20, 240};
    ColorRGBA danger{165, 34, 44, 240};
    ColorRGBA dangerHover{212, 52, 64, 250};

    ColorRGBA textPrimary{255, 255, 255, 255};
    ColorRGBA textSecondary{180, 215, 245, 245};
    ColorRGBA textMuted{135, 152, 175, 225};
    ColorRGBA textOnAccent{255, 255, 255, 255};

    ColorRGBA trackBg{10, 16, 28, 235};
    ColorRGBA trackFill{0, 195, 245, 245};
    ColorRGBA knobColor{255, 225, 40, 255};
    ColorRGBA disabledOverlay{40, 46, 58, 180};

    float padding{12.0f};
    float gap{8.0f};
    float controlHeight{38.0f};
    float borderWidth{2.0f};
    float focusBorderWidth{3.0f};
    float scrollbarWidth{10.0f};
};

/**
 * @brief Devuelve la paleta de tokens correspondiente a un preset predefinido.
 * @param preset Identificador del preset de tema.
 * @return Referencia constante de duración estática al estilo seleccionado.
 */
[[nodiscard]] inline const UIStyleTokens& GetPresetStyle(UIThemePreset preset) noexcept {
    static const UIStyleTokens kDarkNeon{};

    static const UIStyleTokens kLightClean = []() {
        UIStyleTokens s{};
        s.surface         = ColorRGBA{236, 241, 248, 244};
        s.surfaceElevated = ColorRGBA{250, 252, 255, 250};
        s.surfaceHeader   = ColorRGBA{218, 228, 242, 248};
        s.border          = ColorRGBA{70, 115, 175, 210};
        s.borderFocus     = ColorRGBA{225, 120, 0, 255};
        s.primary         = ColorRGBA{32, 112, 204, 245};
        s.primaryHover    = ColorRGBA{52, 136, 232, 255};
        s.secondary       = ColorRGBA{204, 214, 228, 245};
        s.secondaryHover  = ColorRGBA{182, 196, 216, 250};
        s.success         = ColorRGBA{30, 148, 82, 245};
        s.warning         = ColorRGBA{204, 136, 18, 245};
        s.danger          = ColorRGBA{196, 44, 54, 245};
        s.dangerHover     = ColorRGBA{224, 62, 72, 255};
        s.textPrimary     = ColorRGBA{20, 28, 42, 255};
        s.textSecondary   = ColorRGBA{48, 66, 94, 245};
        s.textMuted       = ColorRGBA{95, 110, 132, 230};
        s.textOnAccent    = ColorRGBA{255, 255, 255, 255};
        s.trackBg         = ColorRGBA{188, 198, 214, 245};
        s.trackFill       = ColorRGBA{32, 124, 224, 255};
        s.knobColor       = ColorRGBA{255, 255, 255, 255};
        s.disabledOverlay = ColorRGBA{165, 174, 188, 185};
        return s;
    }();

    static const UIStyleTokens kHighContrast = []() {
        UIStyleTokens s{};
        s.surface         = ColorRGBA{0, 0, 0, 248};
        s.surfaceElevated = ColorRGBA{14, 14, 14, 252};
        s.surfaceHeader   = ColorRGBA{24, 24, 24, 252};
        s.border          = ColorRGBA{255, 255, 255, 255};
        s.borderFocus     = ColorRGBA{255, 255, 0, 255};
        s.primary         = ColorRGBA{0, 110, 220, 255};
        s.primaryHover    = ColorRGBA{0, 148, 255, 255};
        s.secondary       = ColorRGBA{32, 32, 32, 255};
        s.secondaryHover  = ColorRGBA{64, 64, 64, 255};
        s.success         = ColorRGBA{0, 168, 68, 255};
        s.warning         = ColorRGBA{225, 165, 0, 255};
        s.danger          = ColorRGBA{215, 24, 24, 255};
        s.dangerHover     = ColorRGBA{250, 48, 48, 255};
        s.textPrimary     = ColorRGBA{255, 255, 255, 255};
        s.textSecondary   = ColorRGBA{255, 255, 0, 255};
        s.textMuted       = ColorRGBA{205, 205, 205, 255};
        s.textOnAccent    = ColorRGBA{255, 255, 255, 255};
        s.trackBg         = ColorRGBA{28, 28, 28, 255};
        s.trackFill       = ColorRGBA{0, 255, 255, 255};
        s.knobColor       = ColorRGBA{255, 255, 0, 255};
        s.disabledOverlay = ColorRGBA{75, 75, 75, 210};
        s.borderWidth     = 2.0f;
        s.focusBorderWidth = 4.0f;
        return s;
    }();

    switch (preset) {
        case UIThemePreset::LightClean:   return kLightClean;
        case UIThemePreset::HighContrast: return kHighContrast;
        case UIThemePreset::DarkNeon:
        default:                          return kDarkNeon;
    }
}

} // namespace Neleo::UI
