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
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/UI/UIToolkit.hpp"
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

    return report;
}

} // namespace Neleo::Diagnostics
