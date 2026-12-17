#pragma once

/**
 * @file SceneQA_2DEngine.hpp
 * @ingroup engine_framework
 * @brief Escena de validación interactiva G16 para el subsistema 2D profesional.
 */

#include "Scene/GameScene2D.hpp"
#include "Core/ECS/Components/TilemapComponent.hpp"
#include "Core/ECS/Systems/CharacterController2D.hpp"
#include "Graphics/2D/TextureAtlas2D.hpp"

namespace Neleo {

/**
 * @brief Suite QA G16: demuestra Tilemap2D, CharacterController2D, Physics2DSystem, Light2DSystem y ParticleSystem2D.
 */
class SceneQA_2DEngine final : public GameScene2D {
public:
    SceneQA_2DEngine() = default;
    ~SceneQA_2DEngine() override = default;

    [[nodiscard]] std::string GetSceneName() const override {
        return "G16: Motor 2D Profesional";
    }

protected:
    void OnGame2DInit() override;
    void OnGame2DUpdate(float dt) override;
    void OnGame2DRenderWorld(SpriteBatch2D& batch, const Camera2D& camera) override;
    void OnGame2DRenderHUD() override;

private:
    Tilemap2DData m_tilemap{};
    Character2DState m_player{};
    Character2DConfig m_playerCfg{};
    float m_elapsed{0.0f};
    uint32_t m_lastContacts{0u};
};

} // namespace Neleo
