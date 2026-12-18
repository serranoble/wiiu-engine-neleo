#pragma once

/**
 * @file UIWidgets.hpp
 * @ingroup engine_graphics
 * @brief Suite completa de componentes de interfaz gráfica reusables Zero-Alloc (Neleo::UI).
 */

#include "Graphics/UI/UIContext.hpp"
#include "Graphics/2D/TextureAtlas2D.hpp"
#include <cstddef>
#include <string_view>

namespace Neleo::UI {

// =============================================================================
// 1. LAYOUT Y CONTENEDORES
// =============================================================================

/**
 * @brief Inicia un panel contenedor con fondo, borde y cabecera opcional.
 */
void BeginPanel(UIContext& ctx, std::string_view title, const UIRect& rect,
                float padding = 12.0f, float gap = 8.0f);

/**
 * @brief Cierra el panel activo y desapila su contenedor de layout.
 */
void EndPanel(UIContext& ctx);

/**
 * @brief Inicia un contenedor vertical (VStack) dentro del contenedor actual.
 */
void BeginVStack(UIContext& ctx, float width = 0.0f, float height = 0.0f,
                 float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Inicia un contenedor horizontal (HStack) dentro del contenedor actual.
 */
void BeginHStack(UIContext& ctx, float width = 0.0f, float height = 38.0f,
                 float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Inicia una rejilla uniforme de N columnas (Grid) dentro del contenedor actual.
 */
void BeginGrid(UIContext& ctx, int columns, float rowHeight, float height = 0.0f,
               float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Cierra un VStack, HStack o Grid activo.
 */
void EndStack(UIContext& ctx);

/**
 * @brief Inicia un área desplazable verticalmente con recorte por hardware (Scissor).
 */
void BeginScrollView(UIContext& ctx, std::string_view id, float height,
                     float gap = 8.0f, float padding = 8.0f);

/**
 * @brief Cierra el ScrollView activo, restaura el scissor y dibuja la barra de desplazamiento.
 */
void EndScrollView(UIContext& ctx);

/**
 * @brief Inserta un espacio vacío en la dirección del contenedor activo.
 */
void Spacer(UIContext& ctx, float size);

/**
 * @brief Dibuja una línea separadora horizontal.
 */
void Separator(UIContext& ctx, float marginY = 4.0f);

/**
 * @brief Dibuja un encabezado de sección con línea de acento inferior.
 */
void SectionHeader(UIContext& ctx, std::string_view title);

// =============================================================================
// 2. TIPOGRAFÍA Y DATOS
// =============================================================================

/**
 * @brief Dibuja un encabezado de texto (soporta escala entera o SDF suavizado).
 */
void Heading(UIContext& ctx, std::string_view text,
             TextScale scale = TextScale::Large, bool useSDF = false);

/**
 * @brief Dibuja una línea de texto estándar o atenuada.
 */
void Text(UIContext& ctx, std::string_view text,
          TextScale scale = TextScale::Normal, bool muted = false);

/**
 * @brief Dibuja texto multilínea ajustado por palabras sin asignaciones dinámicas.
 */
void TextWrapped(UIContext& ctx, std::string_view text, float maxWidth = 0.0f,
                 TextScale scale = TextScale::Small, bool muted = true);

/**
 * @brief Dibuja una etiqueta compacta (Badge / Tag) con color semántico.
 */
void Badge(UIContext& ctx, std::string_view text, UIVariant variant = UIVariant::Primary);

/**
 * @brief Dibuja una barra de progreso determinada o indeterminada.
 */
void ProgressBar(UIContext& ctx, std::string_view label, float fraction,
                 UIVariant variant = UIVariant::Primary,
                 bool indeterminate = false, float animTime = 0.0f);

/**
 * @brief Dibuja una tarjeta interactiva con título, subtítulo y badge opcional.
 * @return true si fue activada por clic/táctil o botón de confirmación.
 */
[[nodiscard]] bool Card(UIContext& ctx, std::string_view id, std::string_view title,
                        std::string_view subtitle, std::string_view badgeText = "",
                        UIVariant badgeVariant = UIVariant::Primary,
                        bool selected = false, float height = 74.0f);

/**
 * @brief Dibuja un panel 9-slice usando TextureAtlas2D y SpriteBatch2D (con fallback a Render2D).
 */
void NineSlicePanel(const UIRect& rect, const TextureAtlas2D& atlas,
                    std::string_view regionName, const NineSliceBorders& borders,
                    ColorRGBA tint = ColorRGBA::White());

// =============================================================================
// 3. ACCIONES Y FORMULARIOS
// =============================================================================

/**
 * @brief Botón interactivo con variantes semánticas, estado deshabilitado y soporte mando/táctil.
 * @return true si fue activado en este fotograma.
 */
[[nodiscard]] bool Button(UIContext& ctx, std::string_view label,
                          UIVariant variant = UIVariant::Primary,
                          bool disabled = false, float width = 0.0f, float height = 0.0f);

/**
 * @brief Interruptor booleano estilo Toggle Switch con perilla circular.
 * @return true si el valor cambió en este fotograma.
 */
bool ToggleSwitch(UIContext& ctx, std::string_view label,
                  bool& value, bool disabled = false);

/**
 * @brief Casilla de verificación booleana (Checkbox).
 * @return true si el estado cambió en este fotograma.
 */
bool Checkbox(UIContext& ctx, std::string_view label,
              bool& checked, bool disabled = false);

/**
 * @brief Grupo de selección única (RadioGroup) vertical u horizontal.
 * @return true si cambió el índice seleccionado.
 */
bool RadioGroup(UIContext& ctx, std::string_view id,
                const std::string_view* options, int optionCount,
                int& selectedIndex, bool horizontal = false);

/**
 * @brief Deslizador numérico flotante con soporte táctil y ajuste fino por D-Pad.
 * @return true si el valor cambió en este fotograma.
 */
bool SliderFloat(UIContext& ctx, std::string_view label, float& value,
                 float minVal, float maxVal, float step = 0.05f,
                 const char* fmt = "%.2f");

/**
 * @brief Deslizador numérico entero con soporte táctil y ajuste fino por D-Pad.
 * @return true si el valor cambió en este fotograma.
 */
bool SliderInt(UIContext& ctx, std::string_view label, int& value,
               int minVal, int maxVal, int step = 1);

/**
 * @brief Selector cíclico horizontal (< Opción >) ideal para menús de configuración con mando.
 * @return true si cambió el índice seleccionado.
 */
bool OptionSelector(UIContext& ctx, std::string_view label,
                    const std::string_view* options, int optionCount,
                    int& selectedIndex);

/**
 * @brief Lista desplegable (Select / Dropdown) con popup diferido sobre el resto de la UI.
 * @return true si cambió el índice seleccionado.
 */
bool Dropdown(UIContext& ctx, std::string_view label,
              const std::string_view* options, int optionCount,
              int& selectedIndex);

/**
 * @brief Campo de entrada de texto conectado al teclado virtual del sistema (SoftwareKeyboard).
 * @return true si se solicitó edición en este fotograma.
 */
bool TextInput(UIContext& ctx, std::string_view label,
               char* buffer, size_t bufferCapacity,
               std::string_view placeholder = "",
               bool numericOnly = false);

// =============================================================================
// 4. NAVEGACIÓN Y FEEDBACK
// =============================================================================

/**
 * @brief Barra de pestañas horizontal con soporte de clic/táctil y atajos L/R.
 * @return true si cambió la pestaña activa.
 */
bool TabBar(UIContext& ctx, std::string_view id,
            const std::string_view* tabs, int tabCount,
            int& activeTab);

/**
 * @brief Asocia un tooltip diferido al último widget dibujado cuando está en hover o enfocado.
 */
void Tooltip(UIContext& ctx, std::string_view text);

} // namespace Neleo::UI
