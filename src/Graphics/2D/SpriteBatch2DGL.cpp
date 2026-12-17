#include "Graphics/2D/SpriteBatch2D.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include <cstdint>

namespace Neleo {

namespace {

constexpr const char* kSpriteVertGL =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aTexCoord;\n"
    "layout(location = 2) in vec4 aColor;\n"
    "uniform mat4 uViewProj;\n"
    "out vec2 vTexCoord;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vTexCoord = aTexCoord;\n"
    "    vColor = aColor;\n"
    "    gl_Position = uViewProj * vec4(aPos, 0.0, 1.0);\n"
    "}\n";

constexpr const char* kSpriteFragGL =
    "#version 330 core\n"
    "in vec2 vTexCoord;\n"
    "in vec4 vColor;\n"
    "uniform sampler2D uSpriteTex;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 tex = texture(uSpriteTex, vTexCoord);\n"
    "    vec4 outCol = tex * vColor;\n"
    "    if (outCol.a < 0.004) discard;\n"
    "    FragColor = outCol;\n"
    "}\n";

struct GLState {
    Graphics::GL::GLuint program{0u};
    Graphics::GL::GLuint vao{0u};
    Graphics::GL::GLuint vbo{0u};
    Graphics::GL::GLuint whiteTex{0u};
    Graphics::GL::GLint viewProjLoc{-1};
    Graphics::GL::GLint texLoc{-1};
};

GLState& GetGLState() noexcept {
    static GLState s_state;
    return s_state;
}

Graphics::GL::GLuint CompileGLShader(Graphics::GL::GLenum type, const char* src) noexcept {
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.CreateShader || !gl.ShaderSource || !gl.CompileShader || !gl.GetShaderiv) {
        return 0u;
    }
    const Graphics::GL::GLuint sh = gl.CreateShader(type);
    if (sh == 0u) {
        return 0u;
    }
    gl.ShaderSource(sh, 1, &src, nullptr);
    gl.CompileShader(sh);
    Graphics::GL::GLint ok = 0;
    gl.GetShaderiv(sh, Graphics::GL::GL_COMPILE_STATUS_VAL, &ok);
    if (ok == 0) {
        if (gl.DeleteShader) {
            gl.DeleteShader(sh);
        }
        return 0u;
    }
    return sh;
}

void ApplyBlendModeGL(BlendMode2D mode) noexcept {
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.BlendFunc) {
        return;
    }
    switch (mode) {
    case BlendMode2D::PremultipliedAlpha:
        gl.BlendFunc(Graphics::GL::GL_ONE_VAL, Graphics::GL::GL_ONE_MINUS_SRC_ALPHA_VAL);
        break;
    case BlendMode2D::Additive:
        gl.BlendFunc(Graphics::GL::GL_SRC_ALPHA_VAL, Graphics::GL::GL_ONE_VAL);
        break;
    case BlendMode2D::Multiply:
        gl.BlendFunc(static_cast<Graphics::GL::GLenum>(0x0306u), Graphics::GL::GL_ONE_MINUS_SRC_ALPHA_VAL);
        break;
    case BlendMode2D::Alpha:
    default:
        gl.BlendFunc(Graphics::GL::GL_SRC_ALPHA_VAL, Graphics::GL::GL_ONE_MINUS_SRC_ALPHA_VAL);
        break;
    }
}

} // namespace

bool SpriteBatch2D::Init() noexcept {
    if (m_initialized) {
        return true;
    }
    if (!Graphics::GL::IsLoaded() && !Graphics::GL::LoadFunctions()) {
        return false;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.CreateProgram || !gl.GenVertexArrays || !gl.GenBuffers || !gl.GenTextures) {
        return false;
    }

    const auto vs = CompileGLShader(Graphics::GL::GL_VERTEX_SHADER_VAL, kSpriteVertGL);
    const auto fs = CompileGLShader(Graphics::GL::GL_FRAGMENT_SHADER_VAL, kSpriteFragGL);
    if (vs == 0u || fs == 0u) {
        if (vs && gl.DeleteShader) gl.DeleteShader(vs);
        if (fs && gl.DeleteShader) gl.DeleteShader(fs);
        return false;
    }

    auto& st = GetGLState();
    st.program = gl.CreateProgram();
    gl.AttachShader(st.program, vs);
    gl.AttachShader(st.program, fs);
    gl.LinkProgram(st.program);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    Graphics::GL::GLint linked = 0;
    if (gl.GetProgramiv) {
        gl.GetProgramiv(st.program, Graphics::GL::GL_LINK_STATUS_VAL, &linked);
    }
    if (linked == 0) {
        if (gl.DeleteProgram) gl.DeleteProgram(st.program);
        st.program = 0u;
        return false;
    }

    if (gl.GetUniformLocation) {
        st.viewProjLoc = gl.GetUniformLocation(st.program, "uViewProj");
        st.texLoc = gl.GetUniformLocation(st.program, "uSpriteTex");
    }

    gl.GenVertexArrays(1, &st.vao);
    gl.GenBuffers(1, &st.vbo);
    gl.BindVertexArray(st.vao);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, st.vbo);
    gl.BufferData(Graphics::GL::GL_ARRAY_BUFFER_VAL,
                  static_cast<Graphics::GL::GLsizeiptr>(MAX_VERTICES * sizeof(SpriteVertex2D)),
                  nullptr,
                  Graphics::GL::GL_DYNAMIC_DRAW_VAL);

    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 2, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                           sizeof(SpriteVertex2D), reinterpret_cast<const void*>(offsetof(SpriteVertex2D, pos)));
    gl.EnableVertexAttribArray(1u);
    gl.VertexAttribPointer(1u, 2, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                           sizeof(SpriteVertex2D), reinterpret_cast<const void*>(offsetof(SpriteVertex2D, uv)));
    gl.EnableVertexAttribArray(2u);
    gl.VertexAttribPointer(2u, 4, Graphics::GL::GL_FLOAT_VAL, Graphics::GL::GL_FALSE_VAL,
                           sizeof(SpriteVertex2D), reinterpret_cast<const void*>(offsetof(SpriteVertex2D, color)));

    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.BindVertexArray(0u);

    const uint32_t whitePixel = 0xFFFFFFFFu;
    gl.GenTextures(1, &st.whiteTex);
    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, st.whiteTex);
    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MIN_FILTER_VAL,
                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_NEAREST_VAL));
    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MAG_FILTER_VAL,
                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_NEAREST_VAL));
    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_WRAP_S_VAL,
                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_CLAMP_TO_EDGE_VAL));
    gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_WRAP_T_VAL,
                     static_cast<Graphics::GL::GLint>(Graphics::GL::GL_CLAMP_TO_EDGE_VAL));
    gl.TexImage2D(Graphics::GL::GL_TEXTURE_2D_VAL, 0,
                  static_cast<Graphics::GL::GLint>(Graphics::GL::GL_RGBA8_VAL),
                  1, 1, 0, Graphics::GL::GL_RGBA_VAL, Graphics::GL::GL_UNSIGNED_BYTE_VAL, &whitePixel);
    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, 0u);

    m_initialized = true;
    return true;
}

void SpriteBatch2D::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    auto& st = GetGLState();
    if (st.whiteTex && gl.DeleteTextures) {
        gl.DeleteTextures(1, &st.whiteTex);
        st.whiteTex = 0u;
    }
    if (st.vbo && gl.DeleteBuffers) {
        gl.DeleteBuffers(1, &st.vbo);
        st.vbo = 0u;
    }
    if (st.vao && gl.DeleteVertexArrays) {
        gl.DeleteVertexArrays(1, &st.vao);
        st.vao = 0u;
    }
    if (st.program && gl.DeleteProgram) {
        gl.DeleteProgram(st.program);
        st.program = 0u;
    }
    m_initialized = false;
}

void SpriteBatch2D::NextFrame() noexcept {
    // OpenGL usa BufferSubData por frame; no requiere anillo explícito.
}

void SpriteBatch2D::FlushGPU() noexcept {
    if (!m_initialized || m_vertexCount == 0u || m_runCount == 0u) {
        return;
    }
    const auto& gl = Graphics::GL::GetFunctions();
    const auto& st = GetGLState();

    gl.Disable(Graphics::GL::GL_DEPTH_TEST_VAL);
    gl.Disable(Graphics::GL::GL_CULL_FACE_VAL);
    gl.Enable(Graphics::GL::GL_BLEND_VAL);

    gl.UseProgram(st.program);
    if (st.viewProjLoc >= 0 && gl.UniformMatrix4fv) {
        gl.UniformMatrix4fv(st.viewProjLoc, 1, Graphics::GL::GL_FALSE_VAL, m_viewProj);
    }
    if (st.texLoc >= 0 && gl.Uniform1i) {
        gl.Uniform1i(st.texLoc, 0);
    }
    if (gl.ActiveTexture) {
        gl.ActiveTexture(Graphics::GL::GL_TEXTURE0_VAL);
    }

    gl.BindVertexArray(st.vao);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, st.vbo);
    gl.BufferSubData(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0,
                     static_cast<Graphics::GL::GLsizeiptr>(m_vertexCount * sizeof(SpriteVertex2D)),
                     m_vertices.data());

    for (uint32_t i = 0u; i < m_runCount; ++i) {
        const SpriteBatchRun& run = m_runs[i];
        ApplyBlendModeGL(run.blendMode);

        const Graphics::GL::GLuint texId =
            (run.texture != nullptr && run.texture->glTextureId != 0u)
                ? run.texture->glTextureId
                : st.whiteTex;
        gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, texId);

        const Graphics::GL::GLint glFilter = static_cast<Graphics::GL::GLint>(
            (run.filter == TextureFilter2D::Bilinear)
                ? Graphics::GL::GL_LINEAR_VAL
                : Graphics::GL::GL_NEAREST_VAL);
        gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MIN_FILTER_VAL, glFilter);
        gl.TexParameteri(Graphics::GL::GL_TEXTURE_2D_VAL, Graphics::GL::GL_TEXTURE_MAG_FILTER_VAL, glFilter);

        gl.DrawArrays(Graphics::GL::GL_TRIANGLES_VAL,
                      static_cast<Graphics::GL::GLint>(run.firstVertex),
                      static_cast<Graphics::GL::GLsizei>(run.vertexCount));
    }

    gl.BindTexture(Graphics::GL::GL_TEXTURE_2D_VAL, 0u);
    gl.BindBuffer(Graphics::GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
}

} // namespace Neleo
