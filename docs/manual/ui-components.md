# Suite de Componentes UI (`Neleo::UI`)

La librería `Neleo::UI` proporciona un sistema completo de interfaz gráfica inmediata y declarativa **Zero-Alloc (0 bytes en el heap a 60 FPS)**, diseñado para construir menús de configuración, HUDs, inventarios y diálogos modales tanto en **Nintendo Wii U (GX2)** como en **Windows x64 (OpenGL 3.3 Core)** sin dependencias externas.

## Características Principales

- **Layout estilo Flexbox/Grid (`UILayoutStack`):** `BeginPanel`, `BeginVStack`, `BeginHStack`, `BeginGrid`, `BeginScrollView` (con recorte por hardware `Render2D::PushClipRect`/`PopClipRect`), `Spacer`, `Separator` y `SectionHeader`.
- **Navegación Dual (Mando + Táctil/Ratón):** Foco espacial automático con D-Pad / Stick izquierdo (con *auto-repeat*), atajos `L`/`R` en `TabBar`, ajuste fino en sliders y soporte táctil/ratón simultáneo mediante `BuildUIInputFrame`.
- **Capas Diferidas y Notificaciones:** `Dropdown` y `Tooltip` se renderizan en `UIContext::EndFrame()` sobre el resto de la UI; `PushToast` gestiona notificaciones temporales en esquina superior derecha.
- **Teclado Virtual y Modales:** `TextInput` se conecta a `SoftwareKeyboard::Show` (`nn::swkbd` en Wii U) vía `DispatchUIFrameSideEffects`; `UIDialogOverlay` integra alertas y confirmaciones en `ModalStack`.
- **Temas en Vivo:** 3 presets incluidos (`DarkNeon`, `LightClean`, `HighContrast`) aplicables con `ctx.SetThemePreset(...)`.

## Catálogo de Componentes

| Categoría | Componentes |
| :--- | :--- |
| **Contenedores** | `BeginPanel`/`EndPanel`, `BeginVStack`/`BeginHStack`/`BeginGrid`/`EndStack`, `BeginScrollView`/`EndScrollView`, `Card`, `NineSlicePanel` |
| **Tipografía y Datos** | `Heading` (bitmap o SDF), `Text`, `TextWrapped`, `Badge`, `ProgressBar` (determinada e indeterminada) |
| **Formularios y Acciones** | `Button`, `ToggleSwitch`, `Checkbox`, `RadioGroup`, `SliderFloat`, `SliderInt`, `OptionSelector`, `Dropdown`, `TextInput` |
| **Navegación y Feedback** | `TabBar`, `Tooltip`, `UIContext::PushToast`, `UIDialogOverlay::CreateAlert` / `CreateConfirm` |

## Ejemplo Rápido (Menú de Configuración)

```cpp
Render2D::Begin();
m_ui.BeginFrame(BuildUIInputFrame(dt));
UI::BeginPanel(m_ui, "CONFIGURACION", UI::UIRect(140.0f, 80.0f, 1000.0f, 560.0f));
UI::TabBar(m_ui, "tabs", kTabs, 3, m_activeTab);
UI::ToggleSwitch(m_ui, "V-SYNC", m_vsync);
UI::SliderFloat(m_ui, "BRILLO", m_brightness, 0.5f, 1.5f);
if (UI::Button(m_ui, "GUARDAR", UI::UIVariant::Success)) {
    m_ui.PushToast("AJUSTES GUARDADOS", UI::UIVariant::Success);
}
UI::EndPanel(m_ui);
m_ui.EndFrame();
Render2D::End();
DispatchUIFrameSideEffects(m_ui);
```
