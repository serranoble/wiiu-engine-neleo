#pragma once

/**
 * @file StackString.hpp
 * @ingroup engine_core
 * @brief Cadena de caracteres de capacidad fija asignada en pila sin heap.
 */

#include <cstddef>
#include <cstdio>
#include <cstdarg>
#include <string_view>

namespace Neleo {

/**
 * @brief Cadena de caracteres en memoria de pila (Stack-Allocated String) de tamaño fijo.
 *
 * Cumple con la regla de cero asignaciones dinámicas en el hot path para formateo seguro
 * y eficiente de textos y telemetría de HUD.
 *
 * @tparam Capacity Capacidad máxima en bytes incluyendo el carácter nulo terminador.
 */
template <size_t Capacity = 256>
class StackString {
    static_assert(Capacity > 0, "StackString capacity must be greater than zero");

public:
    /// @brief Construye una cadena vacía terminada en nulo.
    constexpr StackString() noexcept {
        m_buffer[0] = '\0';
    }

    /**
     * @brief Construye la cadena copiando un literal o cadena C hasta Capacity - 1 caracteres.
     * @param str Cadena C terminada en nulo (puede ser nullptr).
     */
    StackString(const char* str) noexcept {
        Set(str);
    }

    /// @brief Vacía la cadena dejando el terminador nulo en la posición 0.
    void Clear() noexcept {
        m_buffer[0] = '\0';
        m_length = 0;
    }

#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    /**
     * @brief Formatea texto estilo printf dentro del búfer fijo sin asignaciones dinámicas.
     * @param fmt Cadena de formato estilo printf.
     * @return Número de caracteres escritos en el búfer (sin contar el terminador nulo).
     */
    int Format(const char* fmt, ...) noexcept {
        if (!fmt) {
            Clear();
            return 0;
        }

        va_list args;
        va_start(args, fmt);
        int written = std::vsnprintf(m_buffer, Capacity, fmt, args);
        va_end(args);

        if (written < 0) {
            m_buffer[0] = '\0';
            m_length = 0;
            return 0;
        }

        m_length = (static_cast<size_t>(written) >= Capacity) ? (Capacity - 1) : static_cast<size_t>(written);
        m_buffer[m_length] = '\0';
        return static_cast<int>(m_length);
    }

    /**
     * @brief Asigna el contenido de una cadena C truncando de forma segura si excede la capacidad.
     * @param str Cadena C terminada en nulo (si es nullptr, limpia la cadena).
     */
    void Set(const char* str) noexcept {
        if (!str) {
            Clear();
            return;
        }
        size_t i = 0;
        while (i + 1 < Capacity && str[i] != '\0') {
            m_buffer[i] = str[i];
            ++i;
        }
        m_buffer[i] = '\0';
        m_length = i;
    }

    /// @brief Devuelve un puntero a la cadena C terminada en nulo.
    /// @return Puntero constante al búfer interno.
    [[nodiscard]] const char* c_str() const noexcept { return m_buffer; }

    /// @brief Devuelve un puntero constante al búfer interno.
    /// @return Puntero constante al búfer interno.
    [[nodiscard]] const char* data() const noexcept { return m_buffer; }

    /// @brief Devuelve la longitud actual de la cadena en bytes.
    /// @return Longitud sin incluir el terminador nulo.
    [[nodiscard]] size_t size() const noexcept { return m_length; }

    /// @brief Devuelve la longitud actual de la cadena en bytes.
    /// @return Longitud sin incluir el terminador nulo.
    [[nodiscard]] size_t length() const noexcept { return m_length; }

    /// @brief Indica si la cadena está vacía.
    /// @return true si length() == 0.
    [[nodiscard]] bool empty() const noexcept { return m_length == 0; }

    /// @brief Devuelve la capacidad total del búfer en bytes.
    /// @return Capacidad máxima incluyendo el terminador nulo.
    [[nodiscard]] constexpr size_t capacity() const noexcept { return Capacity; }

    /// @brief Devuelve una vista no propietaria sobre la cadena actual.
    /// @return std::string_view con la longitud actual.
    [[nodiscard]] std::string_view string_view() const noexcept {
        return std::string_view(m_buffer, m_length);
    }

private:
    char m_buffer[Capacity]{};
    size_t m_length{0};
};

} // namespace Neleo
