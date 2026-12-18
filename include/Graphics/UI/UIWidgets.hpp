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
 * @param ctx Contexto de interfaz de usuario activo.
 * @param title Título del panel (opcional si está vacío).
 * @param rect Rectángulo delimitador del panel.
 * @param padding Margen interior uniforme.
 * @param gap Separación entre elementos hijos.
 */
void BeginPanel(UIContext& ctx, std::string_view title, const UIRect& rect,
                float padding = 12.0f, float gap = 8.0f);

/**
 * @brief Cierra el panel activo y desapila su contenedor de layout.
 * @param ctx Contexto de interfaz de usuario activo.
 */
void EndPanel(UIContext& ctx);

/**
 * @brief Inicia un contenedor vertical (VStack) dentro del contenedor actual.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param width Ancho solicitado (0 para automático).
 * @param height Alto solicitado (0 para automático).
 * @param gap Separación vertical entre elementos.
 * @param padding Margen interior uniforme.
 */
void BeginVStack(UIContext& ctx, float width = 0.0f, float height = 0.0f,
                 float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Inicia un contenedor horizontal (HStack) dentro del contenedor actual.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param width Ancho solicitado (0 para automático).
 * @param height Alto fijo del contenedor horizontal.
 * @param gap Separación horizontal entre elementos.
 * @param padding Margen interior uniforme.
 */
void BeginHStack(UIContext& ctx, float width = 0.0f, float height = 38.0f,
                 float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Inicia una rejilla uniforme de N columnas (Grid) dentro del contenedor actual.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param columns Número de columnas de la rejilla.
 * @param rowHeight Altura fija de cada fila.
 * @param height Alto total solicitado (0 para automático).
 * @param gap Separación entre celdas.
 * @param padding Margen interior uniforme.
 */
void BeginGrid(UIContext& ctx, int columns, float rowHeight, float height = 0.0f,
               float gap = 8.0f, float padding = 0.0f);

/**
 * @brief Cierra un VStack, HStack o Grid activo.
 * @param ctx Contexto de interfaz de usuario activo.
 */
void EndStack(UIContext& ctx);

/**
 * @brief Inicia un área desplazable verticalmente con recorte por hardware (Scissor).
 * @param ctx Contexto de interfaz de usuario activo.
 * @param id Identificador único del área desplazable.
 * @param height Alto visible del área desplazable.
 * @param gap Separación vertical entre elementos.
 * @param padding Margen interior uniforme.
 */
void BeginScrollView(UIContext& ctx, std::string_view id, float height,
                     float gap = 8.0f, float padding = 8.0f);

/**
 * @brief Cierra el ScrollView activo, restaura el scissor y dibuja la barra de desplazamiento.
 * @param ctx Contexto de interfaz de usuario activo.
 */
void EndScrollView(UIContext& ctx);

/**
 * @brief Inserta un espacio vacío en la dirección del contenedor activo.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param size Tamaño del espacio en píxeles.
 */
void Spacer(UIContext& ctx, float size);

/**
 * @brief Dibuja una línea separadora horizontal.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param marginY Margen vertical superior e inferior.
 */
void Separator(UIContext& ctx, float marginY = 4.0f);

/**
 * @brief Dibuja un encabezado de sección con línea de acento inferior.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param title Texto del encabezado de sección.
 */
void SectionHeader(UIContext& ctx, std::string_view title);

// =============================================================================
// 2. TIPOGRAFÍA Y DATOS
// =============================================================================

/**
 * @brief Dibuja un encabezado de texto (soporta escala entera o SDF suavizado).
 * @param ctx Contexto de interfaz de usuario activo.
 * @param text Texto del encabezado.
 * @param scale Escala entera de la tipografía.
 * @param useSDF Indica si se usa renderizado SDF suavizado.
 */
void Heading(UIContext& ctx, std::string_view text,
             TextScale scale = TextScale::Large, bool useSDF = false);

/**
 * @brief Dibuja una línea de texto estándar o atenuada.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param text Texto a renderizar.
 * @param scale Escala entera de la tipografía.
 * @param muted Indica si se usa color atenuado.
 */
void Text(UIContext& ctx, std::string_view text,
          TextScale scale = TextScale::Normal, bool muted = false);

/**
 * @brief Dibuja texto multilínea ajustado por palabras sin asignaciones dinámicas.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param text Texto a ajustar y renderizar.
 * @param maxWidth Ancho máximo en píxeles (0 para usar el ancho disponible).
 * @param scale Escala entera de la tipografía.
 * @param muted Indica si se usa color atenuado.
 */
void TextWrapped(UIContext& ctx, std::string_view text, float maxWidth = 0.0f,
                 TextScale scale = TextScale::Small, bool muted = true);

/**
 * @brief Dibuja una etiqueta compacta (Badge / Tag) con color semántico.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param text Texto de la etiqueta.
 * @param variant Variante semántica de color.
 */
void Badge(UIContext& ctx, std::string_view text, UIVariant variant = UIVariant::Primary);

/**
 * @brief Dibuja una barra de progreso determinada o indeterminada.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva de la barra.
 * @param fraction Fracción de progreso normalizada (0..1).
 * @param variant Variante semántica de color.
 * @param indeterminate Indica si la barra muestra animación indeterminada.
 * @param animTime Tiempo acumulado para la animación indeterminada.
 */
void ProgressBar(UIContext& ctx, std::string_view label, float fraction,
                 UIVariant variant = UIVariant::Primary,
                 bool indeterminate = false, float animTime = 0.0f);

/**
 * @brief Dibuja una tarjeta interactiva con título, subtítulo y badge opcional.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param id Identificador único de la tarjeta.
 * @param title Título principal de la tarjeta.
 * @param subtitle Subtítulo descriptivo.
 * @param badgeText Texto opcional del badge.
 * @param badgeVariant Variante semántica del badge.
 * @param selected Indica si la tarjeta está seleccionada.
 * @param height Altura fija de la tarjeta.
 * @return true si fue activada por clic/táctil o botón de confirmación.
 */
[[nodiscard]] bool Card(UIContext& ctx, std::string_view id, std::string_view title,
                        std::string_view subtitle, std::string_view badgeText = "",
                        UIVariant badgeVariant = UIVariant::Primary,
                        bool selected = false, float height = 74.0f);

/**
 * @brief Dibuja un panel 9-slice usando TextureAtlas2D y SpriteBatch2D (con fallback a Render2D).
 * @param rect Rectángulo delimitador del panel.
 * @param atlas Atlas de texturas origen.
 * @param regionName Nombre de la región dentro del atlas.
 * @param borders Márgenes de los 9 cortes en píxeles.
 * @param tint Color de tinte multiplicativo RGBA.
 */
void NineSlicePanel(const UIRect& rect, const TextureAtlas2D& atlas,
                    std::string_view regionName, const NineSliceBorders& borders,
                    ColorRGBA tint = ColorRGBA::White());

// =============================================================================
// 3. ACCIONES Y FORMULARIOS
// =============================================================================

/**
 * @brief Botón interactivo con variantes semánticas, estado deshabilitado y soporte mando/táctil.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Texto del botón.
 * @param variant Variante semántica de color.
 * @param disabled Indica si el botón está deshabilitado.
 * @param width Ancho solicitado (0 para automático).
 * @param height Alto solicitado (0 para automático).
 * @return true si fue activado en este fotograma.
 */
[[nodiscard]] bool Button(UIContext& ctx, std::string_view label,
                          UIVariant variant = UIVariant::Primary,
                          bool disabled = false, float width = 0.0f, float height = 0.0f);

/**
 * @brief Interruptor booleano estilo Toggle Switch con perilla circular.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del interruptor.
 * @param value Referencia al estado booleano actual.
 * @param disabled Indica si el control está deshabilitado.
 * @return true si el valor cambió en este fotograma.
 */
bool ToggleSwitch(UIContext& ctx, std::string_view label,
                  bool& value, bool disabled = false);

/**
 * @brief Casilla de verificación booleana (Checkbox).
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva de la casilla.
 * @param checked Referencia al estado marcado actual.
 * @param disabled Indica si el control está deshabilitado.
 * @return true si el estado cambió en este fotograma.
 */
bool Checkbox(UIContext& ctx, std::string_view label,
              bool& checked, bool disabled = false);

/**
 * @brief Grupo de selección única (RadioGroup) vertical u horizontal.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param id Identificador único del grupo.
 * @param options Arreglo de etiquetas de opciones.
 * @param optionCount Cantidad de opciones en el arreglo.
 * @param selectedIndex Referencia al índice seleccionado actual.
 * @param horizontal Indica si las opciones se disponen horizontalmente.
 * @return true si cambió el índice seleccionado.
 */
bool RadioGroup(UIContext& ctx, std::string_view id,
                const std::string_view* options, int optionCount,
                int& selectedIndex, bool horizontal = false);

/**
 * @brief Deslizador numérico flotante con soporte táctil y ajuste fino por D-Pad.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del deslizador.
 * @param value Referencia al valor flotante actual.
 * @param minVal Valor mínimo permitido.
 * @param maxVal Valor máximo permitido.
 * @param step Incremento por paso de D-Pad.
 * @param fmt Formato printf para mostrar el valor.
 * @return true si el valor cambió en este fotograma.
 */
bool SliderFloat(UIContext& ctx, std::string_view label, float& value,
                 float minVal, float maxVal, float step = 0.05f,
                 const char* fmt = "%.2f");

/**
 * @brief Deslizador numérico entero con soporte táctil y ajuste fino por D-Pad.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del deslizador.
 * @param value Referencia al valor entero actual.
 * @param minVal Valor mínimo permitido.
 * @param maxVal Valor máximo permitido.
 * @param step Incremento entero por paso de D-Pad.
 * @return true si el valor cambió en este fotograma.
 */
bool SliderInt(UIContext& ctx, std::string_view label, int& value,
               int minVal, int maxVal, int step = 1);

/**
 * @brief Selector cíclico horizontal (< Opción >) ideal para menús de configuración con mando.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del selector.
 * @param options Arreglo de etiquetas de opciones.
 * @param optionCount Cantidad de opciones en el arreglo.
 * @param selectedIndex Referencia al índice seleccionado actual.
 * @return true si cambió el índice seleccionado.
 */
bool OptionSelector(UIContext& ctx, std::string_view label,
                    const std::string_view* options, int optionCount,
                    int& selectedIndex);

/**
 * @brief Lista desplegable (Select / Dropdown) con popup diferido sobre el resto de la UI.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del desplegable.
 * @param options Arreglo de etiquetas de opciones.
 * @param optionCount Cantidad de opciones en el arreglo.
 * @param selectedIndex Referencia al índice seleccionado actual.
 * @return true si cambió el índice seleccionado.
 */
bool Dropdown(UIContext& ctx, std::string_view label,
              const std::string_view* options, int optionCount,
              int& selectedIndex);

/**
 * @brief Campo de entrada de texto conectado al teclado virtual del sistema (SoftwareKeyboard).
 * @param ctx Contexto de interfaz de usuario activo.
 * @param label Etiqueta descriptiva del campo.
 * @param buffer Búfer de caracteres editable.
 * @param bufferCapacity Capacidad máxima del búfer en bytes.
 * @param placeholder Texto guía mostrado cuando el búfer está vacío.
 * @param numericOnly Indica si se restringe la entrada a caracteres numéricos.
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
 * @param ctx Contexto de interfaz de usuario activo.
 * @param id Identificador único de la barra de pestañas.
 * @param tabs Arreglo de etiquetas de pestañas.
 * @param tabCount Cantidad de pestañas.
 * @param activeTab Referencia al índice de pestaña activa.
 * @return true si cambió la pestaña activa.
 */
bool TabBar(UIContext& ctx, std::string_view id,
            const std::string_view* tabs, int tabCount,
            int& activeTab);

/**
 * @brief Asocia un tooltip diferido al último widget dibujado cuando está en hover o enfocado.
 * @param ctx Contexto de interfaz de usuario activo.
 * @param text Texto informativo del tooltip.
 */
void Tooltip(UIContext& ctx, std::string_view text);

} // namespace Neleo::UI
