#include "Scene/GameScene2D.hpp"
#include "Core/ECS/Systems/SpriteAnimationSystem.hpp"
#include "Graphics/2D/SpriteRenderSystem.hpp"
#include "Graphics/2D/TilemapRenderSystem.hpp"
#include "Graphics/Render2D.hpp"

namespace Neleo {

void GameScene2D::OnEnter() {
    SpriteBatch2D::Instance().Init();
    m_camera.SetViewport(1280.0f, 720.0f);
    m_camera.SetPosition(640.0f, 360.0f);
    m_camera.SetYDown(true);
    OnGame2DInit();
}

void GameScene2D::OnExit() {
    OnGame2DExit();
}

void GameScene2D::Update(float dt) {
    SpriteAnimationSystem::Update(m_world, dt);
    SpriteAnimationSystem::UpdateTilemapAnimations(m_world, dt);
    m_particles2D.Update(dt);
    OnGame2DUpdate(dt);
}

void GameScene2D::Render() {
    SpriteBatch2D& batch = SpriteBatch2D::Instance();
    batch.Begin(m_camera);
    SpriteRenderSystem::RenderParallax(m_world, m_camera, batch);
    TilemapRenderSystem::RenderAll(m_world, m_camera, batch);
    SpriteRenderSystem::RenderSprites(m_world, m_camera, batch);
    m_particles2D.Render(batch);
    OnGame2DRenderWorld(batch, m_camera);
    batch.End();
    batch.NextFrame();

    Render2D::Begin();
    OnGame2DRenderHUD();
    Render2D::End();
}

} // namespace Neleo
