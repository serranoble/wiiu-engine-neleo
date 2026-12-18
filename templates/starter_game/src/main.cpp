#include "NeleoEngine.hpp"
#include <memory>

namespace {

class StarterScene final : public Neleo::IScene {
public:
    void OnEnter() override {
        m_ui.SetThemePreset(Neleo::UI::UIThemePreset::DarkNeon);
        m_ui.PushToast("NELEO STARTER READY", Neleo::UI::UIVariant::Success, 2.5f);
    }

    void Update(float dt) override {
        m_input = Neleo::BuildUIInputFrame(dt);
    }

    void Render() override {
        Neleo::Render2D::Begin();
        Neleo::Render2D::DrawRect(0, 0, 1280, 720, Neleo::ColorRGBA{10, 14, 24, 255});

        m_ui.BeginFrame(m_input);
        const Neleo::UI::UIRect panel(260.0f, 120.0f, 760.0f, 480.0f);
        Neleo::UI::BeginPanel(m_ui, "MI PRIMER JUEGO CON NELEO::ENGINE", panel, 20.0f, 12.0f);

        Neleo::UI::Heading(m_ui, "BIENVENIDO AL SDK", Neleo::UI::TextScale::Large);
        Neleo::UI::Text(m_ui, "Plantilla minima lista para Wii U y Windows x64.", Neleo::UI::TextScale::Normal, true);
        Neleo::UI::Separator(m_ui, 4.0f);

        Neleo::UI::ToggleSwitch(m_ui, "MUSICA DE FONDO", m_musicEnabled);
        Neleo::UI::SliderInt(m_ui, "DIFICULTAD", m_difficulty, 1, 5, 1);
        Neleo::UI::Spacer(m_ui, 12.0f);

        if (Neleo::UI::Button(m_ui, "PROBAR ACCION", Neleo::UI::UIVariant::Primary, false, 280.0f, 42.0f)) {
            m_ui.PushToast("ACCION EJECUTADA", Neleo::UI::UIVariant::Primary, 2.0f);
        }

        Neleo::UI::EndPanel(m_ui);
        m_ui.EndFrame();

        Neleo::Render2D::End();
        Neleo::DispatchUIFrameSideEffects(m_ui);
    }

private:
    Neleo::UI::UIContext m_ui{};
    Neleo::UI::UIInputFrame m_input{};
    bool m_musicEnabled{true};
    int m_difficulty{2};
};

} // namespace

int main() {
    auto& sceneMgr = Neleo::SceneManager::Instance();
    sceneMgr.SetHomeMenuFactory([]() {
        return std::make_unique<StarterScene>();
    });

    Neleo::Engine engine;
    if (engine.Init()) {
        engine.Run();
    }
    return 0;
}
