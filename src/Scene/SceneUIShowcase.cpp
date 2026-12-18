#include "Scene/SceneUIShowcase.hpp"
#include "Scene/SceneMenu.hpp"
#include "Scene/SceneManager.hpp"
#include "Scene/UIInputBridge.hpp"
#include "Scene/UIDialogOverlay.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/UI/UIWidgets.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

namespace Neleo {

SceneUIShowcase::SceneUIShowcase() {
    ResetDefaults();
}

void SceneUIShowcase::OnEnter() {
    m_ui.SetThemePreset(static_cast<UI::UIThemePreset>(m_themePreset));
    m_ui.PushToast("UI SUITE LISTA (L/R CAMBIA PESTANA)", UI::UIVariant::Success, 3.0f);
}

void SceneUIShowcase::ResetDefaults() noexcept {
    m_qualityIndex = 1;
    m_aaIndex = 2;
    m_vsync = true;
    m_bloom = true;
    m_brightness = 1.0f;
    m_showFps = true;
    m_masterVol = 85;
    m_bgmVol = 70;
    m_sfxVol = 90;
    m_muteAll = false;
    m_audioOut = 0;
    std::snprintf(m_playerName, sizeof(m_playerName), "NELEO_PLAYER");
    m_sensitivity = 1.2f;
    m_invertY = false;
    m_rumble = true;
    m_themePreset = 0;
    m_selectedCard = 0;
}

void SceneUIShowcase::Update(float dt) {
    m_time += dt;
    m_input = BuildUIInputFrame(dt);
    if (m_input.cancelPressed && !m_ui.IsDropdownOpen(UI::HashId("ANTI-ALIASING", 0x165667B1u))) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneMenu>());
    }
}

void SceneUIShowcase::Render() {
    Render2D::Begin();
    Render2D::DrawRect(0, 0, 1280, 720, ColorRGBA{8, 12, 22, 255});

    m_ui.BeginFrame(m_input);

    const UI::UIRect rootPanel(60.0f, 36.0f, 1160.0f, 648.0f);
    UI::BeginPanel(m_ui, "NELEO::UI SHOWCASE & CONFIGURACION", rootPanel, 16.0f, 10.0f);

    static constexpr std::string_view kTabs[] = {"VIDEO", "AUDIO", "CONTROLES", "CATALOGO"};
    UI::TabBar(m_ui, "showcase_tabs", kTabs, 4, m_activeTab);
    UI::Separator(m_ui, 2.0f);

    if (m_activeTab == 0) {
        static constexpr std::string_view kQualities[] = {"BAJA", "MEDIA", "ALTA", "ULTRA"};
        static constexpr std::string_view kAAs[] = {"OFF", "FXAA", "TAA", "MSAA 2X"};
        UI::SectionHeader(m_ui, "AJUSTES GRAFICOS");
        UI::OptionSelector(m_ui, "CALIDAD GLOBAL", kQualities, 4, m_qualityIndex);
        UI::Dropdown(m_ui, "ANTI-ALIASING", kAAs, 4, m_aaIndex);
        UI::ToggleSwitch(m_ui, "SINCRONIZACION VERTICAL (V-SYNC)", m_vsync);
        UI::ToggleSwitch(m_ui, "BLOOM CINEMATOGRAFICO", m_bloom);
        UI::SliderFloat(m_ui, "BRILLO GAMMA", m_brightness, 0.5f, 1.5f, 0.05f, "%.2f");
        UI::Checkbox(m_ui, "MOSTRAR TELEMETRIA FPS", m_showFps);
        UI::Spacer(m_ui, 6.0f);
        UI::ProgressBar(m_ui, "MEMORIA VRAM ESTIMADA (62%)", 0.62f, UI::UIVariant::Primary);
    } else if (m_activeTab == 1) {
        static constexpr std::string_view kAudioModes[] = {"ESTEREO", "AURICULARES", "SURROUND"};
        UI::SectionHeader(m_ui, "MEZCLADOR DE AUDIO");
        UI::SliderInt(m_ui, "VOLUMEN MAESTRO", m_masterVol, 0, 100, 5);
        UI::SliderInt(m_ui, "MUSICA (BGM)", m_bgmVol, 0, 100, 5);
        UI::SliderInt(m_ui, "EFECTOS (SFX)", m_sfxVol, 0, 100, 5);
        UI::ToggleSwitch(m_ui, "SILENCIAR TODO", m_muteAll);
        UI::SectionHeader(m_ui, "SALIDA DE AUDIO");
        UI::RadioGroup(m_ui, "audio_out", kAudioModes, 3, m_audioOut, true);
        UI::Spacer(m_ui, 8.0f);
        if (UI::Button(m_ui, "PROBAR NOTIFICACION TOAST", UI::UIVariant::Success, false, 340.0f, 40.0f)) {
            m_ui.PushToast("AUDIO CALIBRADO CORRECTAMENTE", UI::UIVariant::Success, 2.5f);
        }
        UI::Tooltip(m_ui, "Emite una notificacion Toast temporal en esquina superior derecha");
    } else if (m_activeTab == 2) {
        UI::SectionHeader(m_ui, "PERFIL Y CONTROLES");
        UI::TextInput(m_ui, "NOMBRE JUGADOR", m_playerName, sizeof(m_playerName), "ESCRIBE TU NOMBRE");
        UI::SliderFloat(m_ui, "SENSIBILIDAD CAMARA", m_sensitivity, 0.2f, 3.0f, 0.1f, "%.1f");
        UI::Checkbox(m_ui, "INVERTIR EJE Y", m_invertY);
        UI::Checkbox(m_ui, "VIBRACION HAPTICA (RUMBLE)", m_rumble);
        UI::Spacer(m_ui, 12.0f);
        if (UI::Button(m_ui, "RESTAURAR VALORES POR DEFECTO", UI::UIVariant::Danger, false, 380.0f, 42.0f)) {
            SceneManager::Instance().GetModalStack().Push(
                UIDialogOverlay::CreateConfirm(
                    "RESTAURAR AJUSTES",
                    "Se restableceran todas las opciones de Video, Audio y Controles a sus valores iniciales.",
                    "RESTAURAR", "CANCELAR",
                    [this]() {
                        ResetDefaults();
                        m_ui.SetThemePreset(UI::UIThemePreset::DarkNeon);
                        m_ui.PushToast("VALORES RESTAURADOS", UI::UIVariant::Warning, 2.5f);
                    },
                    nullptr, true));
        }
    } else {
        static constexpr std::string_view kPresets[] = {"DARK NEON", "LIGHT CLEAN", "HIGH CONTRAST"};
        UI::SectionHeader(m_ui, "TEMA VISUAL EN VIVO");
        if (UI::OptionSelector(m_ui, "PRESET DE TEMA", kPresets, 3, m_themePreset)) {
            m_ui.SetThemePreset(static_cast<UI::UIThemePreset>(m_themePreset));
            m_ui.PushToast("TEMA ACTUALIZADO", UI::UIVariant::Primary, 2.0f);
        }

        UI::BeginGrid(m_ui, 3, 74.0f, 80.0f, 10.0f, 0.0f);
        if (UI::Card(m_ui, "card_0", "PERFIL RENDIMIENTO", "60 FPS / PBR LITE", "ACTIVO", UI::UIVariant::Success, m_selectedCard == 0)) {
            m_selectedCard = 0;
        }
        if (UI::Card(m_ui, "card_1", "PERFIL CALIDAD", "SOMBRAS + BLOOM", "PRO", UI::UIVariant::Primary, m_selectedCard == 1)) {
            m_selectedCard = 1;
        }
        if (UI::Card(m_ui, "card_2", "PERFIL PORTATIL", "AHORRO BATERIA", "ECO", UI::UIVariant::Warning, m_selectedCard == 2)) {
            m_selectedCard = 2;
        }
        UI::EndStack(m_ui);

        UI::BeginScrollView(m_ui, "showcase_scroll", 250.0f, 6.0f, 8.0f);
        for (int i = 0; i < 12; ++i) {
            char labelBuf[48]{};
            std::snprintf(labelBuf, sizeof(labelBuf), "ELEMENTO DESPLAZABLE #%02d", i + 1);
            if (UI::Button(m_ui, labelBuf, (i % 2 == 0) ? UI::UIVariant::Secondary : UI::UIVariant::Primary, false, 0.0f, 34.0f)) {
                m_ui.PushToast(labelBuf, UI::UIVariant::Primary, 1.5f);
            }
        }
        UI::EndScrollView(m_ui);
    }

    UI::Spacer(m_ui, 6.0f);
    if (UI::Button(m_ui, "< VOLVER AL MENU", UI::UIVariant::Danger, false, 260.0f, 38.0f)) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneMenu>());
    }

    UI::EndPanel(m_ui);
    m_ui.EndFrame();

    Render2D::End();
    DispatchUIFrameSideEffects(m_ui, m_playerName, sizeof(m_playerName));
}

} // namespace Neleo
