#include "Graphics/2D/Camera2D.hpp"
#include "Graphics/2D/TextureAtlas2D.hpp"
#include "Graphics/2D/SpriteBatch2D.hpp"
#include "Graphics/2D/TilemapRenderSystem.hpp"
#include "Graphics/2D/SpriteRenderSystem.hpp"
#include "Core/ECS/Components/Transform2DComponent.hpp"
#include "Core/ECS/Components/SpriteComponent.hpp"
#include "Core/ECS/Components/SpriteAnimatorComponent.hpp"
#include "Core/ECS/Components/TilemapComponent.hpp"
#include "Core/ECS/Components/ParallaxLayerComponent.hpp"
#include "Core/ECS/Systems/SpriteAnimationSystem.hpp"
#include "Core/Physics/Physics2DTypes.hpp"
#include "Core/Physics/SpatialHashGrid2D.hpp"
#include "Core/ECS/Components/Collider2DComponent.hpp"
#include "Core/ECS/Components/RigidBody2DComponent.hpp"
#include "Core/ECS/Systems/Physics2DSystem.hpp"
#include "Core/ECS/Systems/CharacterController2D.hpp"
#include "Core/Diagnostics/EngineSelfTestSuite.hpp"
#include "Core/Diagnostics/CoreSelfTest.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/JobSystem.hpp"
#include "Core/ResourceMonitor.hpp"
#include "Core/Physics/PhysicsSelfTest.hpp"
#include "Audio/AudioSelfTest.hpp"
#include "Input/InputSelfTest.hpp"
#include "Graphics/GraphicsSelfTest.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Core/Config/PlatformTier.hpp"
#include "Graphics/UI/UIToolkit.hpp"
#include "Graphics/UI/UIStyle.hpp"
#include "Graphics/UI/UILayout.hpp"
#include "Graphics/UI/UIContext.hpp"
#include "Core/AI/AISelfTest.hpp"
#include "Net/NetSocket.hpp"
#include "Net/NetSelfTest.hpp"
#include "Scene/ModalStack.hpp"
#include "Scene/GraphicsQAModal.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/Config/CVarRegistry.hpp"
#include "Framework/Debug/DebugConsole.hpp"
#include "Framework/Debug/ScreenshotCapture.hpp"
#include <array>
#include <cmath>
#include <memory>

namespace Neleo::Diagnostics {

namespace {

class SelfClosingTestOverlay final : public ISceneOverlay {
public:
    explicit SelfClosingTestOverlay(ModalStack& owner) noexcept : m_owner(owner) {}
    void Update(float /*dt*/) override { m_owner.Pop(); }
    void Render() override {}
    [[nodiscard]] const char* GetOverlayName() const noexcept override { return "SelfClosingOverlay"; }
private:
    ModalStack& m_owner;
};

} // namespace

EngineSelfTestReport EngineSelfTestSuite::RunAll() {
    EngineSelfTestReport report{};
    report.Reset();

    // 1. engine_core (3 verificadores existentes + 4 CoreSelfTest = 7 pruebas)
    {
        const bool ok = MemoryManager::Instance().VerifyMemoryIntegrity();
        report.Record("CORE", "MEMORY_MANAGER", ok, ok ? "MEM2/ARENAS OK" : "FALLO MEMORY MANAGER");
    }
    {
        const bool ok = ECSWorld::VerifyECSIntegrity();
        report.Record("CORE", "ECS_WORLD", ok, ok ? "ENTITIES/COMPONENTS OK" : "FALLO ECS WORLD");
    }
    {
        const bool ok = JobSystem::VerifyJobSystemIntegrity();
        report.Record("CORE", "JOB_SYSTEM", ok, ok ? "SMP WORKERS OK" : "FALLO JOB SYSTEM");
    }
    CoreSelfTest::RunAll(report);

    // 2. engine_physics (2 pruebas)
    Physics::PhysicsSelfTest::RunAll(report);

    // 3. engine_audio (2 pruebas)
    Audio::AudioSelfTest::RunAll(report);

    // 4. engine_input (2 pruebas)
    Input::InputSelfTest::RunAll(report);

    // 5. engine_graphics (8 GraphicsSelfTest + 2 verificadores existentes = 10 pruebas)
    Graphics::GraphicsSelfTest::RunAll(report);
    {
        const bool ok = StaticMesh::VerifyMeshIntegrity();
        report.Record("GFX", "STATIC_MESH_INT", ok, ok ? "WMESH HEADER/STRIDE OK" : "FALLO STATIC MESH");
    }
    {
        const bool ok = UI::UIToolkit::VerifyUIToolkitIntegrity();
        report.Record("GFX", "UI_TOOLKIT_INT", ok, ok ? "LAYOUT/WIDGETS OK" : "FALLO UI TOOLKIT");
    }
    {
        UI::UILayoutStack layout;
        layout.Reset(UI::UIRect(0.0f, 0.0f, 400.0f, 300.0f));
        const UI::UIRect r1 = layout.Allocate(0.0f, 40.0f);
        layout.Spacer(10.0f);
        const UI::UIRect r2 = layout.Allocate(100.0f, 30.0f);
        layout.PushGrid(UI::UIRect(0.0f, 0.0f, 208.0f, 100.0f), 2, 40.0f, 8.0f, 0.0f);
        const UI::UIRect g0 = layout.Allocate(0.0f, 0.0f);
        const UI::UIRect g1 = layout.Allocate(0.0f, 0.0f);
        layout.Pop();
        const bool ok = (r1.w == 400.0f && r1.h == 40.0f) &&
                        (r2.y == 58.0f && r2.w == 100.0f) &&
                        (g0.w == 100.0f && g1.x == 108.0f && g1.w == 100.0f);
        report.Record("GFX", "UI_LAYOUT_STACK_AND_GRID", ok, ok ? "VSTACK/GRID/SPACER OK" : "FALLO UI LAYOUT");
    }
    {
        UI::UIContext ctx;
        UI::UIInputFrame in{};
        ctx.BeginFrame(in);
        const uint32_t idA = UI::HashId("btn_a");
        const uint32_t idB = UI::HashId("btn_b");
        ctx.RegisterFocusable(idA, UI::UIRect(100.0f, 100.0f, 200.0f, 40.0f), false);
        ctx.RegisterFocusable(idB, UI::UIRect(100.0f, 160.0f, 200.0f, 40.0f), false);
        ctx.EndFrame();

        in.navDown = true;
        ctx.BeginFrame(in);
        const bool movedDown = (ctx.GetFocusedId() == idB);
        ctx.RegisterFocusable(idA, UI::UIRect(100.0f, 100.0f, 200.0f, 40.0f), false);
        ctx.RegisterFocusable(idB, UI::UIRect(100.0f, 160.0f, 200.0f, 40.0f), false);
        ctx.EndFrame();

        in.navDown = false;
        in.navUp = true;
        ctx.BeginFrame(in);
        const bool movedUp = (ctx.GetFocusedId() == idA);
        ctx.EndFrame();

        const bool ok = movedDown && movedUp;
        report.Record("GFX", "UI_CONTEXT_FOCUS_NAV", ok, ok ? "SPATIAL FOCUS NAV OK" : "FALLO UI FOCUS");
    }
    {
        UI::UIContext ctx;
        const std::string_view opts[] = {"OP1", "OP2", "OP3"};
        ctx.OpenDropdown(42u, UI::UIRect(10.0f, 10.0f, 200.0f, 36.0f), opts, 3, 0);
        UI::UIInputFrame in{};
        in.navDown = true;
        ctx.BeginFrame(in);
        in.navDown = false;
        in.confirmPressed = true;
        ctx.BeginFrame(in);
        int picked = -1;
        const bool consumed = ctx.ConsumeDropdownResult(42u, picked);
        ctx.PushToast("TEST TOAST", UI::UIVariant::Success, 2.0f);
        const bool ok = consumed && (picked == 1) && !ctx.IsDropdownOpen(42u);
        report.Record("GFX", "UI_DROPDOWN_AND_TOAST", ok, ok ? "DROPDOWN/TOAST OK" : "FALLO UI DROPDOWN");
    }
    {
        const auto& dark = UI::GetPresetStyle(UI::UIThemePreset::DarkNeon);
        const auto& light = UI::GetPresetStyle(UI::UIThemePreset::LightClean);
        const auto& hc = UI::GetPresetStyle(UI::UIThemePreset::HighContrast);
        const uint32_t h1 = UI::HashId("VIDEO");
        const uint32_t h2 = UI::HashId("AUDIO");
        const bool ok = (dark.surface.r != light.surface.r) &&
                        (hc.focusBorderWidth >= 4.0f) &&
                        (h1 != 0u && h2 != 0u && h1 != h2);
        report.Record("GFX", "UI_THEME_PRESETS_HASH", ok, ok ? "3 PRESETS + FNV1A OK" : "FALLO UI PRESETS");
    }

    // 6. engine_ai (2 pruebas)
    AI::AISelfTest::RunAll(report);

    // 7. engine_net (1 suite compuesta + 3 NetSelfTest = 4 pruebas)
    {
        const bool ok = NetPlatform::VerifyNetIntegrity();
        report.Record("NET", "NET_PLATFORM_INT", ok, ok ? "HAL/BITSTREAM/REPL OK" : "FALLO ENGINE_NET");
    }
    Net::NetSelfTest::RunAll(report);

    // 8. engine_framework (2 pruebas: ModalStack anti bleed-through + ResourceMonitor)
    {
        ModalStack stack;
        const bool pushed = stack.Push(std::make_unique<SelfClosingTestOverlay>(stack));
        const bool blockedBefore = stack.IsBlockingSceneUpdate() && stack.IsBlockingSceneInput() && (stack.GetDepth() == 1u);
        stack.Update(0.016f);
        // Tras auto-cerrarse en Update(), la pila queda vacía pero blockedBefore impide bleed-through en el mismo frame
        const bool closedCleanly = stack.IsEmpty() && !stack.IsBlockingSceneUpdate();
        const bool ok = pushed && blockedBefore && closedCleanly;
        report.Record("FW", "MODAL_STACK_LIFECYCLE", ok, ok ? "PUSH/SELF-POP/NO-BLEED OK" : "FALLO MODAL STACK");
    }
    {
        const auto& m = ResourceMonitor::Instance().GetMetrics();
        const bool ok = std::isfinite(m.fps) &&
                        std::isfinite(m.mem1Percent) && (m.mem1Percent >= 0.0f) && (m.mem1Percent <= 100.0f) &&
                        std::isfinite(m.mem2Percent) && (m.mem2Percent >= 0.0f) && (m.mem2Percent <= 100.0f);
        report.Record("FW", "RESOURCE_MONITOR_FINITE", ok, ok ? "TELEMETRIA FINITA OK" : "FALLO RESOURCE MONITOR");
    }
    {
        // [Fase 4a] DebugConsole + ScreenshotCapture TGA/BGR + Zero-Alloc verification
        const size_t allocsBefore = MemoryManager::Instance().GetActiveAllocationCount();

        auto& console = DebugConsole::Instance();
        const bool wasOpen = console.IsOpen();
        console.SetOpen(false);
        console.ClearLog();
        for (int i = 1; i <= 20; ++i) {
            StackString<32> line{};
            line.Format("LINE_%02d", i);
            console.PushLine(line.string_view());
        }
        const bool ringOk = (console.GetLogLineCount() == DebugConsole::MAX_HISTORY_LINES) &&
                            (console.GetLogLine(0) == "LINE_05") &&
                            (console.GetLogLine(15) == "LINE_20");

        std::array<uint8_t, ScreenshotCapture::TGA_HEADER_BYTES> tgaHdr{};
        ScreenshotCapture::BuildTgaHeader24(4u, 4u, tgaHdr);
        const bool hdrOk = (tgaHdr[2] == 2u) &&
                           (tgaHdr[12] == 4u) && (tgaHdr[13] == 0u) &&
                           (tgaHdr[14] == 4u) && (tgaHdr[15] == 0u) &&
                           (tgaHdr[16] == 24u);

        const std::array<uint8_t, 16u * 4u> syntheticRgba = {
            1u, 2u, 3u, 255u,  4u, 5u, 6u, 255u,  7u, 8u, 9u, 255u,  10u, 11u, 12u, 255u
        };
        std::array<uint8_t, 4u * 3u> bgrRow{};
        ScreenshotCapture::ConvertRgbaRowToBgr24(syntheticRgba.data(), 4u, bgrRow.data());
        const bool bgrOk = (bgrRow[0] == 3u && bgrRow[1] == 2u && bgrRow[2] == 1u) &&
                           (bgrRow[3] == 6u && bgrRow[4] == 5u && bgrRow[5] == 4u);

        auto& cvars = CVarRegistry::Instance();
        if (!cvars.Find("sys.pause")) {
            cvars.RegisterBool("sys.pause", false, "SelfTest sys.pause");
        }
        const bool prevPause = cvars.GetBool("sys.pause", false);
        cvars.SetBool("sys.pause", false);
        const bool cmdOk = console.SubmitCommand("sys.pause") && cvars.GetBool("sys.pause", false);
        cvars.SetBool("sys.pause", prevPause);

        console.ClearLog();
        console.SetOpen(wasOpen);

        const size_t allocsAfter = MemoryManager::Instance().GetActiveAllocationCount();
        const bool zeroAllocOk = (allocsBefore == allocsAfter);
        const bool ok = ringOk && hdrOk && bgrOk && cmdOk && zeroAllocOk;
        report.Record("FW", "DEBUG_CONSOLE_AND_CAPTURE", ok,
                      ok ? "CONSOLE/TGA24/ZERO-ALLOC OK" : "FALLO DEBUG CONSOLE/CAPTURE");
    }
    {
        // Validación de partición en 2 listas de GraphicsQAModal (G1-G8 y G9-G15) + claves de pestañas
        const bool pageCountOk = (GraphicsQAModal::PAGE_COUNT == 2u) &&
                                 (GraphicsQAModal::GetPageStart(0u) == 0u) &&
                                 (GraphicsQAModal::GetPageCount(0u) == 8u) &&
                                 (GraphicsQAModal::GetPageStart(1u) == 8u) &&
                                 (GraphicsQAModal::GetPageCount(1u) == 7u) &&
                                 ((GraphicsQAModal::GetPageCount(0u) + GraphicsQAModal::GetPageCount(1u)) ==
                                  GraphicsQAModal::SUITE_COUNT) &&
                                 (GraphicsQAModal::GetPageCount(2u) == 0u);
        const bool mappingOk = (GraphicsQAModal::GetPageForSuite(0u) == 0u) &&
                               (GraphicsQAModal::GetPageForSuite(7u) == 0u) &&
                               (GraphicsQAModal::GetPageForSuite(8u) == 1u) &&
                               (GraphicsQAModal::GetPageForSuite(14u) == 1u);
        const auto& loc = LocalizationManager::Instance();
        const std::string_view tabCore = loc.Get("qa.tab.core");
        const std::string_view tabAdv  = loc.Get("qa.tab.advanced");
        const bool locOk = !tabCore.empty() && (tabCore != "qa.tab.core") &&
                           !tabAdv.empty()  && (tabAdv != "qa.tab.advanced");
        const bool ok = pageCountOk && mappingOk && locOk;
        report.Record("FW", "QA_MODAL_DUAL_LIST", ok,
                      ok ? "2 LISTAS (8+7) + LOC OK" : "FALLO PARTICION QA MODAL");
    }
    {
        // [2D Ola 1] Validación de TextureAtlas2D + SpriteBatch2D (sortKey, batching CPU y 9-slice)
        const size_t allocsBefore = MemoryManager::Instance().GetActiveAllocationCount();

        TextureAtlas2D atlas;
        GX2Texture dummyTexA{};
        GX2Texture dummyTexB{};
        atlas.Init(&dummyTexA, 128u, 128u, TextureFilter2D::Nearest);
        const int32_t heroIdx = atlas.AddRegion("hero", 0u, 0u, 32u, 32u, true, 0.5f, 0.5f);
        const uint32_t gridCount = atlas.AddUniformGrid(16u, 16u, 4u, 2u, 0u, true);
        const SpriteRegion* heroReg = atlas.GetRegion(static_cast<uint32_t>(heroIdx));
        const bool atlasOk = (heroIdx == 0) && (gridCount == 8u) &&
                             (atlas.FindRegion("hero") == 0) && (heroReg != nullptr) &&
                             (heroReg->u0 > 0.0f) && (heroReg->u1 < 0.25f);

        const uint64_t kBack  = SpriteBatch2D::ComputeSortKey(-1, 0, BlendMode2D::Alpha, TextureFilter2D::Nearest, 100u);
        const uint64_t kFront = SpriteBatch2D::ComputeSortKey(1, 0, BlendMode2D::Alpha, TextureFilter2D::Nearest, 100u);
        const uint64_t kOrder = SpriteBatch2D::ComputeSortKey(1, 5, BlendMode2D::Additive, TextureFilter2D::Bilinear, 100u);
        const bool sortOk = (kBack < kFront) && (kFront < kOrder);

        SpriteBatch2D& batch = SpriteBatch2D::Instance();
        batch.BeginOrtho(1280.0f, 720.0f);
        batch.DrawRegion(atlas, 0u, 100.0f, 100.0f, 64.0f, 64.0f, 0.5f, ColorRGBA{255, 255, 255, 255}, 0, 1);
        SpriteDrawDesc d2{};
        d2.texture = &dummyTexB;
        d2.x = 200.0f; d2.y = 150.0f; d2.w = 32.0f; d2.h = 32.0f;
        d2.sortingLayer = 1; d2.orderInLayer = 0;
        batch.Draw(d2);
        batch.DrawNineSlice(atlas, 0u, NineSliceBorders{4.0f, 4.0f, 4.0f, 4.0f},
                            300.0f, 200.0f, 96.0f, 64.0f, ColorRGBA{255, 255, 255, 255}, 2, 0);
        const uint32_t runs = batch.BuildBatchesCPU();
        const bool batchOk = (runs == 3u) && (batch.GetLastSpriteCount() == 11u) &&
                             (batch.GetBuiltVertexCount() == 66u);
        batch.End();

        const size_t allocsAfter = MemoryManager::Instance().GetActiveAllocationCount();
        const bool ok = atlasOk && sortOk && batchOk && (allocsBefore == allocsAfter);
        report.Record("GFX", "RENDER_2D_SPRITE_BATCH_AND_ATLAS", ok,
                      ok ? "ATLAS/SORTKEY/9SLICE/ZERO-ALLOC OK" : "FALLO SPRITEBATCH2D/ATLAS");
    }
    {
        // [2D Ola 1] Validación de Camera2D (ScreenToWorld <-> WorldToScreen, Bounds y Deadzone)
        Camera2D cam;
        cam.SetViewport(1280.0f, 720.0f);
        cam.SetPosition(640.0f, 360.0f);
        cam.SetZoom(2.0f);
        cam.SetRotation(0.25f);

        float wx = 0.0f, wy = 0.0f;
        float sx = 0.0f, sy = 0.0f;
        cam.ScreenToWorld(800.0f, 250.0f, wx, wy);
        cam.WorldToScreen(wx, wy, sx, sy);
        const bool roundtripOk = (std::abs(sx - 800.0f) < 0.01f) && (std::abs(sy - 250.0f) < 0.01f);

        const Rect2D vis = cam.GetVisibleWorldBounds();
        const bool visOk = vis.Contains(640.0f, 360.0f) && (vis.w > 600.0f) && (vis.h > 300.0f);

        cam.SetRotation(0.0f);
        cam.SetWorldBounds(0.0f, 0.0f, 2000.0f, 1200.0f, true);
        cam.SetPosition(10.0f, 10.0f);
        const bool boundsOk = (cam.GetPositionX() >= 320.0f) && (cam.GetPositionY() >= 180.0f);

        float mat[16]{};
        cam.BuildViewProjectionMatrix(mat);
        const bool matOk = (std::abs(mat[15] - 1.0f) < 0.001f);

        const bool ok = roundtripOk && visOk && boundsOk && matOk;
        report.Record("GFX", "CAMERA_2D_PROJECTION_AND_BOUNDS", ok,
                      ok ? "SCREEN<->WORLD/BOUNDS/ORTHO OK" : "FALLO CAMERA2D");
    }
    {
        // [2D Ola 2] Validación de ECS 2D: SpriteAnimationSystem (PingPong + eventos), Tilemap culling y Paralaje
        ECSWorld world2D;
        TextureAtlas2D tileset;
        GX2Texture dummyTex{};
        tileset.Init(&dummyTex, 128u, 128u, TextureFilter2D::Nearest);
        tileset.AddUniformGrid(16u, 16u, 8u, 8u, 0u, true);

        const Entity hero = world2D.CreateEntity();
        world2D.AddComponent<Transform2DComponent>(hero, 160.0f, 90.0f);
        auto& sp = world2D.AddComponent<SpriteComponent>(hero);
        sp.atlas = &tileset;
        sp.width = 32.0f;
        sp.height = 32.0f;
        auto& anim = world2D.AddComponent<SpriteAnimatorComponent>(hero);
        anim.AddClip(10u, 4u, 10.0f, SpriteAnimPlaybackMode::PingPong);
        anim.eventFrameMask = (1u << 2u);
        anim.Play(0u, true);

        const size_t allocsBefore = MemoryManager::Instance().GetActiveAllocationCount();

        SpriteAnimationSystem::Update(world2D, 0.1f); // frame 1
        const uint32_t f1 = sp.regionIndex;
        SpriteAnimationSystem::Update(world2D, 0.1f); // frame 2 (evento)
        const bool ev2 = anim.eventTriggeredThisStep;
        SpriteAnimationSystem::Update(world2D, 0.1f); // frame 3
        SpriteAnimationSystem::Update(world2D, 0.1f); // frame 2 (ping-pong regreso)
        const bool animOk = (f1 == 11u) && ev2 && (sp.regionIndex == 12u);

        Tilemap2DData mapData;
        mapData.Init(64u, 32u, 32.0f, 32.0f, &tileset);
        for (uint32_t ty = 0u; ty < 32u; ++ty) {
            for (uint32_t tx = 0u; tx < 64u; ++tx) {
                mapData.SetTile(tx, ty, 1u, TILE_SOLID);
            }
        }
        const Entity mapEnt = world2D.CreateEntity();
        auto& tmComp = world2D.AddComponent<TilemapComponent>(mapEnt);
        tmComp.data = &mapData;

        const Entity bgEnt = world2D.CreateEntity();
        auto& bg = world2D.AddComponent<ParallaxLayerComponent>(bgEnt);
        bg.atlas = &tileset;
        bg.tileWidth = 160.0f;
        bg.tileHeight = 180.0f;

        Camera2D cam;
        cam.SetViewport(320.0f, 180.0f);
        cam.SetPosition(160.0f, 90.0f);

        SpriteBatch2D& batch = SpriteBatch2D::Instance();
        batch.Begin(cam);
        const uint32_t culledTiles = TilemapRenderSystem::RenderAll(world2D, cam, batch);
        const uint32_t drawnSprites = SpriteRenderSystem::RenderSprites(world2D, cam, batch);
        const uint32_t drawnParallax = SpriteRenderSystem::RenderParallax(world2D, cam, batch);
        batch.BuildBatchesCPU();
        batch.End();

        const size_t allocsAfter = MemoryManager::Instance().GetActiveAllocationCount();
        const bool cullOk = (culledTiles > 0u) && (culledTiles <= 80u) &&
                            (drawnSprites == 1u) && (drawnParallax >= 2u);
        const bool ok = animOk && cullOk && (allocsBefore == allocsAfter);
        report.Record("GFX", "TILEMAP_2D_CULLING_AND_ANIMATION", ok,
                      ok ? "ANIM/CULLING/PARALLAX/ZERO-ALLOC OK" : "FALLO ECS/TILEMAP 2D");
    }
    {
        // [2D Ola 3] Validación de Física 2D (AABB/Circle/OBB SAT, SweptAABB, SpatialHash2D, Physics2DSystem y Character2D)
        const size_t allocsBefore = MemoryManager::Instance().GetActiveAllocationCount();

        const auto mAABB = TestAABB2D(AABB2D::FromCenter(0.0f, 0.0f, 10.0f, 10.0f),
                                      AABB2D::FromCenter(15.0f, 0.0f, 10.0f, 10.0f));
        const auto mCirc = TestCircle2D(Circle2D{0.0f, 0.0f, 10.0f}, Circle2D{15.0f, 0.0f, 10.0f});
        const auto mOBB  = TestOBB2DSAT(OBB2D{0.0f, 0.0f, 10.0f, 10.0f, 0.785398f},
                                        OBB2D{12.0f, 0.0f, 10.0f, 10.0f, 0.0f});
        const auto swept = SweptAABB2D(AABB2D::FromCenter(0.0f, 0.0f, 5.0f, 5.0f),
                                       40.0f, 0.0f,
                                       AABB2D::FromCenter(25.0f, 0.0f, 5.0f, 5.0f));
        const bool geomOk = mAABB.hit && mCirc.hit && mOBB.hit &&
                            swept.hit && (swept.t > 0.35f && swept.t < 0.40f);

        SpatialHashGrid2D grid;
        grid.SetCellSize(64.0f);
        grid.Clear();
        grid.Insert(42u, AABB2D::FromCenter(10.0f, 10.0f, 8.0f, 8.0f));
        uint32_t ids[8]{};
        const uint32_t found = grid.Query(AABB2D::FromCenter(12.0f, 12.0f, 10.0f, 10.0f), ids, 8u);
        const bool gridOk = (found == 1u) && (ids[0] == 42u);

        ECSWorld physWorld;
        const Entity floorEnt = physWorld.CreateEntity();
        physWorld.AddComponent<Transform2DComponent>(floorEnt, 100.0f, 200.0f);
        auto& fCol = physWorld.AddComponent<Collider2DComponent>(floorEnt);
        fCol.halfW = 200.0f; fCol.halfH = 16.0f;
        auto& fRb = physWorld.AddComponent<RigidBody2DComponent>(floorEnt);
        fRb.type = Body2DType::Static;

        const Entity boxEnt = physWorld.CreateEntity();
        physWorld.AddComponent<Transform2DComponent>(boxEnt, 100.0f, 165.0f);
        auto& bCol = physWorld.AddComponent<Collider2DComponent>(boxEnt);
        bCol.halfW = 16.0f; bCol.halfH = 16.0f;
        auto& bRb = physWorld.AddComponent<RigidBody2DComponent>(boxEnt);
        bRb.type = Body2DType::Dynamic;

        uint32_t totalContacts = 0u;
        for (int s = 0; s < 10; ++s) {
            totalContacts += Physics2DSystem::Step(physWorld, 1.0f / 60.0f);
        }
        const bool physOk = (totalContacts > 0u) && bRb.grounded;

        Tilemap2DData map;
        map.Init(16u, 8u, 32.0f, 32.0f, nullptr);
        for (uint32_t tx = 0u; tx < 16u; ++tx) {
            map.SetTile(tx, 5u, 1u, TILE_SOLID);
        }
        Character2DState ch{};
        ch.x = 64.0f; ch.y = 144.0f;
        Character2DConfig chCfg{};
        Character2DInput chIn{};
        chIn.moveX = 1.0f;
        CharacterController2D::Update(ch, chIn, &map, chCfg, 1.0f / 60.0f);
        const bool charOk = ch.grounded && (ch.x > 64.0f);

        const size_t allocsAfter = MemoryManager::Instance().GetActiveAllocationCount();
        const bool ok = geomOk && gridOk && physOk && charOk && (allocsBefore == allocsAfter);
        report.Record("PHYS", "PHYSICS_2D_COLLISION_AND_SWEPT", ok,
                      ok ? "SAT/SWEPT/HASH2D/CHAR2D/ZERO-ALLOC OK" : "FALLO PHYSICS 2D");
    }
    {
        // [v1.2.1] Validación de constantes del ring buffer de sombras instanciadas y reutilización de StaticMesh dinámico
        const bool ringOk = (ShadowMapRendererGX2::SHADOW_INST_RING_FRAMES >= 3u) &&
                            (ShadowMapRendererGX2::SHADOW_INST_MAX_PER_DRAW > 0u) &&
                            (ShadowMapRendererGX2::SHADOW_INST_RING_CAPACITY ==
                             ShadowMapRendererGX2::SHADOW_INST_RING_FRAMES * ShadowMapRendererGX2::SHADOW_INST_MAX_PER_FRAME);

        StaticMesh dynMesh;
        std::vector<MeshVertex> verts(3);
        verts[0].pos[0] = 0.0f; verts[0].pos[1] = 0.0f; verts[0].pos[2] = 0.0f;
        verts[1].pos[0] = 1.0f; verts[1].pos[1] = 0.0f; verts[1].pos[2] = 0.0f;
        verts[2].pos[0] = 0.0f; verts[2].pos[1] = 1.0f; verts[2].pos[2] = 0.0f;
        std::vector<uint32_t> idxs{0u, 1u, 2u};
        const bool created = dynMesh.CreateFromVertices(verts, idxs);
        const uint32_t capV = dynMesh.GetVBOCapacityBytes();
        const uint32_t capI = dynMesh.GetIBOCapacityBytes();
        const size_t allocsBefore = MemoryManager::Instance().GetActiveAllocationCount();
        verts[2].pos[1] = 2.0f;
        const bool updated = created && dynMesh.UpdateDynamicVertices(verts, idxs);
        const bool reusedCap = updated && (dynMesh.GetVBOCapacityBytes() == capV) && (dynMesh.GetIBOCapacityBytes() == capI);
        const size_t allocsAfter = MemoryManager::Instance().GetActiveAllocationCount();
        StaticMesh movedMesh(std::move(dynMesh));
        const bool moveCapOk = (movedMesh.GetVBOCapacityBytes() == capV) && (movedMesh.GetIBOCapacityBytes() == capI) &&
                               (dynMesh.GetVBOCapacityBytes() == 0u) && (dynMesh.GetIBOCapacityBytes() == 0u);
        movedMesh.Destroy();

        const TierBudgetProfile wiiuTier = PlatformCapabilities::GetProfile(QualityTier::Tier0_ConsoleWiiU);
        const bool tierOk = (wiiuTier.hdrRenderWidth == 960u) && (wiiuTier.hdrRenderHeight == 540u) && (wiiuTier.csmCascadeCount == 1u);

        const bool ok = ringOk && reusedCap && moveCapOk && (allocsBefore == allocsAfter) && tierOk;
        report.Record("GFX", "V121_SHADOW_INST_DYNMESH_TIER", ok,
                      ok ? "INST-SHADOW-RING/DYNMESH-REUSE/TIER0-540P OK" : "FALLO V121 GFX INVARIANTS");
    }

    return report;
}

} // namespace Neleo::Diagnostics
