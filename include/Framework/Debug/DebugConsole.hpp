#pragma once

/**
 * @file DebugConsole.hpp
 * @ingroup engine_framework
 * @brief Declaraciones públicas de DebugConsole.
 */

#include "Core/StackString.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief [Fase 4a - Jason Gregory Cap. 10.4] Consola de Depuracion In-Game Zero-Alloc.
 *
 * - Historial circular de 16 lineas (`StackString<128>`) sin asignaciones dinamicas en heap.
 * - Linea de entrada editable conectada a `CVarRegistry::ExecuteCommand`.
 * - Apertura universal con tecla `º`/`~` (Windows) o combo `ZL + ZR + Minus` (GamePad/XInput).
 * - En Wii U (o boton A en mando) abre `SoftwareKeyboard::Show` para ingresar comandos.
 */
class DebugConsole {
public:
    static constexpr size_t MAX_HISTORY_LINES = 16u;
    static constexpr size_t MAX_CMD_HISTORY   = 8u;
    static constexpr size_t LINE_CAP          = 128u;

    static DebugConsole& Instance() noexcept;

    DebugConsole(const DebugConsole&) = delete;
    DebugConsole& operator=(const DebugConsole&) = delete;
    DebugConsole(DebugConsole&&) = delete;
    DebugConsole& operator=(DebugConsole&&) = delete;

    void Initialize() noexcept;
    void Shutdown() noexcept;

    void SetOpen(bool open) noexcept;
    void Toggle() noexcept { SetOpen(!m_isOpen); }
    [[nodiscard]] bool IsOpen() const noexcept { return m_isOpen; }

    void Update(float realDt) noexcept;
    void Render() const noexcept;

    void PushLine(std::string_view text) noexcept;
    void ClearLog() noexcept;
    bool SubmitCommand(std::string_view commandLine) noexcept;

    void SetInputLine(std::string_view text) noexcept;
    [[nodiscard]] std::string_view GetInputLine() const noexcept { return m_inputLine.string_view(); }

    [[nodiscard]] size_t GetLogLineCount() const noexcept { return m_logCount; }
    /**
     * @brief Retorna la linea de historial ordenada cronologicamente (0 = mas antigua visible).
     */
    [[nodiscard]] std::string_view GetLogLine(size_t chronologicalIndex) const noexcept;

private:
    DebugConsole() noexcept = default;
    ~DebugConsole() = default;

    void PushCommandHistory(std::string_view cmd) noexcept;
    void RecallCommandHistory(int delta) noexcept;
    void AppendInputChar(char ch) noexcept;
    void BackspaceInputChar() noexcept;

    std::array<StackString<LINE_CAP>, MAX_HISTORY_LINES> m_logLines{};
    size_t m_logHead{0u};
    size_t m_logCount{0u};

    std::array<StackString<LINE_CAP>, MAX_CMD_HISTORY> m_cmdHistory{};
    size_t m_cmdHistHead{0u};
    size_t m_cmdHistCount{0u};
    int m_cmdHistCursor{-1};

    StackString<LINE_CAP> m_inputLine{};
    float m_cursorBlinkTimer{0.0f};
    bool m_isOpen{false};
    bool m_initialized{false};
};

} // namespace Neleo
