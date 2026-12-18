#pragma once

/**
 * @file UIComponents.hpp
 * @ingroup engine_graphics
 * @brief Componentes ligeros de interfaz 2D (UIIntRect y UIButton) para entrada táctil o ratón.
 */

#include "Graphics/Color.hpp"
#include "Input/InputManager.hpp"
#include <string_view>
#include <functional>

namespace Neleo {

/**
 * @brief Rectángulo entero en coordenadas de pantalla 2D.
 */
struct UIIntRect {
    int x{0}; ///< Coordenada X izquierda en píxeles.
    int y{0}; ///< Coordenada Y superior en píxeles.
    int w{0}; ///< Ancho del rectángulo en píxeles.
    int h{0}; ///< Alto del rectángulo en píxeles.
};

/**
 * @brief Componente ligero y reutilizable de botón UI para interfaces táctiles o de ratón.
 */
class UIButton {
public:
    /** @brief Constructor por defecto. */
    UIButton();

    /**
     * @brief Construye un botón con posición, dimensiones y etiqueta iniciales.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho del botón.
     * @param h Alto del botón.
     * @param label Texto mostrado en el botón.
     * @param textScale Escala entera de la fuente bitmap.
     */
    UIButton(int x, int y, int w, int h, std::string_view label, int textScale = 2);

    /**
     * @brief Establece el rectángulo delimitador del botón.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho en píxeles.
     * @param h Alto en píxeles.
     */
    void SetRect(int x, int y, int w, int h);

    /**
     * @brief Actualiza el texto de la etiqueta del botón.
     * @param label Nueva cadena de texto.
     */
    void SetLabel(std::string_view label) noexcept;

    /**
     * @brief Establece la escala entera del texto del botón.
     * @param scale Factor de escala.
     */
    void SetTextScale(int scale) noexcept { m_textScale = scale; }

    /**
     * @brief Configura la paleta de colores del botón en sus estados normal y resaltado.
     * @param normalFill Color de relleno en estado normal.
     * @param hoverFill Color de relleno cuando está resaltado.
     * @param normalBorder Color de borde en estado normal.
     * @param hoverBorder Color de borde cuando está resaltado.
     * @param textColor Color del texto.
     */
    void SetColors(ColorRGBA normalFill, ColorRGBA hoverFill,
                   ColorRGBA normalBorder, ColorRGBA hoverBorder,
                   ColorRGBA textColor);

    /**
     * @brief Actualiza el estado de hover y comprueba si el botón fue pulsado.
     * @param touch Estado actual del puntero táctil o ratón.
     * @param actionLabel Etiqueta opcional de acción para depuración/telemetría.
     * @return true si el botón fue presionado en este cuadro.
     */
    bool Update(const TouchState& touch, const char* actionLabel = nullptr);

    /**
     * @brief Renderiza el fondo, el borde y el texto centrado del botón.
     */
    void Render() const;

    /** @brief Indica si el cursor está sobre el botón. @return true si está resaltado. */
    [[nodiscard]] bool IsHovered() const noexcept { return m_hovered; }
    /** @brief Fuerza el estado de resaltado del botón. @param hovered Nuevo estado de hover. */
    void SetHovered(bool hovered) noexcept { m_hovered = hovered; }
    /** @brief Obtiene el rectángulo delimitador del botón. @return Referencia constante a UIIntRect. */
    [[nodiscard]] const UIIntRect& GetRect() const noexcept { return m_rect; }
    /** @brief Obtiene la etiqueta actual del botón. @return Vista de cadena con el texto. */
    [[nodiscard]] std::string_view GetLabel() const noexcept { return std::string_view(m_label); }

private:
    UIIntRect m_rect{0, 0, 0, 0};
    char m_label[96]{0};
    int m_textScale{2};
    bool m_hovered{false};

    ColorRGBA m_normalFill{20, 30, 50, 220};
    ColorRGBA m_hoverFill{200, 40, 40, 230};
    ColorRGBA m_normalBorder{0, 200, 240, 255}; // Cyan
    ColorRGBA m_hoverBorder{255, 220, 0, 255};  // Yellow
    ColorRGBA m_textColor{255, 255, 255, 255};  // White
};

/**
 * @brief Preconfigured standard back button (< VOLVER) placed at top-left.
 */
class UIBackButton {
public:
    /** @brief Constructor por defecto. */
    UIBackButton();

    /**
     * @brief Construye un botón de retorno con un callback de acción.
     * @param onBack Función ejecutada al pulsar el botón.
     */
    explicit UIBackButton(std::function<void()> onBack);

    /**
     * @brief Asigna el callback ejecutado al pulsar el botón de retorno.
     * @param onBack Función de retorno.
     */
    void SetOnBack(std::function<void()> onBack) { m_onBack = std::move(onBack); }

    /**
     * @brief Actualiza la etiqueta del botón según el idioma o estado activo.
     */
    void RefreshLabel() noexcept;

    /**
     * @brief Actualiza el botón y dispara la transición de menú al pulsarse.
     * @param touch Estado actual del puntero táctil o ratón.
     * @return true si se disparó la acción de retorno; false en caso contrario.
     */
    bool UpdateAndHandle(const TouchState& touch);

    /**
     * @brief Renderiza el botón de retorno en pantalla.
     */
    void Render() const;

private:
    UIButton m_button;
    std::function<void()> m_onBack{nullptr};
};

/**
 * @brief Reusable interactive UI Slider component for touch/mouse input.
 */
class UISlider {
public:
    /** @brief Constructor por defecto. */
    UISlider();

    /**
     * @brief Construye un deslizador con rango, valor inicial y etiqueta.
     * @param x Coordenada X izquierda.
     * @param y Coordenada Y superior.
     * @param w Ancho del deslizador.
     * @param h Alto del deslizador.
     * @param minValue Valor mínimo del rango.
     * @param maxValue Valor máximo del rango.
     * @param initialValue Valor inicial seleccionado.
     * @param label Etiqueta descriptiva opcional.
     */
    UISlider(int x, int y, int w, int h, float minValue = 0.0f, float maxValue = 1.0f, float initialValue = 1.0f, std::string_view label = "");

    /** @brief Establece el rectángulo delimitador del deslizador. @param x X. @param y Y. @param w Ancho. @param h Alto. */
    void SetRect(int x, int y, int w, int h);
    /** @brief Configura el rango mínimo y máximo del deslizador. @param minVal Mínimo. @param maxVal Máximo. */
    void SetRange(float minVal, float maxVal);
    /** @brief Establece el valor actual acotado al rango configurado. @param value Nuevo valor. */
    void SetValue(float value);
    /** @brief Obtiene el valor actual del deslizador. @return Valor actual. */
    [[nodiscard]] float GetValue() const { return m_value; }

    /** @brief Actualiza la etiqueta descriptiva del deslizador. @param label Nueva etiqueta. */
    void SetLabel(std::string_view label) noexcept;
    /**
     * @brief Configura los colores del deslizador.
     * @param trackFill Color de fondo de la pista.
     * @param progressFill Color de la barra de progreso activa.
     * @param handleFill Color del tirador deslizante.
     * @param border Color del borde.
     * @param textColor Color del texto.
     */
    void SetColors(ColorRGBA trackFill, ColorRGBA progressFill, ColorRGBA handleFill, ColorRGBA border, ColorRGBA textColor);

    /**
     * @brief Updates slider value when touch or mouse drags across the track.
     * @param touch Estado actual del puntero tactil o raton.
     * @param actionLabel Etiqueta opcional de la accion asociada para telemetria/depuracion.
     * @return true if value was modified this frame.
     */
    bool Update(const TouchState& touch, const char* actionLabel = nullptr);

    /**
     * @brief Renders the track, active progress bar, sliding handle knob, and label.
     */
    void Render() const;

private:
    UIIntRect m_rect{0, 0, 0, 0};
    float m_minValue{0.0f};
    float m_maxValue{1.0f};
    float m_value{1.0f};
    char m_label[64]{0};
    bool m_dragging{false};
    bool m_hovered{false};

    ColorRGBA m_trackFill{15, 25, 40, 230};
    ColorRGBA m_progressFill{0, 190, 240, 240};
    ColorRGBA m_handleFill{255, 220, 0, 255};
    ColorRGBA m_border{0, 220, 255, 255};
    ColorRGBA m_textColor{255, 255, 255, 255};
};

} // namespace Neleo
