#include "Graphics/GL/Render2DGL.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include "Graphics/Render2D.hpp"
#include <cmath>
#include <cstdint>
#include <vector>

namespace Neleo {

namespace {

constexpr const char* kVertShader2D =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aColor;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    float ndcX = (aPos.x / 1280.0) * 2.0 - 1.0;\n"
    "    float ndcY = 1.0 - (aPos.y / 720.0) * 2.0;\n"
    "    gl_Position = vec4(ndcX, ndcY, 0.0, 1.0);\n"
    "    vColor = aColor;\n"
    "}\n";

constexpr const char* kFragShader2D =
    "#version 330 core\n"
    "in vec4 vColor;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    fragColor = vColor;\n"
    "}\n";

constexpr const char* kVertShaderSDF =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aTexCoord;\n"
    "layout(location = 2) in vec4 aColor;\n"
    "out vec2 vTexCoord;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    float ndcX = (aPos.x / 1280.0) * 2.0 - 1.0;\n"
    "    float ndcY = 1.0 - (aPos.y / 720.0) * 2.0;\n"
    "    gl_Position = vec4(ndcX, ndcY, 0.0, 1.0);\n"
    "    vTexCoord = aTexCoord;\n"
    "    vColor = aColor;\n"
    "}\n";

constexpr const char* kFragShaderSDF =
    "#version 330 core\n"
    "in vec2 vTexCoord;\n"
    "in vec4 vColor;\n"
    "uniform sampler2D uFontAtlas;\n"
    "uniform vec4 uSdfParams[2];\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    float dist = texture(uFontAtlas, vTexCoord).a;\n"
    "    float softness = max(uSdfParams[0].y, 1.0);\n"
    "    float fw = clamp(max(fwidth(dist), 0.018) * softness, 0.015, 0.22);\n"
    "    float fillAlpha = smoothstep(0.5 - fw, 0.5 + fw, dist);\n"
    "    float outW = clamp(uSdfParams[0].x, 0.0, 0.35);\n"
    "    if (outW > 0.005 && uSdfParams[1].a > 0.005) {\n"
    "        float edgeStart = max(0.5 - outW, 0.02);\n"
    "        float outlineAlpha = smoothstep(edgeStart - fw, edgeStart + fw, dist);\n"
    "        vec3 rgb = mix(uSdfParams[1].rgb, vColor.rgb, fillAlpha);\n"
    "        float finalA = max(fillAlpha * vColor.a, outlineAlpha * uSdfParams[1].a);\n"
    "        if (finalA < 0.004) discard;\n"
    "        FragColor = vec4(rgb, finalA);\n"
    "    } else {\n"
    "        float finalA = fillAlpha * vColor.a;\n"
    "        if (finalA < 0.004) discard;\n"
    "        FragColor = vec4(vColor.rgb, finalA);\n"
    "    }\n"
    "}\n";

Graphics::GL::GLuint CompileShader(Graphics::GL::GLenum type, const char* src) noexcept {
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.CreateShader || !gl.ShaderSource || !gl.CompileShader || !gl.GetShaderiv) return 0u;
    const Graphics::GL::GLuint shader = gl.CreateShader(type);
    if (shader == 0u) return 0u;
    gl.ShaderSource(shader, 1, &src, nullptr);
    gl.CompileShader(shader);
    Graphics::GL::GLint compiled = 0;
    gl.GetShaderiv(shader, Graphics::GL::GL_COMPILE_STATUS_VAL, &compiled);
    if (compiled == 0) {
        if (gl.DeleteShader) gl.DeleteShader(shader);
        return 0u;
    }
    return shader;
}

} // namespace

Render2DGL& Render2DGL::Instance() noexcept {
    static Render2DGL s_instance;
    return s_instance;
}

bool Render2DGL::Init() noexcept {
    if (m_initialized) return true;
    if (!Graphics::GL::IsLoaded() && !Graphics::GL::LoadFunctions()) {
        return false;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.CreateProgram || !gl.GenVertexArrays || !gl.GenBuffers) {
        return false;
    }

    const Graphics::GL::GLuint vs = CompileShader(Graphics::GL::GL_VERTEX_SHADER_VAL, kVertShader2D);
    const Graphics::GL::GLuint fs = CompileShader(Graphics::GL::GL_FRAGMENT_SHADER_VAL, kFragShader2D);
    if (vs == 0u || fs == 0u) {
        if (vs && gl.DeleteShader) gl.DeleteShader(vs);
        if (fs && gl.DeleteShader) gl.DeleteShader(fs);
        return false;
    }

    const Graphics::GL::GLuint prog = gl.CreateProgram();
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    Graphics::GL::GLint linked = 0;
    gl.GetProgramiv(prog, Graphics::GL::GL_LINK_STATUS_VAL, &linked);
    if (linked == 0) {
        gl.DeleteProgram(prog);
        return false;
    }

    Graphics::GL::GLuint vao = 0u;
    Graphics::GL::GLuint vbo = 0u;
    gl.GenVertexArrays(1, &vao);
    gl.GenBuffers(1, &vbo);

    gl.BindVertexArray(vao);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, vbo);
    gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                  static_cast<Graphics::GL::GLsizeiptr>(MAX_VERTICES * sizeof(Vertex2D)),
                  nullptr,
                  Graphics::GL::GL_DYNAMIC_DRAW_VAL);

    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 2, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                           static_cast<Graphics::GL::GLsizei>(sizeof(Vertex2D)), nullptr);
    gl.EnableVertexAttribArray(1u);
    gl.VertexAttribPointer(1u, 4, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                           static_cast<Graphics::GL::GLsizei>(sizeof(Vertex2D)),
                           reinterpret_cast<const void*>(sizeof(float) * 2u));

    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.BindVertexArray(0u);

    m_program = prog;
    m_vao = vao;
    m_vbo = vbo;
    m_vertexCount = 0u;
    m_sdfVertexCount = 0u;
    m_sdfReady = false;

    // Pipeline SDF dedicado + Atlas 512x256 (0 allocs durante Begin/End)
    const Graphics::GL::GLuint sdfVs = CompileShader(Graphics::GL::GL_VERTEX_SHADER_VAL, kVertShaderSDF);
    const Graphics::GL::GLuint sdfFs = CompileShader(Graphics::GL::GL_FRAGMENT_SHADER_VAL, kFragShaderSDF);
    if (sdfVs != 0u && sdfFs != 0u) {
        const Graphics::GL::GLuint sdfProg = gl.CreateProgram();
        if (sdfProg != 0u) {
            gl.AttachShader(sdfProg, sdfVs);
            gl.AttachShader(sdfProg, sdfFs);
            gl.LinkProgram(sdfProg);
            Graphics::GL::GLint sdfLinked = 0;
            gl.GetProgramiv(sdfProg, Graphics::GL::GL_LINK_STATUS_VAL, &sdfLinked);
            if (sdfLinked != 0) {
                Graphics::GL::GLuint sdfVao = 0u, sdfVbo = 0u, sdfTex = 0u;
                gl.GenVertexArrays(1, &sdfVao);
                gl.GenBuffers(1, &sdfVbo);
                gl.GenTextures(1, &sdfTex);
                if (sdfVao != 0u && sdfVbo != 0u && sdfTex != 0u) {
                    gl.BindVertexArray(sdfVao);
                    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, sdfVbo);
                    gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                                  static_cast<Graphics::GL::GLsizeiptr>(MAX_SDF_VERTICES * sizeof(SdfVertex2D)),
                                  nullptr,
                                  Graphics::GL::GL_DYNAMIC_DRAW_VAL);
                    gl.EnableVertexAttribArray(0u);
                    gl.VertexAttribPointer(0u, 2, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                                           static_cast<Graphics::GL::GLsizei>(sizeof(SdfVertex2D)), nullptr);
                    gl.EnableVertexAttribArray(1u);
                    gl.VertexAttribPointer(1u, 2, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                                           static_cast<Graphics::GL::GLsizei>(sizeof(SdfVertex2D)),
                                           reinterpret_cast<const void*>(sizeof(float) * 2u));
                    gl.EnableVertexAttribArray(2u);
                    gl.VertexAttribPointer(2u, 4, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                                           static_cast<Graphics::GL::GLsizei>(sizeof(SdfVertex2D)),
                                           reinterpret_cast<const void*>(sizeof(float) * 4u));
                    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
                    gl.BindVertexArray(0u);

                    std::vector<uint8_t> sdfAtlasBytes(
                        static_cast<size_t>(Render2D::SDF_ATLAS_WIDTH) * Render2D::SDF_ATLAS_HEIGHT * 4u, 0u);
                    Render2D::BuildFontSDFAtlasRGBA(sdfAtlasBytes.data(), Render2D::SDF_ATLAS_WIDTH * 4u);

                    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, sdfTex);
                    if (gl.PixelStorei) gl.PixelStorei(Graphics::GL::GL_UNPACK_ALIGNMENT_VAL, 1);
                    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MIN_FILTER_VAL,
                                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_LINEAR_VAL));
                    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MAG_FILTER_VAL,
                                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_LINEAR_VAL));
                    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_WRAP_S_VAL,
                                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_CLAMP_TO_EDGE_VAL));
                    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_WRAP_T_VAL,
                                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_CLAMP_TO_EDGE_VAL));
                    gl.TexImage2D(Graphics::GL::GL_TEXTURE_2D_VAL, 0,
                                  static_cast<Graphics::GL::GLint>(Graphics::GL::GL_RGBA8_VAL),
                                  static_cast<Graphics::GL::GLsizei>(Render2D::SDF_ATLAS_WIDTH),
                                  static_cast<Graphics::GL::GLsizei>(Render2D::SDF_ATLAS_HEIGHT),
                                  0, Graphics::GL::GL_RGBA_VAL, Graphics::GL::GL_UNSIGNED_BYTE_VAL,
                                  sdfAtlasBytes.data());
                    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, 0u);

                    m_sdfProgram   = sdfProg;
                    m_sdfVao       = sdfVao;
                    m_sdfVbo       = sdfVbo;
                    m_sdfAtlasTex  = sdfTex;
                    m_sdfFontLoc   = gl.GetUniformLocation(sdfProg, "uFontAtlas");
                    m_sdfParamsLoc = gl.GetUniformLocation(sdfProg, "uSdfParams");
                    m_sdfReady     = true;
                } else {
                    if (gl.DeleteTextures && sdfTex != 0u) gl.DeleteTextures(1, &sdfTex);
                    if (gl.DeleteBuffers && sdfVbo != 0u) gl.DeleteBuffers(1, &sdfVbo);
                    if (gl.DeleteVertexArrays && sdfVao != 0u) gl.DeleteVertexArrays(1, &sdfVao);
                    gl.DeleteProgram(sdfProg);
                }
            } else {
                gl.DeleteProgram(sdfProg);
            }
        }
    }
    if (gl.DeleteShader) {
        if (sdfVs != 0u) gl.DeleteShader(sdfVs);
        if (sdfFs != 0u) gl.DeleteShader(sdfFs);
    }

    m_initialized = true;
    return true;
}

void Render2DGL::Shutdown() noexcept {
    if (!m_initialized) return;
    const auto& gl = Graphics::GL::GetFunctions();
    if (gl.DeleteTextures && m_sdfAtlasTex != 0u) {
        const Graphics::GL::GLuint t = m_sdfAtlasTex;
        gl.DeleteTextures(1, &t);
    }
    if (gl.DeleteBuffers && m_sdfVbo != 0u) {
        const Graphics::GL::GLuint b = m_sdfVbo;
        gl.DeleteBuffers(1, &b);
    }
    if (gl.DeleteVertexArrays && m_sdfVao != 0u) {
        const Graphics::GL::GLuint a = m_sdfVao;
        gl.DeleteVertexArrays(1, &a);
    }
    if (gl.DeleteProgram && m_sdfProgram != 0u) {
        gl.DeleteProgram(m_sdfProgram);
    }
    m_sdfAtlasTex = 0u;
    m_sdfVbo = 0u;
    m_sdfVao = 0u;
    m_sdfProgram = 0u;
    m_sdfFontLoc = -1;
    m_sdfParamsLoc = -1;
    m_sdfVertexCount = 0u;
    m_sdfReady = false;

    if (gl.DeleteBuffers && m_vbo != 0u) {
        const Graphics::GL::GLuint b = m_vbo;
        gl.DeleteBuffers(1, &b);
    }
    if (gl.DeleteVertexArrays && m_vao != 0u) {
        const Graphics::GL::GLuint a = m_vao;
        gl.DeleteVertexArrays(1, &a);
    }
    if (gl.DeleteProgram && m_program != 0u) {
        gl.DeleteProgram(m_program);
    }
    m_vbo = 0u;
    m_vao = 0u;
    m_program = 0u;
    m_vertexCount = 0u;
    m_inBatch = false;
    m_initialized = false;
}

void Render2DGL::Begin() noexcept {
    if (!m_initialized && !Init()) return;
    m_vertexCount = 0u;
    m_sdfVertexCount = 0u;
    m_sdfOutlineColor = ColorRGBA{0, 0, 0, 0};
    m_sdfOutlineWidth = 0.0f;
    m_clipDepth = 0u;
    m_clipEmpty = false;
    m_inBatch = true;

    const auto& gl = Graphics::GL::GetFunctions();
    m_savedViewport = {0, 0, 1280, 720};
    if (gl.GetIntegerv) {
        gl.GetIntegerv(Graphics::GL::GL_VIEWPORT_VAL, m_savedViewport.data());
        if (m_savedViewport[2] <= 0 || m_savedViewport[3] <= 0) {
            m_savedViewport = {0, 0, 1280, 720};
        }
    }
    if (gl.Disable) {
        gl.Disable(Graphics::GL::GL_DEPTH_TEST_VAL);
        gl.Disable(Graphics::GL::GL_CULL_FACE_VAL);
        gl.Disable(Graphics::GL::GL_SCISSOR_TEST_VAL);
    }
    if (gl.Enable) {
        gl.Enable(Graphics::GL::GL_BLEND_VAL);
    }
    if (gl.BlendFunc) {
        gl.BlendFunc(Graphics::GL::GL_SRC_ALPHA_VAL, Graphics::GL::GL_ONE_MINUS_SRC_ALPHA_VAL);
    }
}

void Render2DGL::Flush() noexcept {
    if (m_vertexCount == 0u || !m_initialized) return;
    const auto& gl = Graphics::GL::GetFunctions();
    gl.UseProgram(m_program);
    gl.BindVertexArray(m_vao);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, m_vbo);
    gl.BufferSubData(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0,
                     static_cast<Graphics::GL::GLsizeiptr>(m_vertexCount * sizeof(Vertex2D)),
                     m_vertices.data());
    gl.DrawArrays(Graphics::GL::GL_TRIANGLES_VAL, 0, static_cast<Graphics::GL::GLsizei>(m_vertexCount));
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
    m_vertexCount = 0u;
}

void Render2DGL::FlushSDF() noexcept {
    if (m_sdfVertexCount == 0u || !m_initialized || !m_sdfReady) {
        m_sdfVertexCount = 0u;
        return;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    constexpr float kInv255 = 1.0f / 255.0f;
    const float sdfParams[8] = {
        m_sdfOutlineWidth, 1.0f, 0.0f, 0.0f,
        static_cast<float>(m_sdfOutlineColor.r) * kInv255,
        static_cast<float>(m_sdfOutlineColor.g) * kInv255,
        static_cast<float>(m_sdfOutlineColor.b) * kInv255,
        static_cast<float>(m_sdfOutlineColor.a) * kInv255
    };

    gl.UseProgram(m_sdfProgram);
    if (m_sdfParamsLoc >= 0) gl.Uniform4fv(m_sdfParamsLoc, 2, sdfParams);
    if (m_sdfFontLoc >= 0) gl.Uniform1i(m_sdfFontLoc, 0);
    gl.ActiveTexture(Graphics::GL::GL_TEXTURE0_VAL);
    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, m_sdfAtlasTex);

    gl.BindVertexArray(m_sdfVao);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, m_sdfVbo);
    gl.BufferSubData(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0,
                     static_cast<Graphics::GL::GLsizeiptr>(m_sdfVertexCount * sizeof(SdfVertex2D)),
                     m_sdfVertices.data());
    gl.DrawArrays(Graphics::GL::GL_TRIANGLES_VAL, 0, static_cast<Graphics::GL::GLsizei>(m_sdfVertexCount));

    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, 0u);
    gl.UseProgram(0u);
    m_sdfVertexCount = 0u;
}

void Render2DGL::AppendQuad(float x, float y, float w, float h, float r, float g, float b, float a) noexcept {
    if (!m_initialized || m_clipEmpty || w <= 0.0f || h <= 0.0f) return;
    if (m_vertexCount + 6u > MAX_VERTICES) {
        Flush();
    }

    const float x2 = x + w;
    const float y2 = y + h;
    Vertex2D* v = &m_vertices[m_vertexCount];
    v[0] = {x,  y,  r, g, b, a};
    v[1] = {x2, y,  r, g, b, a};
    v[2] = {x2, y2, r, g, b, a};
    v[3] = {x,  y,  r, g, b, a};
    v[4] = {x2, y2, r, g, b, a};
    v[5] = {x,  y2, r, g, b, a};
    m_vertexCount += 6u;
}

void Render2DGL::DrawRect(float x, float y, float w, float h, const ColorRGBA& color) noexcept {
    if (color.a == 0u || w <= 0.0f || h <= 0.0f) return;
    constexpr float kInv255 = 1.0f / 255.0f;
    AppendQuad(x, y, w, h,
               static_cast<float>(color.r) * kInv255,
               static_cast<float>(color.g) * kInv255,
               static_cast<float>(color.b) * kInv255,
               static_cast<float>(color.a) * kInv255);
}

void Render2DGL::DrawBox(float x, float y, float w, float h, const ColorRGBA& fillColor, const ColorRGBA& borderColor, float borderThickness) noexcept {
    if (fillColor.a > 0u) {
        DrawRect(x, y, w, h, fillColor);
    }
    if (borderColor.a > 0u && borderThickness > 0.0f) {
        const float t = borderThickness;
        DrawRect(x, y, w, t, borderColor);
        DrawRect(x, y + h - t, w, t, borderColor);
        DrawRect(x, y + t, t, h - 2.0f * t, borderColor);
        DrawRect(x + w - t, y + t, t, h - 2.0f * t, borderColor);
    }
}

void Render2DGL::DrawLine(float x0, float y0, float x1, float y1, float width, const ColorRGBA& color) noexcept {
    if (color.a == 0u || !m_initialized || m_clipEmpty) return;
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 0.0001f) {
        const float halfW = (width > 1.0f) ? (width * 0.5f) : 1.0f;
        DrawRect(x0 - halfW, y0 - halfW, halfW * 2.0f, halfW * 2.0f, color);
        return;
    }

    if (m_vertexCount + 6u > MAX_VERTICES) {
        Flush();
    }

    const float invLen = 1.0f / std::sqrt(lenSq);
    const float halfW = (width > 1.0f ? width : 1.5f) * 0.5f;
    const float nx = -dy * invLen * halfW;
    const float ny =  dx * invLen * halfW;

    constexpr float kInv255 = 1.0f / 255.0f;
    const float r = static_cast<float>(color.r) * kInv255;
    const float g = static_cast<float>(color.g) * kInv255;
    const float b = static_cast<float>(color.b) * kInv255;
    const float a = static_cast<float>(color.a) * kInv255;

    Vertex2D* v = &m_vertices[m_vertexCount];
    v[0] = {x0 + nx, y0 + ny, r, g, b, a};
    v[1] = {x1 + nx, y1 + ny, r, g, b, a};
    v[2] = {x1 - nx, y1 - ny, r, g, b, a};
    v[3] = {x0 + nx, y0 + ny, r, g, b, a};
    v[4] = {x1 - nx, y1 - ny, r, g, b, a};
    v[5] = {x0 - nx, y0 - ny, r, g, b, a};
    m_vertexCount += 6u;
}

void Render2DGL::DrawText(std::string_view text, float x, float y, float scale, const ColorRGBA& color) noexcept {
    if (scale <= 0.0f || text.empty() || color.a == 0u || !m_initialized) return;

    constexpr float kInv255 = 1.0f / 255.0f;
    const float r = static_cast<float>(color.r) * kInv255;
    const float g = static_cast<float>(color.g) * kInv255;
    const float b = static_cast<float>(color.b) * kInv255;
    const float a = static_cast<float>(color.a) * kInv255;

    float curX = x;
    uint8_t cols[5]{};
    for (char c : text) {
        Render2D::GetFont5x7(c, cols);
        for (int col = 0; col < 5; ++col) {
            const uint8_t line = cols[col];
            if (line == 0u) continue;
            for (int row = 0; row < 7; ++row) {
                if ((line & (1u << row)) != 0u) {
                    AppendQuad(curX + static_cast<float>(col) * scale,
                               y + static_cast<float>(row) * scale,
                               scale, scale, r, g, b, a);
                }
            }
        }
        curX += 6.0f * scale;
    }
}

void Render2DGL::DrawTextSDF(std::string_view text,
                             float x,
                             float y,
                             float scale,
                             const ColorRGBA& color,
                             const ColorRGBA& outlineColor,
                             float outlineWidth) noexcept {
    if (scale <= 0.0f || text.empty() || color.a == 0u || !m_initialized || !m_sdfReady || m_clipEmpty) return;

    const bool outlineChanged =
        (m_sdfOutlineColor.r != outlineColor.r) ||
        (m_sdfOutlineColor.g != outlineColor.g) ||
        (m_sdfOutlineColor.b != outlineColor.b) ||
        (m_sdfOutlineColor.a != outlineColor.a) ||
        (std::fabs(m_sdfOutlineWidth - outlineWidth) > 1e-4f);
    if (m_sdfVertexCount > 0u && outlineChanged) {
        FlushSDF();
    }

    m_sdfOutlineColor = outlineColor;
    m_sdfOutlineWidth = outlineWidth;

    constexpr float kInv255 = 1.0f / 255.0f;
    const float r = static_cast<float>(color.r) * kInv255;
    const float g = static_cast<float>(color.g) * kInv255;
    const float b = static_cast<float>(color.b) * kInv255;
    const float a = static_cast<float>(color.a) * kInv255;

    constexpr float kInvSdfW = 1.0f / static_cast<float>(Render2D::SDF_ATLAS_WIDTH);
    constexpr float kInvSdfH = 1.0f / static_cast<float>(Render2D::SDF_ATLAS_HEIGHT);

    float curX = x;
    float curY = y;
    const float advanceX = 6.0f * scale;

    for (char c : text) {
        if (c == '\n') {
            curX = x;
            curY += 8.0f * scale;
            continue;
        }
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc > 32u && uc < 128u) {
            if (m_sdfVertexCount + 6u > MAX_SDF_VERTICES) {
                FlushSDF();
            }

            const uint32_t cellX = (static_cast<uint32_t>(uc) & 15u) * 32u;
            const uint32_t cellY = (static_cast<uint32_t>(uc) >> 4u) * 32u;
            const float u0 = static_cast<float>(cellX + 5u) * kInvSdfW;
            const float v0 = static_cast<float>(cellY + 2u) * kInvSdfH;
            const float u1 = static_cast<float>(cellX + 26u) * kInvSdfW;
            const float v1 = static_cast<float>(cellY + 29u) * kInvSdfH;

            const float x0 = curX - scale;
            const float y0 = curY - scale;
            const float x1 = curX + 6.0f * scale;
            const float y1 = curY + 8.0f * scale;

            SdfVertex2D* v = &m_sdfVertices[m_sdfVertexCount];
            v[0] = {x0, y0, u0, v0, r, g, b, a};
            v[1] = {x1, y0, u1, v0, r, g, b, a};
            v[2] = {x1, y1, u1, v1, r, g, b, a};
            v[3] = {x0, y0, u0, v0, r, g, b, a};
            v[4] = {x1, y1, u1, v1, r, g, b, a};
            v[5] = {x0, y1, u0, v1, r, g, b, a};
            m_sdfVertexCount += 6u;
        }
        curX += advanceX;
    }
}

void Render2DGL::DrawCircle(float cx, float cy, float radius, const ColorRGBA& color, int segments) noexcept {
    if (!m_initialized || m_clipEmpty || color.a == 0u || radius <= 0.0f || segments < 3) return;
    if (segments > 64) segments = 64;

    constexpr float kInv255 = 1.0f / 255.0f;
    const float r = static_cast<float>(color.r) * kInv255;
    const float g = static_cast<float>(color.g) * kInv255;
    const float b = static_cast<float>(color.b) * kInv255;
    const float a = static_cast<float>(color.a) * kInv255;
    const float step = 6.283185307f / static_cast<float>(segments);

    for (int i = 0; i < segments; ++i) {
        if (m_vertexCount + 3u > MAX_VERTICES) {
            Flush();
        }
        const float a0 = static_cast<float>(i) * step;
        const float a1 = static_cast<float>(i + 1) * step;
        Vertex2D* v = &m_vertices[m_vertexCount];
        v[0] = {cx, cy, r, g, b, a};
        v[1] = {cx + std::cos(a0) * radius, cy + std::sin(a0) * radius, r, g, b, a};
        v[2] = {cx + std::cos(a1) * radius, cy + std::sin(a1) * radius, r, g, b, a};
        m_vertexCount += 3u;
    }
}

void Render2DGL::ApplyClipRect(const ClipRect& r) noexcept {
    const auto& gl = Graphics::GL::GetFunctions();
    if (r.w <= 0 || r.h <= 0) {
        m_clipEmpty = true;
        if (gl.Enable) gl.Enable(Graphics::GL::GL_SCISSOR_TEST_VAL);
        if (gl.Scissor) gl.Scissor(0, 0, 0, 0);
        return;
    }
    m_clipEmpty = false;
    const int vpX = m_savedViewport[0];
    const int vpY = m_savedViewport[1];
    const int vpW = m_savedViewport[2];
    const int vpH = m_savedViewport[3];
    const float scaleX = static_cast<float>(vpW) / 1280.0f;
    const float scaleY = static_cast<float>(vpH) / 720.0f;

    const int sx = vpX + static_cast<int>(std::floor(static_cast<float>(r.x) * scaleX + 0.5f));
    const int sw = std::max(0, static_cast<int>(std::floor(static_cast<float>(r.w) * scaleX + 0.5f)));
    const int sh = std::max(0, static_cast<int>(std::floor(static_cast<float>(r.h) * scaleY + 0.5f)));
    const int sy = vpY + (vpH - static_cast<int>(std::floor(static_cast<float>(r.y + r.h) * scaleY + 0.5f)));

    if (gl.Enable) gl.Enable(Graphics::GL::GL_SCISSOR_TEST_VAL);
    if (gl.Scissor) gl.Scissor(sx, sy, sw, sh);
}

void Render2DGL::PushClipRect(int x, int y, int w, int h) noexcept {
    if (!m_initialized || m_clipDepth >= MAX_CLIP_STACK) return;
    Flush();
    FlushSDF();

    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(1280, x + std::max(0, w));
    int y1 = std::min(720, y + std::max(0, h));

    if (m_clipDepth > 0u) {
        const ClipRect& parent = m_clipStack[m_clipDepth - 1u];
        x0 = std::max(x0, parent.x);
        y0 = std::max(y0, parent.y);
        x1 = std::min(x1, parent.x + parent.w);
        y1 = std::min(y1, parent.y + parent.h);
    }

    const ClipRect clamped{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
    m_clipStack[m_clipDepth++] = clamped;
    ApplyClipRect(clamped);
}

void Render2DGL::PopClipRect() noexcept {
    if (!m_initialized || m_clipDepth == 0u) return;
    Flush();
    FlushSDF();

    --m_clipDepth;
    if (m_clipDepth == 0u) {
        m_clipEmpty = false;
        const auto& gl = Graphics::GL::GetFunctions();
        if (gl.Disable) gl.Disable(Graphics::GL::GL_SCISSOR_TEST_VAL);
    } else {
        ApplyClipRect(m_clipStack[m_clipDepth - 1u]);
    }
}

void Render2DGL::End() noexcept {
    if (!m_inBatch) return;
    Flush();
    FlushSDF();
    m_clipDepth = 0u;
    m_clipEmpty = false;
    m_inBatch = false;

    const auto& gl = Graphics::GL::GetFunctions();
    if (gl.Disable) {
        gl.Disable(Graphics::GL::GL_SCISSOR_TEST_VAL);
        gl.Disable(Graphics::GL::GL_BLEND_VAL);
    }
    if (gl.Enable) {
        gl.Enable(Graphics::GL::GL_DEPTH_TEST_VAL);
    }
}

} // namespace Neleo
