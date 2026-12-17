#include "Scene/GraphicsQAModal.hpp"
#include "Scene/SceneQA_PipelineTextures.hpp"
#include "Scene/SceneQA_LightingPBR.hpp"
#include "Scene/SceneQA_Shadows.hpp"
#include "Scene/SceneQA_EnvironmentWater.hpp"
#include "Scene/SceneQA_PostProcessAlpha.hpp"
#include "Scene/SceneQA_StressCulling.hpp"
#include "Scene/SceneQA_ProceduralNPR.hpp"
#include "Scene/SceneQA_RaytracingBVH.hpp"
#include "Scene/SceneQA_GameplaySystems.hpp"
#include "Scene/SceneQA_PhysicsAudioStreaming.hpp"
#include "Scene/SceneQA_LightProbesAnim4thEd.hpp"
#include "Scene/SceneQA_RTR4_MaterialsAA.hpp"
#include "Scene/SceneQA_RTR4_ShadowsSSAO.hpp"
#include "Scene/SceneQA_RTR4_AtmoPostNPR.hpp"
#include "Scene/SceneQA_RTR4_ClusteredDecals.hpp"
#include "Scene/SceneQA_2DEngine.hpp"
#include "Scene/SceneManager.hpp"
#include "Core/Diagnostics/EngineSelfTestSuite.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include "Core/StackString.hpp"
#include "Framework/Debug/DebugConsole.hpp"
#include "Input/InputManager.hpp"
#include "Audio/AudioManager.hpp"
#include "Graphics/Render2D.hpp"
#include "Graphics/Color.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

namespace Neleo {

namespace {
constexpr int kModalX = 110;
constexpr int kModalY = 56;
constexpr int kModalW = 1060;
constexpr int kModalH = 608;
constexpr int kTabY   = 126;
constexpr int kTabH   = 34;
constexpr int kTabGap = 16;
constexpr int kListX  = 140;
constexpr int kListY  = 172;
constexpr int kRowW   = 1000;
constexpr int kTabW   = (kRowW - kTabGap) / 2;
constexpr int kRowH   = 44;
constexpr int kRowGap = 8;
} // namespace

GraphicsQAModal::GraphicsQAModal()
    : m_closeButton(975, 608, 165, 40, NELEO_LOC("qa.btn_close"), 2) {
    m_suites = {{
        {"G1", "qa.suite.g1", "CGP 4-6 / RTR4 2,4,6", true},
        {"G2", "qa.suite.g2", "CGP 7,10 / RTR4 5,9",  true},
        {"G3", "qa.suite.g3", "CGP 8 / RTR4 7",       true},
        {"G4", "qa.suite.g4", "CGP 9,15 / RTR4 10,13",true},
        {"G5", "qa.suite.g5", "CGP 14 / RTR4 5,8,12", true},
        {"G6", "qa.suite.g6", "CGP 4.9 / RTR4 18-19", true},
        {"G7", "qa.suite.g7", "CGP 12,14 / RTR4 15",  true},
        {"G8", "qa.suite.g8", "CGP 16 / RTR4 11,22",  true},
        {"G9", "qa.suite.g9", "GEA 12-16 (OBB/Hinge/Anim/WScene)", true},
        {"G10", "qa.suite.g10", "GEA 4th Ed. 14.6, 15.6, 17.3 (CCD/Cloth/.wchunk/Stems)", true},
        {"G11", "qa.suite.g11", "GEA 4th Ed. 13.7-13.12, 17.7, SH L2 (Cornell/Anim/ECS)", true},
        {"G12", "qa.suite.g12", "RTR4 5,6,8,9,10 (FXAA/LUT/IBL/POM/CC/Cloth/BC5)", true},
        {"G13", "qa.suite.g13", "RTR4 7,11 (CSM/SkinShadow/Poisson/SSAO/UV2)", true},
        {"G14", "qa.suite.g14", "RTR4 12-15 (Atmo/Karis/DoF/MBlur/GodRays/SoftPart/Sobel/SDF)", true},
        {"G15", "qa.suite.g15", "RTR4 16-20,22 (Clustered48/BVH/Portal/Occ/GPUProf/Pick/Decals)", true},
        {"G16", "2D Engine: Sprites, Tilemap, Phys2D", "GEA Cap.10-14 + RTR4 Cap.5-6/13/22", true}
    }};

    m_closeButton.SetColors(
        ColorRGBA{55, 22, 28, 235},
        ColorRGBA{175, 45, 55, 245},
        ColorRGBA::Red(),
        ColorRGBA::Yellow(),
        ColorRGBA::White()
    );
}

void GraphicsQAModal::LogSelfTestFailuresToConsole() const noexcept {
    if (m_selfTestReport.failedCount == 0u) {
        return;
    }
    auto& console = DebugConsole::Instance();
    const uint32_t stored = (m_selfTestReport.totalCount < Diagnostics::EngineSelfTestReport::CAPACITY)
                                ? m_selfTestReport.totalCount
                                : static_cast<uint32_t>(Diagnostics::EngineSelfTestReport::CAPACITY);
    for (uint32_t i = 0u; i < stored; ++i) {
        const auto& item = m_selfTestReport.items[i];
        if (!item.passed) {
            StackString<DebugConsole::LINE_CAP> line{};
            line.Format("[SELFTEST FAIL] %s/%s: %s", item.subsystem, item.name, item.detail);
            console.PushLine(line.string_view());
        }
    }
}

void GraphicsQAModal::OnAttach() {
    m_selfTestReport = Diagnostics::EngineSelfTestSuite::RunAll();
    m_selectedFailureIndex = 0u;
    LogSelfTestFailuresToConsole();
}

void GraphicsQAModal::SwitchPage(size_t newPage) noexcept {
    if (newPage >= PAGE_COUNT || newPage == m_activePage) {
        return;
    }
    const size_t oldStart = GetPageStart(m_activePage);
    const size_t localRow = (m_selectedIndex >= oldStart) ? (m_selectedIndex - oldStart) : 0u;
    m_activePage = newPage;
    const size_t newStart = GetPageStart(newPage);
    const size_t newCount = GetPageCount(newPage);
    m_selectedIndex = newStart + ((localRow < newCount) ? localRow : (newCount - 1u));
    AudioManager::Instance().PlayClick();
}

void GraphicsQAModal::LaunchSelectedSuite() {
    if (m_selectedIndex >= SUITE_COUNT) return;

    if (!m_suites[m_selectedIndex].implemented) {
        AudioManager::Instance().PlayClick();
        m_noticeTimer = 2.4f;
        return;
    }

    AudioManager::Instance().PlayClick();
    if (m_selectedIndex == 0u) {
        // SceneManager::ChangeScene() invoca ModalStack::Clear() y destruye `this`; retornar de inmediato.
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_PipelineTextures>());
        return;
    }
    if (m_selectedIndex == 1u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_LightingPBR>());
        return;
    }
    if (m_selectedIndex == 2u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_Shadows>());
        return;
    }
    if (m_selectedIndex == 3u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_EnvironmentWater>());
        return;
    }
    if (m_selectedIndex == 4u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_PostProcessAlpha>());
        return;
    }
    if (m_selectedIndex == 5u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_StressCulling>());
        return;
    }
    if (m_selectedIndex == 6u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_ProceduralNPR>());
        return;
    }
    if (m_selectedIndex == 7u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_RaytracingBVH>());
        return;
    }
    if (m_selectedIndex == 8u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_GameplaySystems>());
        return;
    }
    if (m_selectedIndex == 9u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_PhysicsAudioStreaming>());
        return;
    }
    if (m_selectedIndex == 10u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_LightProbesAnim4thEd>());
        return;
    }
    if (m_selectedIndex == 11u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_RTR4_MaterialsAA>());
        return;
    }
    if (m_selectedIndex == 12u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_RTR4_ShadowsSSAO>());
        return;
    }
    if (m_selectedIndex == 13u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_RTR4_AtmoPostNPR>());
        return;
    }
    if (m_selectedIndex == 14u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_RTR4_ClusteredDecals>());
        return;
    }
    if (m_selectedIndex == 15u) {
        SceneManager::Instance().ChangeScene(std::make_unique<SceneQA_2DEngine>());
        return;
    }
}

void GraphicsQAModal::Update(float dt) {
    if (m_noticeTimer > 0.0f) {
        m_noticeTimer -= dt;
        if (m_noticeTimer < 0.0f) m_noticeTimer = 0.0f;
    }

    const auto& touch = InputManager::Instance().GetTouchState();
    if (m_closeButton.Update(touch, "CERRAR QA MODAL")) {
        SceneManager::Instance().GetModalStack().Pop();
        return;
    }

    // Selección táctil directa sobre pestañas o filas visibles de la lista activa
    if (touch.justPressed) {
        const int tx = static_cast<int>(touch.x);
        const int ty = static_cast<int>(touch.y);
        if (ty >= kTabY && ty <= (kTabY + kTabH)) {
            if (tx >= kListX && tx <= (kListX + kTabW)) {
                SwitchPage(0u);
                return;
            }
            if (tx >= (kListX + kTabW + kTabGap) && tx <= (kListX + kRowW)) {
                SwitchPage(1u);
                return;
            }
        }
        if (tx >= kListX && tx <= (kListX + kRowW)) {
            const size_t pageStart = GetPageStart(m_activePage);
            const size_t pageCount = GetPageCount(m_activePage);
            for (size_t localIdx = 0; localIdx < pageCount; ++localIdx) {
                const int ry = kListY + static_cast<int>(localIdx) * (kRowH + kRowGap);
                if (ty >= ry && ty <= (ry + kRowH)) {
                    m_selectedIndex = pageStart + localIdx;
                    LaunchSelectedSuite();
                    return;
                }
            }
        }
    }

    bool navUp = false;
    bool navDown = false;
    bool navPrevPage = false;
    bool navNextPage = false;
    bool confirm = false;
    bool cancel = false;
    bool rerunTests = false;
    bool nextFailure = false;

    for (size_t p = 0; p < InputManager::MAX_PLAYERS; ++p) {
        const auto& pad = InputManager::Instance().GetGamepad(p);
        if (!pad.isConnected) continue;
        if (pad.WasJustPressed(VirtualButton::DPadUp))    navUp = true;
        if (pad.WasJustPressed(VirtualButton::DPadDown))  navDown = true;
        if (pad.WasJustPressed(VirtualButton::DPadLeft)  || pad.WasJustPressed(VirtualButton::L)) navPrevPage = true;
        if (pad.WasJustPressed(VirtualButton::DPadRight) || pad.WasJustPressed(VirtualButton::R)) navNextPage = true;
        if (pad.WasJustPressed(VirtualButton::A) || pad.WasJustPressed(VirtualButton::Plus)) confirm = true;
        if (pad.WasJustPressed(VirtualButton::B))        cancel = true;
        if (pad.WasJustPressed(VirtualButton::X))        rerunTests = true;
        if (pad.WasJustPressed(VirtualButton::Y))        nextFailure = true;
    }

    if (cancel) {
        AudioManager::Instance().PlayClick();
        SceneManager::Instance().GetModalStack().Pop();
        return;
    }
    if (rerunTests) {
        AudioManager::Instance().PlayClick();
        m_selfTestReport = Diagnostics::EngineSelfTestSuite::RunAll();
        m_selectedFailureIndex = 0u;
        LogSelfTestFailuresToConsole();
    }
    if (nextFailure && m_selfTestReport.failedCount > 1u) {
        AudioManager::Instance().PlayClick();
        m_selectedFailureIndex = (m_selectedFailureIndex + 1u) % m_selfTestReport.failedCount;
    }
    if (navPrevPage) {
        SwitchPage((m_activePage + PAGE_COUNT - 1u) % PAGE_COUNT);
    } else if (navNextPage) {
        SwitchPage((m_activePage + 1u) % PAGE_COUNT);
    }
    if (navUp || navDown) {
        const size_t pageStart = GetPageStart(m_activePage);
        const size_t pageCount = GetPageCount(m_activePage);
        const size_t localIdx = (m_selectedIndex >= pageStart && m_selectedIndex < (pageStart + pageCount))
                                    ? (m_selectedIndex - pageStart)
                                    : 0u;
        const size_t nextLocal = navUp
                                     ? ((localIdx + pageCount - 1u) % pageCount)
                                     : ((localIdx + 1u) % pageCount);
        m_selectedIndex = pageStart + nextLocal;
        AudioManager::Instance().PlayClick();
    } else if (confirm) {
        LaunchSelectedSuite();
        return;
    }
}

void GraphicsQAModal::Render() {
    Render2D::Begin();

    // Velo semitransparente sobre la escena de fondo
    Render2D::DrawBox(0, 0, 1280, 720, ColorRGBA{4, 8, 16, 180}, ColorRGBA{0, 0, 0, 0});

    // Marco principal del modal
    Render2D::DrawBox(kModalX, kModalY, kModalW, kModalH, ColorRGBA{12, 22, 38, 245}, ColorRGBA::Cyan());
    Render2D::DrawPixelString(NELEO_LOC("qa.title"), 265, 68, 3, ColorRGBA::Cyan());
    Render2D::DrawPixelString(NELEO_LOC("qa.subtitle"), 175, 102, 2, ColorRGBA::Yellow());

    // Pestañas superiores de las 2 listas (Lista 1: Core G1-G8 | Lista 2: GEA 4a Ed. + RTR4 G9-G15)
    for (size_t tab = 0; tab < PAGE_COUNT; ++tab) {
        const int tabX = (tab == 0u) ? kListX : (kListX + kTabW + kTabGap);
        const bool active = (tab == m_activePage);
        const ColorRGBA tabFill = active ? ColorRGBA{20, 78, 108, 245} : ColorRGBA{16, 28, 44, 215};
        const ColorRGBA tabBorder = active ? ColorRGBA::Yellow() : ColorRGBA{75, 105, 135, 220};
        const ColorRGBA tabText = active ? ColorRGBA::White() : ColorRGBA{175, 195, 215, 255};
        Render2D::DrawBox(tabX, kTabY, kTabW, kTabH, tabFill, tabBorder);
        const char* tabKey = (tab == 0u) ? "qa.tab.core" : "qa.tab.advanced";
        Render2D::DrawPixelString(LocalizationManager::Instance().GetCStr(tabKey),
                                  tabX + 20, kTabY + 10, 2, tabText);
    }

    const size_t pageStart = GetPageStart(m_activePage);
    const size_t pageCount = GetPageCount(m_activePage);
    for (size_t localIdx = 0; localIdx < pageCount; ++localIdx) {
        const size_t i = pageStart + localIdx;
        const auto& suite = m_suites[i];
        const int ry = kListY + static_cast<int>(localIdx) * (kRowH + kRowGap);
        const bool selected = (i == m_selectedIndex);

        const ColorRGBA fill = selected
            ? (suite.implemented ? ColorRGBA{18, 68, 92, 240} : ColorRGBA{52, 42, 26, 235})
            : (suite.implemented ? ColorRGBA{14, 36, 48, 220} : ColorRGBA{22, 28, 38, 200});
        const ColorRGBA border = selected
            ? ColorRGBA::Yellow()
            : (suite.implemented ? ColorRGBA::Cyan() : ColorRGBA{75, 90, 115, 220});

        Render2D::DrawBox(kListX, ry, kRowW, kRowH, fill, border);

        char rowBuf[128];
        std::snprintf(rowBuf, sizeof(rowBuf), "[%s] %s",
                      suite.code, LocalizationManager::Instance().GetCStr(suite.title));
        const ColorRGBA textCol = suite.implemented ? ColorRGBA::White() : ColorRGBA{155, 165, 185, 255};
        Render2D::DrawPixelString(rowBuf, kListX + 14, ry + 7, 2, textCol);

        const char* badge = suite.implemented ? NELEO_LOC_CSTR("qa.badge.active") : NELEO_LOC_CSTR("qa.badge.planned");
        const ColorRGBA badgeCol = suite.implemented ? ColorRGBA{110, 255, 150, 255} : ColorRGBA{215, 175, 95, 255};
        Render2D::DrawPixelString(badge, kListX + 865, ry + 7, 2, badgeCol);

        Render2D::DrawPixelString(suite.refBooks, kListX + 74, ry + 28, 1, ColorRGBA{165, 205, 240, 255});
    }

    if (m_noticeTimer > 0.0f) {
        Render2D::DrawPixelString(NELEO_LOC("qa.notice.planned"),
                                  140, 620, 2, ColorRGBA::Yellow());
    } else {
        uint32_t activeSuites = 0u;
        for (const auto& s : m_suites) {
            if (s.implemented) ++activeSuites;
        }
        char selfTestBuf[128];
        if (m_selfTestReport.AllPassed()) {
            std::snprintf(selfTestBuf, sizeof(selfTestBuf),
                          NELEO_LOC_CSTR("qa.selftest.pass"),
                          m_selfTestReport.passedCount, m_selfTestReport.totalCount,
                          activeSuites, static_cast<unsigned>(SUITE_COUNT));
            Render2D::DrawPixelString(selfTestBuf, 140, 620, 2, ColorRGBA{115, 255, 160, 255});
        } else {
            const auto* fail = m_selfTestReport.GetNthFailure(m_selectedFailureIndex);
            if (!fail) {
                fail = m_selfTestReport.GetFirstFailure();
            }
            std::snprintf(selfTestBuf, sizeof(selfTestBuf),
                          NELEO_LOC_CSTR("qa.selftest.fail"),
                          m_selfTestReport.passedCount, m_selfTestReport.totalCount,
                          fail ? fail->name : "UNKNOWN",
                          fail ? fail->detail : "");
            const int failScale = (std::strlen(selfTestBuf) > 68u) ? 1 : 2;
            Render2D::DrawPixelString(selfTestBuf, 140, (failScale == 1) ? 624 : 620,
                                      failScale, ColorRGBA{255, 95, 95, 255});
            if (m_selfTestReport.failedCount > 1u) {
                char cycleBuf[96];
                std::snprintf(cycleBuf, sizeof(cycleBuf),
                              "FAILURE %u/%u | PRESS (Y) FOR NEXT | ALL FAILURES LOGGED TO DEBUG CONSOLE",
                              static_cast<unsigned>(m_selectedFailureIndex + 1u),
                              static_cast<unsigned>(m_selfTestReport.failedCount));
                Render2D::DrawPixelString(cycleBuf, 140, 642, 1, ColorRGBA::Yellow());
            }
        }
    }

    m_closeButton.Render();
    Render2D::End();
}

} // namespace Neleo
