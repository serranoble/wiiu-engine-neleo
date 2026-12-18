#pragma once

/**
 * @file SceneUIShowcase.hpp
 * @ingroup engine_framework
 * @brief Escena interactiva de catálogo de componentes y menú de configuración Neleo::UI.
 */

#include "Scene/IScene.hpp"
#include "Graphics/UI/UIContext.hpp"

namespace Neleo {

/**
 * @brief Escena demostrativa de la suite Neleo::UI (Video, Audio, Controles, Catálogo/Temas).
 */
class SceneUIShowcase final : public IScene {
public:
    SceneUIShowcase();
    ~SceneUIShowcase() override = default;

    /**
     * @brief Inicializa el contexto de UI y los valores de demostración al entrar en la escena.
     */
    void OnEnter() override;

    /**
     * @brief Actualiza la entrada del usuario y el estado de los controles UI.
     * @param dt Delta de tiempo en segundos.
     */
    void Update(float dt) override;

    /**
     * @brief Renderiza las pestañas y componentes interactivos de Neleo::UI.
     */
    void Render() override;

private:
    void ResetDefaults() noexcept;

    UI::UIContext m_ui{};
    UI::UIInputFrame m_input{};
    float m_time{0.0f};
    int m_activeTab{0};

    // Pestaña Video
    int m_qualityIndex{1};
    int m_aaIndex{2};
    bool m_vsync{true};
    bool m_bloom{true};
    float m_brightness{1.0f};
    bool m_showFps{true};

    // Pestaña Audio
    int m_masterVol{85};
    int m_bgmVol{70};
    int m_sfxVol{90};
    bool m_muteAll{false};
    int m_audioOut{0};

    // Pestaña Controles y Perfil
    char m_playerName[48]{"NELEO_PLAYER"};
    float m_sensitivity{1.2f};
    bool m_invertY{false};
    bool m_rumble{true};

    // Pestaña Catálogo y Temas
    int m_themePreset{0};
    int m_selectedCard{0};
};

} // namespace Neleo
