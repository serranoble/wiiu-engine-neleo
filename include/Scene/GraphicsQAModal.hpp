#pragma once

#include "Scene/ModalStack.hpp"
#include "Core/Diagnostics/SelfTestTypes.hpp"
#include "Graphics/UIComponents.hpp"
#include <array>
#include <cstddef>

namespace Neleo {

/**
 * @brief Modal selector unificado del Laboratorio Gráfico QA (Suites G1 a G15).
 *
 * Se abre desde un único botón en SceneMenu sobre ModalStack, manteniendo limpio el menú principal.
 * Permite navegar por las 15 Suites de validación (CGP + RTR4 + GEA 4a Ed.) con D-Pad o pantalla táctil.
 */
class GraphicsQAModal final : public ISceneOverlay {
public:
    static constexpr size_t SUITE_COUNT = 16u;
    static constexpr size_t PAGE_COUNT = 2u;
    static constexpr size_t PAGE0_COUNT = 8u;
    static constexpr size_t PAGE1_COUNT = SUITE_COUNT - PAGE0_COUNT;

    [[nodiscard]] static constexpr size_t GetPageStart(size_t page) noexcept {
        return (page == 0u) ? 0u : ((page == 1u) ? PAGE0_COUNT : SUITE_COUNT);
    }

    [[nodiscard]] static constexpr size_t GetPageCount(size_t page) noexcept {
        return (page == 0u) ? PAGE0_COUNT : ((page == 1u) ? PAGE1_COUNT : 0u);
    }

    [[nodiscard]] static constexpr size_t GetPageForSuite(size_t suiteIndex) noexcept {
        return (suiteIndex < PAGE0_COUNT) ? 0u : 1u;
    }

    GraphicsQAModal();
    ~GraphicsQAModal() override = default;

    void OnAttach() override;
    void Update(float dt) override;
    void Render() override;

    [[nodiscard]] const char* GetOverlayName() const noexcept override {
        return "GraphicsQAModal";
    }

private:
    struct SuiteEntry {
        const char* code;
        const char* title;
        const char* refBooks;
        bool implemented;
    };

    void SwitchPage(size_t newPage) noexcept;
    void LaunchSelectedSuite();
    void LogSelfTestFailuresToConsole() const noexcept;

    std::array<SuiteEntry, SUITE_COUNT> m_suites{};
    size_t m_activePage{0u};
    size_t m_selectedIndex{0u};
    UIButton m_closeButton;
    float m_noticeTimer{0.0f};
    Diagnostics::EngineSelfTestReport m_selfTestReport{};
    uint32_t m_selectedFailureIndex{0u};
};

} // namespace Neleo
