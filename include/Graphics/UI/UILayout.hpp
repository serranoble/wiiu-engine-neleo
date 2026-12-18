#pragma once

/**
 * @file UILayout.hpp
 * @ingroup engine_graphics
 * @brief Pila de contenedores de layout (VStack, HStack, Grid, ScrollView) Zero-Alloc.
 */

#include "Graphics/UI/UIToolkit.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace Neleo::UI {

/**
 * @brief Tipo de contenedor de layout activo en la pila.
 */
enum class UILayoutKind : uint8_t {
    VStack     = 0,
    HStack     = 1,
    Grid       = 2,
    Panel      = 3,
    ScrollView = 4
};

/**
 * @brief Estado de un contenedor apilado en UILayoutStack.
 */
struct UILayoutContainer {
    UILayoutKind kind{UILayoutKind::VStack};
    UIRect bounds{};
    UIRect contentRect{};
    float cursorX{0.0f};
    float cursorY{0.0f};
    float gap{8.0f};
    float padding{0.0f};
    int columns{1};
    int cellIndex{0};
    float cellWidth{0.0f};
    float cellHeight{0.0f};
    float maxLineExtent{0.0f};
    float scrollOffsetY{0.0f};
    float contentHeight{0.0f};
    uint32_t scrollId{0u};
    bool clipped{false};
};

/**
 * @brief Pila determinista de contenedores de layout con profundidad fija (Zero-Alloc).
 */
class UILayoutStack {
public:
    static constexpr uint32_t MAX_DEPTH = 16u;

    /**
     * @brief Reinicia la pila con un lienzo raíz vertical.
     * @param rootBounds Rectángulo raíz del lienzo virtual.
     */
    void Reset(const UIRect& rootBounds) noexcept {
        m_depth = 0u;
        PushVStack(rootBounds, 8.0f, 0.0f);
    }

    /**
     * @brief Apila un contenedor vertical (VStack).
     */
    void PushVStack(const UIRect& bounds, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::VStack, bounds, gap, padding, 1, 0.0f, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor horizontal (HStack).
     */
    void PushHStack(const UIRect& bounds, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::HStack, bounds, gap, padding, 1, 0.0f, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor de rejilla uniforme (Grid).
     */
    void PushGrid(const UIRect& bounds, int columns, float rowHeight, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::Grid, bounds, gap, padding, (columns > 0) ? columns : 1, rowHeight, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor desplazable verticalmente (ScrollView).
     */
    void PushScrollView(uint32_t scrollId, const UIRect& bounds, float scrollOffsetY,
                        float gap = 8.0f, float padding = 8.0f) noexcept {
        PushContainer(UILayoutKind::ScrollView, bounds, gap, padding, 1, 0.0f, scrollId, scrollOffsetY, true);
    }

    /**
     * @brief Desapila el contenedor superior y opcionalmente reporta su altura total de contenido.
     * @param outContentHeight Puntero opcional para recibir la altura consumida.
     */
    void Pop(float* outContentHeight = nullptr) noexcept {
        if (m_depth == 0u) return;
        const UILayoutContainer& top = m_containers[m_depth - 1u];
        if (outContentHeight) {
            *outContentHeight = top.contentHeight;
        }
        if (m_depth > 1u) {
            --m_depth;
        } else {
            m_depth = 0u;
        }
    }

    /**
     * @brief Reserva un rectángulo alineado a píxeles dentro del contenedor activo y avanza el cursor.
     * @param width Ancho solicitado (<= 0 usa el ancho disponible completo o el ancho de celda en Grid).
     * @param height Alto solicitado (<= 0 usa cellHeight en Grid o 38 px por defecto).
     * @return Rectángulo UIRect asignado.
     */
    [[nodiscard]] UIRect Allocate(float width, float height) noexcept {
        if (m_depth == 0u) {
            return UIRect(0.0f, 0.0f, (width > 0.0f) ? width : 120.0f, (height > 0.0f) ? height : 38.0f);
        }

        UILayoutContainer& c = m_containers[m_depth - 1u];
        if (c.kind == UILayoutKind::Grid) {
            const int col = c.cellIndex % c.columns;
            const int row = c.cellIndex / c.columns;
            const float w = (width > 0.0f) ? std::min(width, c.cellWidth) : c.cellWidth;
            const float h = (height > 0.0f) ? height : c.cellHeight;
            const float x = SnapToPixel(c.contentRect.x + static_cast<float>(col) * (c.cellWidth + c.gap));
            const float y = SnapToPixel(c.contentRect.y + static_cast<float>(row) * (c.cellHeight + c.gap));
            ++c.cellIndex;
            const float bottom = (y - c.contentRect.y) + h + c.padding * 2.0f;
            if (bottom > c.contentHeight) {
                c.contentHeight = bottom;
            }
            return UIRect(x, y, w, h);
        }

        if (c.kind == UILayoutKind::HStack) {
            const float w = (width > 0.0f) ? width : 120.0f;
            const float h = (height > 0.0f) ? height : c.contentRect.h;
            const UIRect r(c.cursorX, c.cursorY, w, h);
            c.cursorX = SnapToPixel(c.cursorX + r.w + c.gap);
            if (r.h > c.maxLineExtent) {
                c.maxLineExtent = r.h;
            }
            c.contentHeight = std::max(c.contentHeight, c.maxLineExtent + c.padding * 2.0f);
            return r;
        }

        // VStack / Panel / ScrollView
        const float w = (width > 0.0f) ? std::min(width, c.contentRect.w) : c.contentRect.w;
        const float h = (height > 0.0f) ? height : 38.0f;
        const UIRect r(c.cursorX, c.cursorY, w, h);
        c.cursorY = SnapToPixel(c.cursorY + r.h + c.gap);
        const float consumed = (c.cursorY - (c.contentRect.y - c.scrollOffsetY)) + c.padding;
        if (consumed > c.contentHeight) {
            c.contentHeight = consumed;
        }
        return r;
    }

    /**
     * @brief Inserta un espacio vacío en la dirección principal del contenedor activo.
     * @param size Tamaño en píxeles virtuales.
     */
    void Spacer(float size) noexcept {
        if (m_depth == 0u || size <= 0.0f) return;
        UILayoutContainer& c = m_containers[m_depth - 1u];
        if (c.kind == UILayoutKind::HStack) {
            c.cursorX = SnapToPixel(c.cursorX + size);
        } else {
            c.cursorY = SnapToPixel(c.cursorY + size);
            const float consumed = (c.cursorY - (c.contentRect.y - c.scrollOffsetY)) + c.padding;
            if (consumed > c.contentHeight) {
                c.contentHeight = consumed;
            }
        }
    }

    /**
     * @brief Devuelve el área útil interior del contenedor activo.
     */
    [[nodiscard]] UIRect CurrentContentRect() const noexcept {
        if (m_depth == 0u) return UIRect(0.0f, 0.0f, CANVAS_WIDTH, CANVAS_HEIGHT);
        return m_containers[m_depth - 1u].contentRect;
    }

    /**
     * @brief Devuelve la referencia al contenedor superior (o nullptr si la pila está vacía).
     */
    [[nodiscard]] const UILayoutContainer* Top() const noexcept {
        return (m_depth > 0u) ? &m_containers[m_depth - 1u] : nullptr;
    }

    [[nodiscard]] uint32_t GetDepth() const noexcept { return m_depth; }
    [[nodiscard]] bool IsEmpty() const noexcept { return m_depth == 0u; }

private:
    void PushContainer(UILayoutKind kind, const UIRect& bounds, float gap, float padding,
                       int columns, float rowHeight, uint32_t scrollId, float scrollOffsetY, bool clipped) noexcept {
        if (m_depth >= MAX_DEPTH) return;
        UILayoutContainer c{};
        c.kind = kind;
        c.bounds = bounds;
        c.contentRect = bounds.Inset(padding, padding);
        c.gap = SnapToPixel(gap);
        c.padding = SnapToPixel(padding);
        c.columns = (columns > 0) ? columns : 1;
        c.cellIndex = 0;
        c.scrollId = scrollId;
        c.scrollOffsetY = scrollOffsetY;
        c.clipped = clipped;
        c.cursorX = c.contentRect.x;
        c.cursorY = SnapToPixel(c.contentRect.y - scrollOffsetY);
        c.contentHeight = c.padding * 2.0f;

        if (kind == UILayoutKind::Grid) {
            const float totalGap = static_cast<float>(c.columns - 1) * c.gap;
            c.cellWidth = SnapToPixel(std::max(1.0f, (c.contentRect.w - totalGap) / static_cast<float>(c.columns)));
            c.cellHeight = (rowHeight > 0.0f) ? SnapToPixel(rowHeight) : 38.0f;
        }

        m_containers[m_depth++] = c;
    }

    std::array<UILayoutContainer, MAX_DEPTH> m_containers{};
    uint32_t m_depth{0u};
};

} // namespace Neleo::UI
