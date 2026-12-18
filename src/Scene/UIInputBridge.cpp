#include "Scene/UIInputBridge.hpp"
#include "Input/InputManager.hpp"
#include "Input/SoftwareKeyboard.hpp"
#include "Audio/AudioManager.hpp"

namespace Neleo {

UI::UIInputFrame BuildUIInputFrame(float dt) noexcept {
    static bool s_prevTouchActive = false;
    static bool s_prevStickUp = false;
    static bool s_prevStickDown = false;
    static bool s_prevStickLeft = false;
    static bool s_prevStickRight = false;

    UI::UIInputFrame frame{};
    frame.dt = (dt > 0.0f) ? dt : (1.0f / 60.0f);

    const auto& touch = InputManager::Instance().GetTouchState();
    frame.pointerActive = touch.active;
    frame.pointerJustPressed = touch.justPressed;
    frame.pointerJustReleased = (!touch.active && s_prevTouchActive);
    frame.pointerX = touch.x;
    frame.pointerY = touch.y;
    s_prevTouchActive = touch.active;

    bool stickUp = false;
    bool stickDown = false;
    bool stickLeft = false;
    bool stickRight = false;

    for (size_t p = 0u; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;

        if (pad.WasJustPressed(VirtualButton::DPadUp))    frame.navUp = true;
        if (pad.WasJustPressed(VirtualButton::DPadDown))  frame.navDown = true;
        if (pad.WasJustPressed(VirtualButton::DPadLeft))  frame.navLeft = true;
        if (pad.WasJustPressed(VirtualButton::DPadRight)) frame.navRight = true;

        if ((pad.buttonsHold & static_cast<uint32_t>(VirtualButton::DPadUp)) != 0u)    frame.navUpHold = true;
        if ((pad.buttonsHold & static_cast<uint32_t>(VirtualButton::DPadDown)) != 0u)  frame.navDownHold = true;
        if ((pad.buttonsHold & static_cast<uint32_t>(VirtualButton::DPadLeft)) != 0u)  frame.navLeftHold = true;
        if ((pad.buttonsHold & static_cast<uint32_t>(VirtualButton::DPadRight)) != 0u) frame.navRightHold = true;

        if (pad.leftStick.y > 0.55f)  { stickUp = true; frame.navUpHold = true; }
        if (pad.leftStick.y < -0.55f) { stickDown = true; frame.navDownHold = true; }
        if (pad.leftStick.x < -0.55f) { stickLeft = true; frame.navLeftHold = true; }
        if (pad.leftStick.x > 0.55f)  { stickRight = true; frame.navRightHold = true; }

        if (pad.WasJustPressed(VirtualButton::A) || pad.WasJustPressed(VirtualButton::Plus)) {
            frame.confirmPressed = true;
        }
        if (pad.WasJustPressed(VirtualButton::B)) {
            frame.cancelPressed = true;
        }
        if (pad.WasJustPressed(VirtualButton::L)) {
            frame.tabPrevPressed = true;
        }
        if (pad.WasJustPressed(VirtualButton::R)) {
            frame.tabNextPressed = true;
        }
    }

    if (stickUp && !s_prevStickUp)       frame.navUp = true;
    if (stickDown && !s_prevStickDown)   frame.navDown = true;
    if (stickLeft && !s_prevStickLeft)   frame.navLeft = true;
    if (stickRight && !s_prevStickRight) frame.navRight = true;

    s_prevStickUp = stickUp;
    s_prevStickDown = stickDown;
    s_prevStickLeft = stickLeft;
    s_prevStickRight = stickRight;

    return frame;
}

void DispatchUIFrameSideEffects(UI::UIContext& ctx,
                                char* activeTextBuffer,
                                size_t activeTextCapacity) noexcept {
    if (ctx.ConsumeNavSoundFlag() || ctx.ConsumeConfirmSoundFlag()) {
        AudioManager::Instance().PlayClick();
    }

    const auto& req = ctx.GetTextInputRequest();
    if (req.requested) {
        if (activeTextBuffer && activeTextCapacity > 1u) {
            SoftwareKeyboard::Show(
                req.hint,
                req.initialText,
                activeTextBuffer,
                activeTextCapacity,
                req.numericOnly ? KeyboardInputMode::IPv4 : KeyboardInputMode::FullText,
                req.maxLength);
        }
        ctx.ClearTextInputRequest();
    }
}

} // namespace Neleo
