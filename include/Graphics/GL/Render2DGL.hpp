#pragma once

/**
 * @file Render2DGL.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de Render2DGL.
 */

#include "Graphics/Color.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Subsistema de renderizado 2D batcheado en OpenGL 3.3 Core (0 dependencias externas).
 *
 * Paridad directa con `Render2DGX2`:
 * - Espacio lógico fijo de 1280x720 escalado proporcionalmente al framebuffer activo.
 * - Búfer de vértices pre-alocado en CPU (Zero-Alloc en `Begin`/`End`).
 * - Emisión batcheada de quads, cajas, líneas y texto bitmap 5x7.
 */
class Render2DGL {
public:
    static Render2DGL& Instance() noexcept;

    Render2DGL(const Render2DGL&) = delete;
    Render2DGL& operator=(const Render2DGL&) = delete;
    Render2DGL(Render2DGL&&) = delete;
    Render2DGL& operator=(Render2DGL&&) = delete;

    bool Init() noexcept;
    void Shutdown() noexcept;

    void Begin() noexcept;
    void DrawRect(float x, float y, float w, float h, const ColorRGBA& color) noexcept;
    void DrawBox(float x, float y, float w, float h, const ColorRGBA& fillColor, const ColorRGBA& borderColor, float borderThickness = 2.0f) noexcept;
    void DrawLine(float x0, float y0, float x1, float y1, float width, const ColorRGBA& color) noexcept;
    void DrawText(std::string_view text, float x, float y, float scale, const ColorRGBA& color) noexcept;
    void DrawTextSDF(std::string_view text,
                     float x,
                     float y,
                     float scale,
                     const ColorRGBA& color,
                     const ColorRGBA& outlineColor = ColorRGBA{0, 0, 0, 0},
                     float outlineWidth = 0.0f) noexcept;
    void DrawCircle(float cx, float cy, float radius, const ColorRGBA& color, int segments = 16) noexcept;
    void PushClipRect(int x, int y, int w, int h) noexcept;
    void PopClipRect() noexcept;
    void End() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] bool IsSDFTextReady() const noexcept { return m_initialized && m_sdfReady; }

private:
    Render2DGL() noexcept = default;
    ~Render2DGL() = default;

    struct Vertex2D {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
    };

    struct SdfVertex2D {
        float x;
        float y;
        float u;
        float v;
        float r;
        float g;
        float b;
        float a;
    };

    static constexpr uint32_t MAX_VERTICES = 32768u;
    static constexpr uint32_t MAX_SDF_VERTICES = 8192u;

    void Flush() noexcept;
    void FlushSDF() noexcept;
    void AppendQuad(float x, float y, float w, float h, float r, float g, float b, float a) noexcept;

    std::array<Vertex2D, MAX_VERTICES> m_vertices{};
    std::array<SdfVertex2D, MAX_SDF_VERTICES> m_sdfVertices{};
    uint32_t m_vertexCount{0u};
    uint32_t m_sdfVertexCount{0u};
    uint32_t m_program{0u};
    uint32_t m_vao{0u};
    uint32_t m_vbo{0u};
    uint32_t m_sdfProgram{0u};
    uint32_t m_sdfVao{0u};
    uint32_t m_sdfVbo{0u};
    uint32_t m_sdfAtlasTex{0u};
    int32_t m_sdfFontLoc{-1};
    int32_t m_sdfParamsLoc{-1};
    ColorRGBA m_sdfOutlineColor{0, 0, 0, 0};
    float m_sdfOutlineWidth{0.0f};
    bool m_sdfReady{false};
    bool m_initialized{false};
    bool m_inBatch{false};

    struct ClipRect {
        int x{0};
        int y{0};
        int w{0};
        int h{0};
    };
    static constexpr uint32_t MAX_CLIP_STACK = 16u;
    std::array<int32_t, 4> m_savedViewport{0, 0, 1280, 720};
    std::array<ClipRect, MAX_CLIP_STACK> m_clipStack{};
    uint32_t m_clipDepth{0u};
    bool m_clipEmpty{false};

    void ApplyClipRect(const ClipRect& r) noexcept;
};

} // namespace Neleo
