#include "Graphics/ObjectIdPicker.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include <algorithm>
#include <cstddef>

namespace Neleo::Graphics {

namespace {

constexpr const char* kObjectIdVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kObjectIdFS = R"(
#version 330 core
uniform int uObjectId;
layout(location = 0) out uint outId;
void main() {
    outId = uint(uObjectId);
}
)";

GL::GLuint CompilePickProgram(GL::GLint& outMvpLoc, GL::GLint& outIdLoc) noexcept {
    const auto& gl = GL::GetFunctions();
    if (!gl.CreateShader || !gl.ShaderSource || !gl.CompileShader || !gl.GetShaderiv ||
        !gl.CreateProgram || !gl.AttachShader || !gl.LinkProgram || !gl.GetProgramiv) {
        return 0u;
    }

    auto compile = [&](GL::GLenum type, const char* src) -> GL::GLuint {
        const GL::GLuint sh = gl.CreateShader(type);
        if (sh == 0u) return 0u;
        gl.ShaderSource(sh, 1, &src, nullptr);
        gl.CompileShader(sh);
        GL::GLint ok = 0;
        gl.GetShaderiv(sh, GL::GL_COMPILE_STATUS_VAL, &ok);
        if (ok == 0) {
            if (gl.DeleteShader) gl.DeleteShader(sh);
            return 0u;
        }
        return sh;
    };

    const GL::GLuint vs = compile(GL::GL_VERTEX_SHADER_VAL, kObjectIdVS);
    const GL::GLuint fs = compile(GL::GL_FRAGMENT_SHADER_VAL, kObjectIdFS);
    if (vs == 0u || fs == 0u) {
        if (gl.DeleteShader) {
            if (vs != 0u) gl.DeleteShader(vs);
            if (fs != 0u) gl.DeleteShader(fs);
        }
        return 0u;
    }

    const GL::GLuint prog = gl.CreateProgram();
    if (prog == 0u) {
        if (gl.DeleteShader) { gl.DeleteShader(vs); gl.DeleteShader(fs); }
        return 0u;
    }
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    if (gl.DeleteShader) {
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);
    }

    GL::GLint linked = 0;
    gl.GetProgramiv(prog, GL::GL_LINK_STATUS_VAL, &linked);
    if (linked == 0) {
        if (gl.DeleteProgram) gl.DeleteProgram(prog);
        return 0u;
    }

    outMvpLoc = gl.GetUniformLocation(prog, "uMVP");
    outIdLoc = gl.GetUniformLocation(prog, "uObjectId");
    return prog;
}

} // namespace

bool ObjectIdPicker::Initialize() noexcept {
    if (m_initialized) {
        return true;
    }
    if (!GL::IsLoaded() && !GL::LoadFunctions()) {
        return false;
    }

    const auto& gl = GL::GetFunctions();
    if (!gl.GenFramebuffers || !gl.BindFramebuffer || !gl.GenTextures || !gl.BindTexture ||
        !gl.TexImage2D || !gl.FramebufferTexture2D || !gl.CheckFramebufferStatus ||
        !gl.GenRenderbuffers || !gl.BindRenderbuffer || !gl.RenderbufferStorage ||
        !gl.FramebufferRenderbuffer || !gl.GenVertexArrays) {
        return false;
    }

    GL::GLint mvpLoc = -1;
    GL::GLint idLoc = -1;
    m_program = CompilePickProgram(mvpLoc, idLoc);
    if (m_program == 0u) {
        Shutdown();
        return false;
    }
    m_uMvpLoc = mvpLoc;
    m_uIdLoc = idLoc;

    gl.GenVertexArrays(1, &m_vao);
    gl.GenFramebuffers(1, &m_fbo);
    gl.GenTextures(1, &m_colorTex);
    gl.GenRenderbuffers(1, &m_depthRbo);
    if (m_vao == 0u || m_fbo == 0u || m_colorTex == 0u || m_depthRbo == 0u) {
        Shutdown();
        return false;
    }

    if (gl.ActiveTexture) gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, m_colorTex);
    gl.TexImage2D(GL::GL_TEXTURE_2D_VAL, 0, static_cast<GL::GLint>(GL::GL_R16UI_VAL),
                  static_cast<GL::GLsizei>(PICK_WIDTH), static_cast<GL::GLsizei>(PICK_HEIGHT),
                  0, GL::GL_RED_INTEGER_VAL, GL::GL_UNSIGNED_SHORT_VAL, nullptr);
    gl.TexParameteri(GL::GL_TEXTURE_2D_VAL, GL::GL_TEXTURE_MIN_FILTER_VAL, static_cast<GL::GLint>(GL::GL_NEAREST_VAL));
    gl.TexParameteri(GL::GL_TEXTURE_2D_VAL, GL::GL_TEXTURE_MAG_FILTER_VAL, static_cast<GL::GLint>(GL::GL_NEAREST_VAL));
    gl.TexParameteri(GL::GL_TEXTURE_2D_VAL, GL::GL_TEXTURE_WRAP_S_VAL, static_cast<GL::GLint>(GL::GL_CLAMP_TO_EDGE_VAL));
    gl.TexParameteri(GL::GL_TEXTURE_2D_VAL, GL::GL_TEXTURE_WRAP_T_VAL, static_cast<GL::GLint>(GL::GL_CLAMP_TO_EDGE_VAL));
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);

    gl.BindRenderbuffer(GL::GL_RENDERBUFFER_VAL, m_depthRbo);
    gl.RenderbufferStorage(GL::GL_RENDERBUFFER_VAL, GL::GL_DEPTH_COMPONENT24_VAL,
                           static_cast<GL::GLsizei>(PICK_WIDTH), static_cast<GL::GLsizei>(PICK_HEIGHT));
    gl.BindRenderbuffer(GL::GL_RENDERBUFFER_VAL, 0u);

    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, m_fbo);
    gl.FramebufferTexture2D(GL::GL_FRAMEBUFFER_VAL, GL::GL_COLOR_ATTACHMENT0_VAL,
                            GL::GL_TEXTURE_2D_VAL, m_colorTex, 0);
    gl.FramebufferRenderbuffer(GL::GL_FRAMEBUFFER_VAL, GL::GL_DEPTH_ATTACHMENT_VAL,
                               GL::GL_RENDERBUFFER_VAL, m_depthRbo);

    const GL::GLenum status = gl.CheckFramebufferStatus(GL::GL_FRAMEBUFFER_VAL);
    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, 0u);
    if (status != GL::GL_FRAMEBUFFER_COMPLETE_VAL) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    m_inPass = false;
    return true;
}

void ObjectIdPicker::Shutdown() noexcept {
    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (gl.DeleteProgram && m_program != 0u) {
            gl.DeleteProgram(m_program);
        }
        if (gl.DeleteVertexArrays && m_vao != 0u) {
            gl.DeleteVertexArrays(1, &m_vao);
        }
        if (gl.DeleteRenderbuffers && m_depthRbo != 0u) {
            gl.DeleteRenderbuffers(1, &m_depthRbo);
        }
        if (gl.DeleteTextures && m_colorTex != 0u) {
            gl.DeleteTextures(1, &m_colorTex);
        }
        if (gl.DeleteFramebuffers && m_fbo != 0u) {
            gl.DeleteFramebuffers(1, &m_fbo);
        }
    }
    m_program = 0u;
    m_vao = 0u;
    m_depthRbo = 0u;
    m_colorTex = 0u;
    m_fbo = 0u;
    m_uMvpLoc = -1;
    m_uIdLoc = -1;
    m_inPass = false;
    m_initialized = false;
}

bool ObjectIdPicker::BeginPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) noexcept {
    if (!m_initialized || !GL::IsLoaded() || m_fbo == 0u || m_program == 0u) {
        return false;
    }

    const auto& gl = GL::GetFunctions();
    m_savedViewport[0] = 0;
    m_savedViewport[1] = 0;
    m_savedViewport[2] = 1280;
    m_savedViewport[3] = 720;
    m_savedFbo = 0;
    if (gl.GetIntegerv) {
        gl.GetIntegerv(GL::GL_VIEWPORT_VAL, m_savedViewport);
        gl.GetIntegerv(GL::GL_FRAMEBUFFER_BINDING_VAL, &m_savedFbo);
    }

    gl.Disable(GL::GL_SCISSOR_TEST_VAL);
    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, m_fbo);
    gl.Viewport(0, 0, static_cast<GL::GLsizei>(PICK_WIDTH), static_cast<GL::GLsizei>(PICK_HEIGHT));
    gl.ColorMask(GL::GL_TRUE_VAL, GL::GL_TRUE_VAL, GL::GL_TRUE_VAL, GL::GL_TRUE_VAL);
    gl.Enable(GL::GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL::GL_TRUE_VAL);
    gl.DepthFunc(GL::GL_LEQUAL_VAL);
    gl.Disable(GL::GL_BLEND_VAL);
    gl.Enable(GL::GL_CULL_FACE_VAL);
    gl.CullFace(GL::GL_BACK_VAL);
    gl.FrontFace(GL::GL_CCW_VAL);

    if (gl.ClearBufferuiv) {
        const GL::GLuint zeroColor[4] = {0u, 0u, 0u, 0u};
        gl.ClearBufferuiv(GL::GL_COLOR_VAL, 0, zeroColor);
    }
    gl.Clear(GL::GL_DEPTH_BUFFER_BIT_VAL);

    gl.UseProgram(m_program);
    m_vpMatrix = projMatrix * viewMatrix;
    m_inPass = true;
    return true;
}

void ObjectIdPicker::RenderPickableMesh(const StaticMesh& mesh,
                                          const Matrix4x4& modelMatrix,
                                          uint16_t objectId) noexcept {
    if (!m_inPass || !GL::IsLoaded() || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() ||
        mesh.GetIndexCount() == 0u || mesh.GetVBO()->glBufferId == 0u || mesh.GetIBO()->glBufferId == 0u) {
        return;
    }

    const auto& gl = GL::GetFunctions();
    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    if (m_uMvpLoc >= 0) gl.UniformMatrix4fv(m_uMvpLoc, 1, GL::GL_FALSE_VAL, mvp.m);
    if (m_uIdLoc >= 0)  gl.Uniform1i(m_uIdLoc, static_cast<GL::GLint>(objectId));

    gl.BindVertexArray(m_vao);
    gl.BindBuffer(GL::GL_ARRAY_BUFFER_VAL, mesh.GetVBO()->glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL::GL_FLOAT_VAL, GL::GL_FALSE_VAL,
                           static_cast<GL::GLsizei>(mesh.GetHeader().vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL::GL_ELEMENT_ARRAY_BUFFER_VAL, mesh.GetIBO()->glBufferId);
    const bool use32 = (mesh.GetHeader().indexFormat == 1u);
    gl.DrawElements(GL::GL_TRIANGLES_VAL,
                    static_cast<GL::GLsizei>(mesh.GetIndexCount()),
                    use32 ? GL::GL_UNSIGNED_INT_VAL : GL::GL_UNSIGNED_SHORT_VAL,
                    nullptr);
}

void ObjectIdPicker::EndPickPass() noexcept {
    if (!m_inPass || !GL::IsLoaded()) {
        return;
    }
    const auto& gl = GL::GetFunctions();
    gl.BindVertexArray(0u);
    gl.BindBuffer(GL::GL_ARRAY_BUFFER_VAL, 0u);
    gl.UseProgram(0u);
    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, static_cast<GL::GLuint>(m_savedFbo));
    gl.Viewport(m_savedViewport[0], m_savedViewport[1], m_savedViewport[2], m_savedViewport[3]);
    m_inPass = false;
}

uint16_t ObjectIdPicker::ReadObjectId(float normX, float normY) const noexcept {
    if (!m_initialized || !GL::IsLoaded() || m_fbo == 0u) {
        return 0u;
    }
    const auto& gl = GL::GetFunctions();
    if (!gl.ReadPixels || !gl.BindFramebuffer) {
        return 0u;
    }

    const float cx = std::clamp(normX, 0.0f, 1.0f);
    const float cy = std::clamp(normY, 0.0f, 1.0f);
    const GL::GLint px = static_cast<GL::GLint>(std::min(static_cast<uint32_t>(cx * static_cast<float>(PICK_WIDTH - 1u)), PICK_WIDTH - 1u));
    const GL::GLint py = static_cast<GL::GLint>(std::min(static_cast<uint32_t>((1.0f - cy) * static_cast<float>(PICK_HEIGHT - 1u)), PICK_HEIGHT - 1u));

    gl.BindFramebuffer(GL::GL_READ_FRAMEBUFFER_VAL, m_fbo);
    if (gl.ReadBuffer) {
        gl.ReadBuffer(GL::GL_COLOR_ATTACHMENT0_VAL);
    }
    if (gl.PixelStorei) {
        gl.PixelStorei(GL::GL_PACK_ALIGNMENT_VAL, 1);
    }
    uint16_t pickedId = 0u;
    gl.ReadPixels(px, py, 1, 1, GL::GL_RED_INTEGER_VAL, GL::GL_UNSIGNED_SHORT_VAL, &pickedId);
    gl.BindFramebuffer(GL::GL_READ_FRAMEBUFFER_VAL, 0u);
    return pickedId;
}

} // namespace Neleo::Graphics
