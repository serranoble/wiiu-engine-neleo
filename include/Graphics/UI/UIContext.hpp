#pragma once

/**
 * @file UIContext.hpp
 * @ingroup engine_graphics
 * @brief Contexto inmediato Zero-Alloc para foco, navegación, popups diferidos y toasts.
 */

#include "Graphics/UI/UIStyle.hpp"
#include "Graphics/UI/UILayout.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace Neleo::UI {

/**
 * @brief Hash FNV-1a de 32 bits en tiempo de compilación o ejecución (nunca retorna 0).
 * @param key Cadena identificadora del widget.
 * @param seed Semilla opcional para desambiguar scopes.
 * @return Identificador entero no nulo.
 */
[[nodiscard]] constexpr uint32_t HashId(std::string_view key, uint32_t seed = 2166136261u) noexcept {
    uint32_t hash = seed;
    for (char c : key) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 16777619u;
    }
    return (hash == 0u) ? 1u : hash;
}

/**
 * @brief Snapshot POD de entrada por fotograma para UIContext (desacoplado de engine_input).
 */
struct UIInputFrame {
    float dt{1.0f / 60.0f};        ///< Paso de tiempo del fotograma en segundos.
    bool pointerActive{false};      ///< Indica si el puntero/táctil está activo.
    bool pointerJustPressed{false}; ///< Indica si el puntero se presionó en este fotograma.
    bool pointerJustReleased{false};///< Indica si el puntero se soltó en este fotograma.
    float pointerX{0.0f};           ///< Coordenada X del puntero en lienzo virtual.
    float pointerY{0.0f};           ///< Coordenada Y del puntero en lienzo virtual.
    float scrollWheelDelta{0.0f};   ///< Desplazamiento de rueda de ratón o stick.

    bool navUp{false};              ///< Pulso de navegación hacia arriba.
    bool navDown{false};            ///< Pulso de navegación hacia abajo.
    bool navLeft{false};            ///< Pulso de navegación hacia la izquierda.
    bool navRight{false};           ///< Pulso de navegación hacia la derecha.
    bool navUpHold{false};          ///< Mantener navegación hacia arriba.
    bool navDownHold{false};        ///< Mantener navegación hacia abajo.
    bool navLeftHold{false};        ///< Mantener navegación hacia la izquierda.
    bool navRightHold{false};       ///< Mantener navegación hacia la derecha.

    bool confirmPressed{false};     ///< Botón de confirmación (A / Enter) presionado.
    bool cancelPressed{false};      ///< Botón de cancelación (B / Escape) presionado.
    bool tabPrevPressed{false};     ///< Navegación a pestaña/sección anterior.
    bool tabNextPressed{false};     ///< Navegación a pestaña/sección siguiente.
};

/**
 * @brief Solicitud diferida de teclado virtual para TextInput.
 */
struct UITextInputRequest {
    bool requested{false};          ///< Indica si hay una solicitud pendiente.
    uint32_t widgetId{0u};          ///< ID del widget solicitante.
    char hint[64]{};                ///< Texto de sugerencia (placeholder).
    char initialText[128]{};        ///< Texto inicial precargado.
    int32_t maxLength{32};          ///< Longitud máxima permitida.
    bool numericOnly{false};        ///< Restringe la entrada a caracteres numéricos.
};

/**
 * @brief Notificación temporal (Toast) en memoria fija.
 */
struct UIToastEntry {
    char message[96]{};                        ///< Mensaje de la notificación.
    UIVariant variant{UIVariant::Primary};     ///< Variante semántica de color.
    float timeRemaining{0.0f};                 ///< Tiempo restante de visibilidad en segundos.
    float duration{3.0f};                      ///< Duración total configurada en segundos.
    bool active{false};                        ///< Indica si la entrada está activa.
};

/**
 * @brief Estado diferido de un Dropdown abierto para dibujarse sobre el resto de la UI.
 */
struct UIDeferredDropdown {
    static constexpr int MAX_OPTIONS = 16;             ///< Máximo de opciones por menú desplegable.
    uint32_t openId{0u};                               ///< ID del dropdown actualmente abierto (0 si ninguno).
    UIRect anchorRect{};                               ///< Rectángulo del botón ancla.
    std::array<std::string_view, MAX_OPTIONS> options{};///< Vistas a las etiquetas de opciones.
    int optionCount{0};                                ///< Número de opciones válidas.
    int selectedIndex{0};                              ///< Índice actualmente seleccionado.
    int hoveredIndex{-1};                              ///< Índice bajo el puntero (-1 si ninguno).
    bool resultReady{false};                           ///< Indica si el usuario eligió una opción.
    uint32_t resultId{0u};                             ///< ID del dropdown que generó el resultado.
    int resultIndex{0};                                ///< Índice seleccionado por el usuario.
};

/**
 * @brief Estado diferido de Tooltip.
 */
struct UIDeferredTooltip {
    bool active{false}; ///< Indica si hay un tooltip activo para dibujar.
    float x{0.0f};      ///< Coordenada X de anclaje.
    float y{0.0f};      ///< Coordenada Y de anclaje.
    char text[128]{};   ///< Texto del tooltip.
};

/**
 * @brief Entrada de widget interactivo registrada para navegación espacial de foco.
 */
struct UIFocusableEntry {
    uint32_t id{0u};               ///< ID del widget enfocable.
    UIRect rect{};                 ///< Rectángulo en coordenadas de lienzo.
    uint32_t scrollContainerId{0u};///< ID del ScrollView contenedor (0 si ninguno).
    float scrollLocalY{0.0f};      ///< Posición Y local dentro del ScrollView.
};

/**
 * @brief Slot de estado persistente por ID (scroll, drag, temporizadores).
 */
struct UIWidgetStateSlot {
    uint32_t id{0u};          ///< ID del widget propietario del slot.
    float scrollY{0.0f};      ///< Desplazamiento vertical actual.
    float contentHeight{0.0f};///< Altura total del contenido.
    bool dragging{false};     ///< Indica si el control está siendo arrastrado.
};

/**
 * @brief Contexto central de interfaz de usuario inmediata Zero-Alloc (Neleo::UI).
 */
class UIContext {
public:
    static constexpr uint32_t MAX_FOCUSABLES  = 128u; ///< Máximo de widgets enfocables por fotograma.
    static constexpr uint32_t MAX_STATE_SLOTS = 64u;  ///< Máximo de slots de estado persistente.
    static constexpr uint32_t MAX_TOASTS      = 6u;   ///< Máximo de notificaciones Toast simultáneas.

    /**
     * @brief Inicia un fotograma de UI, procesa navegación de foco y reinicia el layout raíz.
     * @param input Snapshot de entrada del fotograma.
     * @param canvas Rectángulo raíz del lienzo virtual.
     */
    void BeginFrame(const UIInputFrame& input,
                    const UIRect& canvas = UIRect(0.0f, 0.0f, CANVAS_WIDTH, CANVAS_HEIGHT)) noexcept;

    /**
     * @brief Finaliza el fotograma dibujando overlays diferidos (Dropdown, Tooltip, Toasts).
     */
    void EndFrame() noexcept;

    /** @brief Establece los tokens de estilo activos. @param style Estructura UIStyleTokens. */
    void SetStyle(const UIStyleTokens& style) noexcept { m_style = style; }
    /** @brief Aplica un preset de tema visual predefinido. @param preset Preset de tema. */
    void SetThemePreset(UIThemePreset preset) noexcept { m_style = GetPresetStyle(preset); }
    /** @brief Devuelve los tokens de estilo activos. @return Referencia constante a UIStyleTokens. */
    [[nodiscard]] const UIStyleTokens& GetStyle() const noexcept { return m_style; }

    /**
     * @brief Encola una notificación Toast temporal.
     * @param message Texto del mensaje.
     * @param variant Variante semántica de color.
     * @param durationSec Duración en segundos.
     */
    void PushToast(std::string_view message,
                   UIVariant variant = UIVariant::Primary,
                   float durationSec = 3.0f) noexcept;

    /** @brief Asigna el foco al widget con el ID indicado. @param id Identificador del widget. */
    void SetFocus(uint32_t id) noexcept { m_focusedId = id; }
    /** @brief Devuelve el ID del widget actualmente enfocado. @return ID enfocado (0 si ninguno). */
    [[nodiscard]] uint32_t GetFocusedId() const noexcept { return m_focusedId; }
    /** @brief Devuelve el ID del último widget procesado. @return ID del último widget. */
    [[nodiscard]] uint32_t GetLastWidgetId() const noexcept { return m_lastWidgetId; }
    /** @brief Devuelve el rectángulo del último widget procesado. @return Referencia constante a UIRect. */
    [[nodiscard]] const UIRect& GetLastWidgetRect() const noexcept { return m_lastWidgetRect; }
    /** @brief Indica si el último widget procesado está bajo el puntero o enfocado. @return true si está activo. */
    [[nodiscard]] bool IsLastWidgetHoveredOrFocused() const noexcept { return m_lastWidgetHotOrFocused; }

    /** @brief Devuelve el snapshot de entrada del fotograma actual. @return Referencia constante a UIInputFrame. */
    [[nodiscard]] const UIInputFrame& GetInput() const noexcept { return m_input; }
    /** @brief Devuelve la pila de layout mutable. @return Referencia a UILayoutStack. */
    [[nodiscard]] UILayoutStack& Layout() noexcept { return m_layout; }
    /** @brief Devuelve la pila de layout en modo solo lectura. @return Referencia constante a UILayoutStack. */
    [[nodiscard]] const UILayoutStack& Layout() const noexcept { return m_layout; }

    /** @brief Obtiene o asigna un slot de estado persistente para un widget. @param id ID del widget. @return Puntero al slot o nullptr si está lleno. */
    [[nodiscard]] UIWidgetStateSlot* GetOrCreateStateSlot(uint32_t id) noexcept;

    /** @brief Registra un widget enfocable para navegación espacial en el fotograma actual. @param id ID del widget. @param rect Rectángulo en lienzo. @param hoveredOrFocused true si está activo. */
    void RegisterFocusable(uint32_t id, const UIRect& rect, bool hoveredOrFocused) noexcept;
    /** @brief Comprueba si un punto cae dentro del menú desplegable abierto. @param px X del punto. @param py Y del punto. @return true si está dentro. */
    [[nodiscard]] bool IsPointInActiveDropdown(float px, float py) const noexcept;
    /** @brief Abre un menú desplegable diferido. @param id ID del dropdown. @param anchor Rectángulo ancla. @param options Arreglo de opciones. @param count Cantidad de opciones. @param selectedIndex Índice seleccionado. */
    void OpenDropdown(uint32_t id, const UIRect& anchor,
                      const std::string_view* options, int count, int selectedIndex) noexcept;
    /** @brief Consume el resultado pendiente de un dropdown si el usuario seleccionó una opción. @param id ID del dropdown. @param outIndex Índice elegido de salida. @return true si había resultado listo. */
    [[nodiscard]] bool ConsumeDropdownResult(uint32_t id, int& outIndex) noexcept;
    /** @brief Indica si el dropdown especificado está actualmente abierto. @param id ID del dropdown. @return true si está abierto. */
    [[nodiscard]] bool IsDropdownOpen(uint32_t id) const noexcept { return m_dropdown.openId == id; }

    /** @brief Programa un tooltip diferido para dibujarse al final del fotograma. @param x Coordenada X. @param y Coordenada Y. @param text Texto del tooltip. */
    void SetDeferredTooltip(float x, float y, std::string_view text) noexcept;

    /** @brief Solicita la apertura de teclado virtual para un campo de texto. @param id ID del widget. @param hint Texto guía. @param initialText Texto inicial. @param maxLength Longitud máxima. @param numericOnly Solo dígitos si es true. */
    void RequestTextInput(uint32_t id, std::string_view hint, std::string_view initialText,
                          int32_t maxLength, bool numericOnly) noexcept;
    /** @brief Devuelve la solicitud pendiente de teclado virtual. @return Referencia constante a UITextInputRequest. */
    [[nodiscard]] const UITextInputRequest& GetTextInputRequest() const noexcept { return m_textRequest; }
    /// Limpia la bandera de solicitud de teclado virtual.
    void ClearTextInputRequest() noexcept { m_textRequest.requested = false; }

    /** @brief Consume la bandera de sonido de navegación si está activa. @return true si debía reproducirse sonido de navegación. */
    [[nodiscard]] bool ConsumeNavSoundFlag() noexcept {
        const bool v = m_navSoundFlag;
        m_navSoundFlag = false;
        return v;
    }
    /** @brief Consume la bandera de sonido de confirmación si está activa. @return true si debía reproducirse sonido de confirmación. */
    [[nodiscard]] bool ConsumeConfirmSoundFlag() noexcept {
        const bool v = m_confirmSoundFlag;
        m_confirmSoundFlag = false;
        return v;
    }
    /// Marca que se debe reproducir el sonido de confirmación en el frame actual.
    void MarkConfirmSound() noexcept { m_confirmSoundFlag = true; }

private:
    void ProcessSpatialNavigation(bool up, bool down, bool left, bool right) noexcept;
    void RenderDropdownOverlay() noexcept;
    void RenderTooltipOverlay() noexcept;
    void RenderToasts() noexcept;

    UIStyleTokens m_style{};
    UIInputFrame m_input{};
    UILayoutStack m_layout{};

    std::array<UIFocusableEntry, MAX_FOCUSABLES> m_prevFocusables{};
    std::array<UIFocusableEntry, MAX_FOCUSABLES> m_currFocusables{};
    uint32_t m_prevFocusCount{0u};
    uint32_t m_currFocusCount{0u};
    uint32_t m_focusedId{0u};

    uint32_t m_lastWidgetId{0u};
    UIRect m_lastWidgetRect{};
    bool m_lastWidgetHotOrFocused{false};

    float m_repeatTimer{0.0f};
    int m_repeatDir{0}; // 1=up, 2=down, 3=left, 4=right

    std::array<UIWidgetStateSlot, MAX_STATE_SLOTS> m_stateSlots{};
    uint32_t m_stateSlotCount{0u};

    std::array<UIToastEntry, MAX_TOASTS> m_toasts{};
    UIDeferredDropdown m_dropdown{};
    UIDeferredTooltip m_tooltip{};
    UITextInputRequest m_textRequest{};

    bool m_navSoundFlag{false};
    bool m_confirmSoundFlag{false};
};

} // namespace Neleo::UI
