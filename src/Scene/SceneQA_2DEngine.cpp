#include "Scene/SceneQA_2DEngine.hpp"
#include "Scene/SceneManager.hpp"
#include "Scene/SceneMenu.hpp"
#include "Input/InputManager.hpp"
#include "Core/ECS/Components/Transform2DComponent.hpp"
#include "Core/ECS/Components/Collider2DComponent.hpp"
#include "Core/ECS/Components/RigidBody2DComponent.hpp"
#include "Core/ECS/Systems/Physics2DSystem.hpp"
#include "Graphics/Render2D.hpp"
#include <cstdio>
#include <memory>

namespace Neleo {

void SceneQA_2DEngine::OnGame2DInit() {
    m_tilemap.Init(40u, 22u, 32.0f, 32.0f, nullptr);
    for (uint32_t tx = 0u; tx < 40u; ++tx) {
        m_tilemap.SetTile(tx, 18u, 0u, TILE_SOLID);
        m_tilemap.SetTile(tx, 19u, 0u, TILE_SOLID);
    }
    for (uint32_t tx = 8u; tx < 15u; ++tx) {
        m_tilemap.SetTile(tx, 14u, 0u, TILE_ONE_WAY);
    }
    for (uint32_t tx = 20u; tx < 28u; ++tx) {
        m_tilemap.SetTile(tx, 11u, 0u, TILE_ONE_WAY);
    }

    m_player.x = 240.0f;
    m_player.y = 520.0f;
    m_player.halfW = 14.0f;
    m_player.halfH = 20.0f;

    m_camera.SetViewport(1280.0f, 720.0f);
    m_camera.SetWorldBounds(0.0f, 0.0f, 1280.0f, 704.0f, true);
    m_camera.SetFollowConfig(Camera2DFollowConfig{80.0f, 40.0f, 8.0f, 0.08f, 0.0f});
    m_camera.SetPosition(m_player.x, m_player.y);

    m_lights2D.Clear();
    m_lights2D.SetAmbient(0.25f, 0.28f, 0.35f);
    m_lights2D.AddLight(PointLight2D{m_player.x, m_player.y, 48.0f, 260.0f, 1.0f, 0.85f, 0.6f, 1.2f, true});

    const Entity crate = m_world.CreateEntity();
    m_world.AddComponent<Transform2DComponent>(crate, 420.0f, 260.0f);
    auto& col = m_world.AddComponent<Collider2DComponent>(crate);
    col.halfW = 16.0f;
    col.halfH = 16.0f;
    auto& rb = m_world.AddComponent<RigidBody2DComponent>(crate);
    rb.type = Body2DType::Dynamic;
    rb.restitution = 0.35f;
}

void SceneQA_2DEngine::OnGame2DUpdate(float dt) {
    m_elapsed += dt;
    auto& input = InputManager::Instance();

    if (input.WasActionTriggered(InputAction::Back)) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneMenu>());
        return;
    }

    Character2DInput chIn{};
    const float lx = input.GetLeftStick().x;
    if (lx < -0.2f) chIn.moveX = -1.0f;
    else if (lx > 0.2f) chIn.moveX = 1.0f;

    chIn.jumpPressed = input.WasActionTriggered(InputAction::Jump);
    chIn.jumpHeld = input.IsActionHeld(InputAction::Jump);
    chIn.dropThroughOneWay = (input.GetLeftStick().y < -0.5f);

    const bool wasGrounded = m_player.grounded;
    CharacterController2D::Update(m_player, chIn, &m_tilemap, m_playerCfg, dt);
    if (wasGrounded && !m_player.grounded && m_player.vy < 0.0f) {
        ParticleEmitter2DConfig burst{};
        burst.x = m_player.x;
        burst.y = m_player.y + m_player.halfH;
        burst.minLife = 0.25f;
        burst.maxLife = 0.45f;
        m_particles2D.EmitBurst(burst, 16u);
    }

    if (input.IsActionHeld(InputAction::ZoomOut)) {
        m_camera.SetZoom(m_camera.GetZoom() - 0.8f * dt);
    }
    if (input.IsActionHeld(InputAction::ZoomIn)) {
        m_camera.SetZoom(m_camera.GetZoom() + 0.8f * dt);
    }

    m_camera.Update(dt, m_player.x, m_player.y, m_player.vx, m_player.vy);
    if (PointLight2D* pl = m_lights2D.GetLight(0u)) {
        pl->x = m_player.x;
        pl->y = m_player.y;
    }

    m_lastContacts = Physics2DSystem::Step(m_world, dt, Physics2DConfig{}, &m_tilemap);
}

void SceneQA_2DEngine::OnGame2DRenderWorld(SpriteBatch2D& batch, const Camera2D& /*camera*/) {
    // Renderizado de tiles sólidos y plataformas one-way
    for (uint32_t ty = 0u; ty < m_tilemap.height; ++ty) {
        for (uint32_t tx = 0u; tx < m_tilemap.width; ++tx) {
            const uint8_t f = m_tilemap.GetFlags(tx, ty);
            if (f == TILE_NONE) continue;
            SpriteDrawDesc tile{};
            tile.x = (static_cast<float>(tx) + 0.5f) * m_tilemap.tileWidth;
            tile.y = (static_cast<float>(ty) + 0.5f) * m_tilemap.tileHeight;
            tile.w = m_tilemap.tileWidth - 1.0f;
            tile.h = m_tilemap.tileHeight - 1.0f;
            tile.color = ((f & TILE_ONE_WAY) != 0u)
                ? ColorRGBA{90, 180, 230, 255}
                : ColorRGBA{64, 86, 118, 255};
            tile.sortingLayer = -5;
            batch.Draw(tile);
        }
    }

    // Cajas físicas dinámicas
    m_world.ForEach<Transform2DComponent, Collider2DComponent>(
        [&](Entity, const Transform2DComponent& xf, const Collider2DComponent& col) noexcept {
            SpriteDrawDesc box{};
            box.x = xf.x;
            box.y = xf.y;
            box.w = col.halfW * 2.0f;
            box.h = col.halfH * 2.0f;
            box.color = ColorRGBA{230, 160, 70, 255};
            box.sortingLayer = 1;
            batch.Draw(box);
        });

    // Personaje 2D
    SpriteDrawDesc playerQuad{};
    playerQuad.x = m_player.x;
    playerQuad.y = m_player.y;
    playerQuad.w = m_player.halfW * 2.0f;
    playerQuad.h = m_player.halfH * 2.0f;
    playerQuad.color = m_player.grounded ? ColorRGBA{80, 240, 140, 255} : ColorRGBA{255, 220, 90, 255};
    playerQuad.sortingLayer = 2;
    batch.Draw(playerQuad);
}

void SceneQA_2DEngine::OnGame2DRenderHUD() {
    Render2D::DrawBox(18, 16, 560, 74, ColorRGBA{12, 16, 26, 210}, ColorRGBA{0, 210, 255, 220});
    Render2D::DrawPixelString("G16: MOTOR 2D PROFESIONAL (OLAS 1-5)", 30, 26, 2, ColorRGBA{0, 235, 255, 255});

    char buf[128]{};
    std::snprintf(buf, sizeof(buf), "Sprites:%u  Calls:%u  Part:%u  Zoom:%.2f  B:Volver",
                  SpriteBatch2D::Instance().GetLastSpriteCount(),
                  SpriteBatch2D::Instance().GetLastDrawCallCount(),
                  m_particles2D.GetActiveCount(),
                  m_camera.GetZoom());
    Render2D::DrawPixelString(buf, 30, 52, 2, ColorRGBA{220, 235, 250, 255});
}

} // namespace Neleo
