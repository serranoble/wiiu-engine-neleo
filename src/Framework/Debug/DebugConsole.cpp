#include "Framework/Debug/DebugConsole.hpp"
#include "Core/Config/CVarRegistry.hpp"
#include "Graphics/Color.hpp"
#include "Graphics/Render2D.hpp"
#include "Input/ActionMapping.hpp"
#include "Input/InputManager.hpp"
#include "Input/SoftwareKeyboard.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Neleo {

namespace {

std::string_view TrimView(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1u);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1u);
    }
    return sv;
}

} // namespace

DebugConsole& DebugConsole::Instance() noexcept {
    static DebugConsole s_instance;
    return s_instance;
}

void DebugConsole::Initialize() noexcept {
    if (m_initialized) return;
    m_initialized = true;
    ClearLog();
    m_cmdHistHead = 0u;
    m_cmdHistCount = 0u;
    m_cmdHistCursor = -1;
    m_inputLine.Clear();
    m_isOpen = false;
    m_cursorBlinkTimer = 0.0f;

    PushLine("NELEO DEBUG CONSOLE (Fase 4a - Cap. 10.4)");
    PushLine("Comandos: list | get/set/toggle <cvar> | cam.free | sys.pause | sys.step | sys.screenshot | clear");
}

void DebugConsole::Shutdown() noexcept {
    SetOpen(false);
    m_inputLine.Clear();
    m_initialized = false;
}

void DebugConsole::SetOpen(bool open) noexcept {
    if (m_isOpen == open) return;
    m_isOpen = open;
    m_cmdHistCursor = -1;

    auto& input = InputManager::Instance();
    input.SetDebugTextCapture(open);
    if (open) {
        input.GetContextStack().PushContext(InputContext::DebugConsole, 200u, true);
    } else {
        input.GetContextStack().RemoveContext(InputContext::DebugConsole);
    }
}

void DebugConsole::ClearLog() noexcept {
    for (auto& line : m_logLines) {
        line.Clear();
    }
    m_logHead = 0u;
    m_logCount = 0u;
}

void DebugConsole::PushLine(std::string_view text) noexcept {
    if (text.empty()) return;

    size_t writeIdx = 0u;
    if (m_logCount < MAX_HISTORY_LINES) {
        writeIdx = (m_logHead + m_logCount) % MAX_HISTORY_LINES;
        ++m_logCount;
    } else {
        writeIdx = m_logHead;
        m_logHead = (m_logHead + 1u) % MAX_HISTORY_LINES;
    }

    m_logLines[writeIdx].Format("%.*s", static_cast<int>(text.size()), text.data());
}

std::string_view DebugConsole::GetLogLine(size_t chronologicalIndex) const noexcept {
    if (chronologicalIndex >= m_logCount) return {};
    const size_t idx = (m_logHead + chronologicalIndex) % MAX_HISTORY_LINES;
    return m_logLines[idx].string_view();
}

void DebugConsole::SetInputLine(std::string_view text) noexcept {
    if (text.empty()) {
        m_inputLine.Clear();
        return;
    }
    m_inputLine.Format("%.*s", static_cast<int>(text.size()), text.data());
}

void DebugConsole::AppendInputChar(char ch) noexcept {
    if (ch < 0x20 || ch > 0x7E) return;
    const size_t curLen = m_inputLine.length();
    if (curLen + 1u >= LINE_CAP) return;

    char tmp[LINE_CAP]{};
    std::memcpy(tmp, m_inputLine.data(), curLen);
    tmp[curLen] = ch;
    tmp[curLen + 1u] = '\0';
    m_inputLine.Set(tmp);
}

void DebugConsole::BackspaceInputChar() noexcept {
    const size_t curLen = m_inputLine.length();
    if (curLen == 0u) return;

    char tmp[LINE_CAP]{};
    std::memcpy(tmp, m_inputLine.data(), curLen - 1u);
    tmp[curLen - 1u] = '\0';
    m_inputLine.Set(tmp);
}

void DebugConsole::PushCommandHistory(std::string_view cmd) noexcept {
    if (cmd.empty()) return;
    size_t writeIdx = 0u;
    if (m_cmdHistCount < MAX_CMD_HISTORY) {
        writeIdx = (m_cmdHistHead + m_cmdHistCount) % MAX_CMD_HISTORY;
        ++m_cmdHistCount;
    } else {
        writeIdx = m_cmdHistHead;
        m_cmdHistHead = (m_cmdHistHead + 1u) % MAX_CMD_HISTORY;
    }
    m_cmdHistory[writeIdx].Format("%.*s", static_cast<int>(cmd.size()), cmd.data());
}

void DebugConsole::RecallCommandHistory(int delta) noexcept {
    if (m_cmdHistCount == 0u) return;
    if (delta < 0) {
        if (m_cmdHistCursor < 0) {
            m_cmdHistCursor = static_cast<int>(m_cmdHistCount) - 1;
        } else if (m_cmdHistCursor > 0) {
            --m_cmdHistCursor;
        }
    } else if (delta > 0) {
        if (m_cmdHistCursor < 0) return;
        if (m_cmdHistCursor + 1 < static_cast<int>(m_cmdHistCount)) {
            ++m_cmdHistCursor;
        } else {
            m_cmdHistCursor = -1;
            m_inputLine.Clear();
            return;
        }
    }

    if (m_cmdHistCursor >= 0 && static_cast<size_t>(m_cmdHistCursor) < m_cmdHistCount) {
        const size_t idx = (m_cmdHistHead + static_cast<size_t>(m_cmdHistCursor)) % MAX_CMD_HISTORY;
        m_inputLine = m_cmdHistory[idx];
    }
}

bool DebugConsole::SubmitCommand(std::string_view commandLine) noexcept {
    const std::string_view trimmed = TrimView(commandLine);
    if (trimmed.empty()) return false;

    StackString<LINE_CAP> echo{};
    echo.Format("> %.*s", static_cast<int>(trimmed.size()), trimmed.data());
    PushLine(echo.string_view());
    PushCommandHistory(trimmed);
    m_cmdHistCursor = -1;

    if (trimmed == "clear") {
        ClearLog();
        return true;
    }
    if (trimmed == "help") {
        PushLine("Comandos: list | get/set/toggle/reset <cvar> | clear | help");
        PushLine("Atajos: cam.free | sys.pause | sys.step | sys.screenshot");
        return true;
    }

    std::string_view effectiveCmd = trimmed;
    if (trimmed == "cam.free") {
        effectiveCmd = "toggle cam.free";
    } else if (trimmed == "sys.pause") {
        effectiveCmd = "toggle sys.pause";
    } else if (trimmed == "sys.step") {
        effectiveCmd = "set sys.step 1";
    } else if (trimmed == "sys.screenshot") {
        effectiveCmd = "set sys.screenshot 1";
    }

    StackString<256> response{};
    const bool ok = CVarRegistry::Instance().ExecuteCommand(effectiveCmd, response);
    if (!response.empty()) {
        PushLine(response.string_view());
    }
    return ok;
}

void DebugConsole::Update(float realDt) noexcept {
    auto& input = InputManager::Instance();
    if (input.WasConsoleToggleRequested()) {
        input.ConsumeConsoleToggleRequest();
        Toggle();
        input.ClearFrameTriggers();
        return;
    }

    if (!m_isOpen) return;

    m_cursorBlinkTimer += std::max(0.0f, realDt);

    // 1. Entrada por teclado fisico (Win32 WM_CHAR + teclas de edicion)
    const auto& textIn = input.GetDebugTextInput();
    for (uint8_t i = 0u; i < textIn.charCount; ++i) {
        AppendInputChar(textIn.chars[i]);
    }
    if (textIn.backspacePressed) {
        BackspaceInputChar();
    }
    if (textIn.upPressed) {
        RecallCommandHistory(-1);
    }
    if (textIn.downPressed) {
        RecallCommandHistory(1);
    }
    if (textIn.enterPressed) {
        if (!m_inputLine.empty()) {
            SubmitCommand(m_inputLine.string_view());
            m_inputLine.Clear();
        }
    }
    if (textIn.escapePressed) {
        SetOpen(false);
        input.ClearFrameTriggers();
        return;
    }

    // 2. Navegacion y entrada con GamePad / SoftwareKeyboard (Wii U + XInput)
    const auto& pad = input.GetGamepad(0);
    if (pad.WasJustPressed(VirtualButton::DPadUp)) {
        RecallCommandHistory(-1);
    } else if (pad.WasJustPressed(VirtualButton::DPadDown)) {
        RecallCommandHistory(1);
    }

    if (pad.WasJustPressed(VirtualButton::Y) || pad.WasJustPressed(VirtualButton::X)) {
        char kbBuf[LINE_CAP]{};
        if (SoftwareKeyboard::Show("Consola Neleo (CVar / Comando)",
                                   m_inputLine.empty() ? nullptr : m_inputLine.c_str(),
                                   kbBuf, sizeof(kbBuf),
                                   KeyboardInputMode::FullText,
                                   static_cast<int32_t>(LINE_CAP - 1u))) {
            SetInputLine(kbBuf);
            if (!m_inputLine.empty()) {
                SubmitCommand(m_inputLine.string_view());
                m_inputLine.Clear();
            }
        }
    } else if (pad.WasJustPressed(VirtualButton::A)) {
        if (!m_inputLine.empty()) {
            SubmitCommand(m_inputLine.string_view());
            m_inputLine.Clear();
        } else {
            char kbBuf[LINE_CAP]{};
            if (SoftwareKeyboard::Show("Consola Neleo (CVar / Comando)",
                                       nullptr,
                                       kbBuf, sizeof(kbBuf),
                                       KeyboardInputMode::FullText,
                                       static_cast<int32_t>(LINE_CAP - 1u))) {
                SetInputLine(kbBuf);
                if (!m_inputLine.empty()) {
                    SubmitCommand(m_inputLine.string_view());
                    m_inputLine.Clear();
                }
            }
        }
    } else if (pad.WasJustPressed(VirtualButton::B)) {
        SetOpen(false);
        input.ClearFrameTriggers();
        return;
    }

    input.ClearFrameTriggers();
}

void DebugConsole::Render() const noexcept {
    if (!m_isOpen) return;

    constexpr int kPanelX = 24;
    constexpr int kPanelY = 18;
    constexpr int kPanelW = 1232;
    constexpr int kPanelH = 382;
    constexpr int kRowStep = 18;

    Render2D::Begin();

    // Fondo semi-transparente con borde cian
    Render2D::DrawBox(kPanelX, kPanelY, kPanelW, kPanelH,
                      ColorRGBA{8, 12, 22, 236}, ColorRGBA{0, 220, 255, 255});
    Render2D::DrawBox(kPanelX, kPanelY, kPanelW, 28,
                      ColorRGBA{14, 28, 48, 250}, ColorRGBA{0, 220, 255, 255});
    Render2D::DrawPixelString("NELEO CONSOLE  [o/~] o [ZL+ZR+-] Cerrar | [A/X] Teclado | [F12] TGA",
                              kPanelX + 14, kPanelY + 8, 2, ColorRGBA{255, 220, 60, 255});

    // Historial circular (hasta 16 lineas)
    int curY = kPanelY + 38;
    for (size_t i = 0u; i < m_logCount; ++i) {
        const std::string_view line = GetLogLine(i);
        ColorRGBA color{215, 232, 250, 255};
        if (!line.empty() && line.front() == '>') {
            color = ColorRGBA{120, 255, 160, 255};
        } else if (line.rfind("ERR", 0u) == 0u) {
            color = ColorRGBA{255, 110, 110, 255};
        } else if (line.rfind("OK", 0u) == 0u) {
            color = ColorRGBA{120, 240, 255, 255};
        }
        Render2D::DrawPixelString(line, kPanelX + 16, curY, 2, color);
        curY += kRowStep;
    }

    // Linea de entrada inferior con cursor parpadeante
    constexpr int kInputY = kPanelY + kPanelH - 42;
    Render2D::DrawBox(kPanelX + 12, kInputY, kPanelW - 24, 30,
                      ColorRGBA{4, 8, 16, 255}, ColorRGBA{255, 215, 0, 255});

    const bool showCursor = (static_cast<int>(m_cursorBlinkTimer * 2.5f) & 1) == 0;
    StackString<LINE_CAP + 8> promptLine{};
    promptLine.Format("> %s%s", m_inputLine.c_str(), showCursor ? "_" : "");
    Render2D::DrawPixelString(promptLine.string_view(), kPanelX + 22, kInputY + 8, 2, ColorRGBA::White());

    Render2D::End();
}

} // namespace Neleo
