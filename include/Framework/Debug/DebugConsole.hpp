#pragma once

/**
 * @file DebugConsole.hpp
 * @ingroup engine_framework
 * @brief Consola de depuración in-game Zero-Alloc conectada a CVarRegistry.
 */

#include "Core/StackString.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Consola de depuración in-game Zero-Alloc.
 *
 * - Historial circular de 16 lineas (`StackString<128>`) sin asignaciones dinamicas en heap.
 * - Linea de entrada editable conectada a `CVarRegistry::ExecuteCommand`.
 * - Apertura universal con tecla `º`/`~` (Windows) o combo `ZL + ZR + Minus` (GamePad/XInput).
 * - En Wii U (o boton A en mando) abre `SoftwareKeyboard::Show` para ingresar comandos.
 */
class DebugConsole {
public:
    static constexpr size_t MAX_HISTORY_LINES = 16u; ///< Máximo de líneas visibles en el historial circular.
    static constexpr size_t MAX_CMD_HISTORY   = 8u;  ///< Máximo de comandos recordados en el historial de entrada.
    static constexpr size_t LINE_CAP          = 128u; ///< Capacidad máxima en caracteres por línea.

    /**
     * @brief Obtiene la instancia única de la consola de depuración.
     * @return Referencia al singleton DebugConsole.
     */
    static DebugConsole& Instance() noexcept;

    DebugConsole(const DebugConsole&) = delete;
    DebugConsole& operator=(const DebugConsole&) = delete;
    DebugConsole(DebugConsole&&) = delete;
    DebugConsole& operator=(DebugConsole&&) = delete;

    /**
     * @brief Inicializa la consola y limpia sus búferes internos.
     */
    void Initialize() noexcept;

    /**
     * @brief Libera o reinicia el estado de la consola al cerrar el motor.
     */
    void Shutdown() noexcept;

    /**
     * @brief Abre o cierra la consola de depuración.
     * @param open true para abrir la consola, false para cerrarla.
     */
    void SetOpen(bool open) noexcept;

    /**
     * @brief Alterna el estado de apertura de la consola.
     */
    void Toggle() noexcept { SetOpen(!m_isOpen); }

    /**
     * @brief Indica si la consola está actualmente abierta.
     * @return true si la consola está visible y activa.
     */
    [[nodiscard]] bool IsOpen() const noexcept { return m_isOpen; }

    /**
     * @brief Actualiza la entrada de texto, historial y temporizador de cursor.
     * @param realDt Tiempo real transcurrido desde el cuadro anterior en segundos.
     */
    void Update(float realDt) noexcept;

    /**
     * @brief Renderiza la interfaz superpuesta de la consola si está abierta.
     */
    void Render() const noexcept;

    /**
     * @brief Agrega una línea de texto al historial circular de salida.
     * @param text Texto a registrar en la consola.
     */
    void PushLine(std::string_view text) noexcept;

    /**
     * @brief Limpia todas las líneas del historial de salida.
     */
    void ClearLog() noexcept;

    /**
     * @brief Envía una línea de comando para su ejecución en CVarRegistry.
     * @param commandLine Cadena del comando y sus argumentos.
     * @return true si el comando se ejecutó correctamente.
     */
    bool SubmitCommand(std::string_view commandLine) noexcept;

    /**
     * @brief Reemplaza el contenido actual de la línea de entrada.
     * @param text Nuevo texto para la línea de entrada.
     */
    void SetInputLine(std::string_view text) noexcept;

    /**
     * @brief Obtiene el texto actual de la línea de entrada.
     * @return Vista de solo lectura sobre la línea de entrada.
     */
    [[nodiscard]] std::string_view GetInputLine() const noexcept { return m_inputLine.string_view(); }

    /**
     * @brief Obtiene la cantidad de líneas almacenadas en el historial visible.
     * @return Número de líneas disponibles.
     */
    [[nodiscard]] size_t GetLogLineCount() const noexcept { return m_logCount; }
    /**
     * @brief Retorna la línea de historial ordenada cronológicamente (0 = más antigua visible).
     * @param chronologicalIndex Índice cronológico de la línea.
     * @return Vista de texto de la línea solicitada.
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
