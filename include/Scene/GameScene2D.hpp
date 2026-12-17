#pragma once

/**
 * @file GameScene2D.hpp
 * @ingroup engine_framework
 * @brief Clase base reutilizable para escenas y videojuegos 2D con ECS, física y SpriteBatch2D.
 */

#include "Scene/IScene.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/Color.hpp"
#include "Graphics/2D/Camera2D.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include "Graphics/2D/Light2DSystem.hpp"
#include "Graphics/2D/ParticleSystem2D.hpp"

namespace Neleo {

/**
 * @brief Escena base 2D orientada a datos que orquesta ECSWorld, Camera2D, SpriteBatch2D y HUD.
 */
class GameScene2D : public IScene {
public:
    GameScene2D() = default;
    ~GameScene2D() override = default;

    GameScene2D(const GameScene2D&) = delete;
    GameScene2D& operator=(const GameScene2D&) = delete;
    GameScene2D(GameScene2D&&) = delete;
    GameScene2D& operator=(GameScene2D&&) = delete;

    void OnEnter() final;
    void OnExit() final;
    void Update(float dt) final;
    void Render() final;

    [[nodiscard]] bool ClearsFramebuffer() const noexcept override { return false; }

protected:
    virtual void OnGame2DInit() {}
    virtual void OnGame2DExit() {}
    virtual void OnGame2DUpdate(float /*dt*/) {}
    virtual void OnGame2DRenderWorld(SpriteBatch2D& /*batch*/, const Camera2D& /*camera*/) {}
    virtual void OnGame2DRenderHUD() {}

    ECSWorld m_world;
    Camera2D m_camera;
    Light2DSystem m_lights2D;
    ParticleSystem2D m_particles2D;
    ColorRGBA m_clearColor{18, 24, 38, 255};
};

} // namespace Neleo
