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
    VStack     = 0, ///< Apilamiento vertical descendente.
    HStack     = 1, ///< Apilamiento horizontal hacia la derecha.
    Grid       = 2, ///< Rejilla uniforme de columnas fijas.
    Panel      = 3, ///< Contenedor de panel con relleno interno.
    ScrollView = 4  ///< Contenedor vertical con desplazamiento y recorte.
};

/**
 * @brief Estado de un contenedor apilado en UILayoutStack.
 */
struct UILayoutContainer {
    UILayoutKind kind{UILayoutKind::VStack}; ///< Tipo de contenedor activo.
    UIRect bounds{};                         ///< Rectángulo exterior del contenedor.
    UIRect contentRect{};                    ///< Rectángulo interior tras aplicar padding.
    float cursorX{0.0f};                     ///< Posición X actual del cursor de layout.
    float cursorY{0.0f};                     ///< Posición Y actual del cursor de layout.
    float gap{8.0f};                         ///< Separación en píxeles entre elementos.
    float padding{0.0f};                     ///< Relleno interno en píxeles.
    int columns{1};                          ///< Número de columnas (usado en Grid).
    int cellIndex{0};                        ///< Índice de celda actual (usado en Grid).
    float cellWidth{0.0f};                   ///< Ancho calculado por celda en Grid.
    float cellHeight{0.0f};                  ///< Alto fijo por celda en Grid.
    float maxLineExtent{0.0f};               ///< Extensión máxima de la fila/columna actual.
    float scrollOffsetY{0.0f};               ///< Desplazamiento vertical acumulado en ScrollView.
    float contentHeight{0.0f};               ///< Altura total consumida por los hijos.
    uint32_t scrollId{0u};                   ///< Identificador del ScrollView asociado.
    bool clipped{false};                     ///< Indica si el contenedor activó recorte (scissor).
};

/**
 * @brief Pila determinista de contenedores de layout con profundidad fija (Zero-Alloc).
 */
class UILayoutStack {
public:
    static constexpr uint32_t MAX_DEPTH = 16u; ///< Profundidad máxima de anidamiento de contenedores.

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
     * @param bounds Rectángulo delimitador del contenedor.
     * @param gap Separación vertical entre elementos.
     * @param padding Margen interior uniforme.
     */
    void PushVStack(const UIRect& bounds, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::VStack, bounds, gap, padding, 1, 0.0f, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor horizontal (HStack).
     * @param bounds Rectángulo delimitador del contenedor.
     * @param gap Separación horizontal entre elementos.
     * @param padding Margen interior uniforme.
     */
    void PushHStack(const UIRect& bounds, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::HStack, bounds, gap, padding, 1, 0.0f, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor de rejilla uniforme (Grid).
     * @param bounds Rectángulo delimitador del contenedor.
     * @param columns Número de columnas de la rejilla.
     * @param rowHeight Altura fija de cada fila.
     * @param gap Separación entre celdas.
     * @param padding Margen interior uniforme.
     */
    void PushGrid(const UIRect& bounds, int columns, float rowHeight, float gap = 8.0f, float padding = 0.0f) noexcept {
        PushContainer(UILayoutKind::Grid, bounds, gap, padding, (columns > 0) ? columns : 1, rowHeight, 0u, 0.0f, false);
    }

    /**
     * @brief Apila un contenedor desplazable verticalmente (ScrollView).
     * @param scrollId Identificador único del área desplazable.
     * @param bounds Rectángulo delimitador visible del contenedor.
     * @param scrollOffsetY Desplazamiento vertical actual en píxeles.
     * @param gap Separación vertical entre elementos.
     * @param padding Margen interior uniforme.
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
     * @return Rectángulo de contenido interior del contenedor superior.
     */
    [[nodiscard]] UIRect CurrentContentRect() const noexcept {
        if (m_depth == 0u) return UIRect(0.0f, 0.0f, CANVAS_WIDTH, CANVAS_HEIGHT);
        return m_containers[m_depth - 1u].contentRect;
    }

    /**
     * @brief Devuelve la referencia al contenedor superior (o nullptr si la pila está vacía).
     * @return Puntero constante al contenedor superior, o nullptr si está vacía.
     */
    [[nodiscard]] const UILayoutContainer* Top() const noexcept {
        return (m_depth > 0u) ? &m_containers[m_depth - 1u] : nullptr;
    }

    /** @brief Devuelve la profundidad actual de la pila de contenedores. @return Nivel de anidamiento actual. */
    [[nodiscard]] uint32_t GetDepth() const noexcept { return m_depth; }
    /** @brief Indica si la pila de contenedores está vacía. @return true si no hay contenedores activos. */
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
