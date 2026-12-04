#include "Scene/HUDOverlay.hpp"
#include "Scene/SceneManager.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/Color.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/StackString.hpp"

namespace Neleo {

void HUDOverlay::Render(const InputManager& input, float fps) {
    NELEO_PROFILE_SCOPE(ProfileZone::Render2D);

    ColorRGBA borderColor = (input.GetFlashTimer() > 0.0f || input.IsButtonHeld())
                            ? ColorRGBA{0, 255, 120, 255}
                            : ColorRGBA{0, 200, 240, 255};

    Render2D::DrawBox(30, 30, 740, 168, ColorRGBA{10, 20, 35, 230}, borderColor);

    ColorRGBA ledColor = (input.GetFlashTimer() > 0.0f || input.IsButtonHeld())
                         ? ColorRGBA{0, 255, 120, 255}
                         : ColorRGBA{30, 80, 140, 255};
    Render2D::DrawRect(50, 48, 24, 24, ledColor);

    const bool fpsLimited = SceneManager::Instance().IsFPSLimitEnabled();
    StackString<128> titleStr;
    titleStr.Format(NELEO_LOC_CSTR("hud.title"),
                    static_cast<int>(fps + 0.5f),
                    fpsLimited ? NELEO_LOC_CSTR("hud.vsync") : NELEO_LOC_CSTR("hud.uncapped"));
    Render2D::DrawPixelString(titleStr.string_view(), 86, 50, 2, ColorRGBA::Yellow());

    StackString<128> countStr;
    countStr.Format(NELEO_LOC_CSTR("hud.presses"), input.GetButtonPressCount());
    Render2D::DrawPixelString(countStr.string_view(), 50, 84, 2, ColorRGBA{0, 230, 255, 255});

    StackString<128> lastStr;
    lastStr.Format(NELEO_LOC_CSTR("hud.last_input"), input.GetLastButtonName().c_str());
    Render2D::DrawPixelString(lastStr.string_view(), 340, 84, 2, ColorRGBA::White());

    Render2D::DrawPixelString(NELEO_LOC("hud.touch_hint"), 50, 114, 2, ColorRGBA{180, 180, 180, 255});

    const auto& prof = EngineProfiler::Instance();
    const uint32_t tierIdx = static_cast<uint32_t>(EngineConfig::Instance().graphics.qualityTier);
    StackString<128> passStr;
    passStr.Format("T%u SHD:%.2f Z:%.2f PBR:%.2f SKY:%.2f HDR:%.2f 2D:%.2f",
                   tierIdx,
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::ShadowPass) * 0.001f),
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::DepthPrePass) * 0.001f),
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::OpaquePBR) * 0.001f),
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::SkyboxWater) * 0.001f),
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::PostFX) * 0.001f),
                   static_cast<double>(prof.GetSmoothedUs(ProfileZone::Render2D) * 0.001f));
    Render2D::DrawPixelString(passStr.string_view(), 50, 142, 2, ColorRGBA{140, 240, 200, 255});
}

} // namespace Neleo
