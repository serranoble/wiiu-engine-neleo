#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Platform/PlatformClock.hpp"
#include <algorithm>
#include <cstddef>

namespace Neleo {

namespace {

using namespace Graphics::GL;

constexpr const char* kShadowVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uMVP;
void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kShadowFS = R"(
#version 330 core
void main() {
}
)";

constexpr const char* kShadowInstVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aInstCol0;
layout(location = 2) in vec4 aInstCol1;
layout(location = 3) in vec4 aInstCol2;
layout(location = 4) in vec4 aInstCol3;
uniform mat4 uLightVP;
void main() {
    mat4 instModel = mat4(aInstCol0, aInstCol1, aInstCol2, aInstCol3);
    gl_Position = uLightVP * (instModel * vec4(aPos, 1.0));
}
)";

constexpr const char* kShadowSkinVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in uvec4 aBoneIndices;
layout(location = 2) in vec4 aBoneWeights;
uniform mat4 uLightMVP;
uniform mat4 uBones[24];
void main() {
    uvec4 bIdx = min(aBoneIndices, uvec4(23u));
    mat4 skinMat = uBones[bIdx.x] * aBoneWeights.x +
                   uBones[bIdx.y] * aBoneWeights.y +
                   uBones[bIdx.z] * aBoneWeights.z +
                   uBones[bIdx.w] * aBoneWeights.w;
    gl_Position = uLightMVP * (skinMat * vec4(aPos, 1.0));
}
)";

GLuint CompileShadowShader(GLenum type, const char* src) noexcept {
    const auto& gl = GetFunctions();
    const GLuint sh = gl.CreateShader(type);
    if (sh == 0u) return 0u;
    gl.ShaderSource(sh, 1, &src, nullptr);
    gl.CompileShader(sh);
    GLint ok = 0;
    gl.GetShaderiv(sh, GL_COMPILE_STATUS_VAL, &ok);
    if (ok == 0) {
        gl.DeleteShader(sh);
        return 0u;
    }
    return sh;
}

} // namespace

ShadowMapRendererGX2& ShadowMapRendererGX2::Instance() noexcept {
    static ShadowMapRendererGX2 s_instance;
    return s_instance;
}

bool ShadowMapRendererGX2::InitializeForActiveTier() {
    return ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile(), true);
}

bool ShadowMapRendererGX2::ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded) {
    m_activeCascadeCount = std::clamp(profile.csmCascadeCount, 1u, MAX_CSM_CASCADES);
    const uint32_t targetRes = std::clamp(profile.shadowMapResolution, 256u, 2048u);
    if (!m_initialized && !initializeIfNeeded) {
        m_resolution = targetRes;
        m_atlasWidth = targetRes;
        m_atlasHeight = targetRes;
        m_isCsmAtlas = false;
        return true;
    }
    if (m_initialized && !m_isCsmAtlas && m_resolution == targetRes) {
        return true;
    }
    return Initialize(targetRes);
}

bool ShadowMapRendererGX2::InitDepthShader() {
    if (m_depthProgram != 0u) return true;
    const auto& gl = GetFunctions();
    const GLuint vs = CompileShadowShader(GL_VERTEX_SHADER_VAL, kShadowVS);
    const GLuint fs = CompileShadowShader(GL_FRAGMENT_SHADER_VAL, kShadowFS);
    if (vs == 0u || fs == 0u) {
        if (vs != 0u) gl.DeleteShader(vs);
        if (fs != 0u) gl.DeleteShader(fs);
        return false;
    }
    const GLuint prog = gl.CreateProgram();
    if (prog == 0u) {
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);
        return false;
    }
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    GLint linked = 0;
    gl.GetProgramiv(prog, GL_LINK_STATUS_VAL, &linked);
    if (linked == 0) {
        gl.DeleteProgram(prog);
        return false;
    }
    m_depthProgram = prog;
    m_mvpLoc = gl.GetUniformLocation(prog, "uMVP");
    return true;
}

bool ShadowMapRendererGX2::InitDepthInstShader() {
    if (m_depthInstProgram != 0u && m_instMatrixVbo != 0u) return true;
    const auto& gl = GetFunctions();
    if (!gl.DrawElementsInstanced || !gl.VertexAttribDivisor || !gl.BufferSubData ||
        !gl.GenBuffers || !gl.BindBuffer || !gl.BufferData) {
        return false;
    }
    if (m_depthInstProgram == 0u) {
        const GLuint vs = CompileShadowShader(GL_VERTEX_SHADER_VAL, kShadowInstVS);
        const GLuint fs = CompileShadowShader(GL_FRAGMENT_SHADER_VAL, kShadowFS);
        if (vs == 0u || fs == 0u) {
            if (vs != 0u) gl.DeleteShader(vs);
            if (fs != 0u) gl.DeleteShader(fs);
            return false;
        }
        const GLuint prog = gl.CreateProgram();
        if (prog == 0u) {
            gl.DeleteShader(vs);
            gl.DeleteShader(fs);
            return false;
        }
        gl.AttachShader(prog, vs);
        gl.AttachShader(prog, fs);
        gl.LinkProgram(prog);
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);

        GLint linked = 0;
        gl.GetProgramiv(prog, GL_LINK_STATUS_VAL, &linked);
        if (linked == 0) {
            gl.DeleteProgram(prog);
            return false;
        }
        m_depthInstProgram = prog;
        m_instVpLoc = gl.GetUniformLocation(prog, "uLightVP");
    }
    if (m_instMatrixVbo == 0u) {
        GLuint instVbo = 0u;
        gl.GenBuffers(1, &instVbo);
        if (instVbo == 0u) {
            if (m_depthInstProgram != 0u && gl.DeleteProgram) {
                gl.DeleteProgram(m_depthInstProgram);
                m_depthInstProgram = 0u;
                m_instVpLoc = -1;
            }
            return false;
        }
        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, instVbo);
        gl.BufferData(GL_ARRAY_BUFFER_VAL,
                      static_cast<GLsizeiptr>(SHADOW_INST_MAX_PER_DRAW * sizeof(Matrix4x4)),
                      nullptr,
                      GL_DYNAMIC_DRAW_VAL);
        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, 0u);
        m_instMatrixVbo = instVbo;
    }
    return true;
}

bool ShadowMapRendererGX2::InitDepthSkinShader() {
    if (m_depthSkinProgram != 0u) return true;
    const auto& gl = GetFunctions();
    const GLuint vs = CompileShadowShader(GL_VERTEX_SHADER_VAL, kShadowSkinVS);
    const GLuint fs = CompileShadowShader(GL_FRAGMENT_SHADER_VAL, kShadowFS);
    if (vs == 0u || fs == 0u) {
        if (vs != 0u) gl.DeleteShader(vs);
        if (fs != 0u) gl.DeleteShader(fs);
        return false;
    }
    const GLuint prog = gl.CreateProgram();
    if (prog == 0u) {
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);
        return false;
    }
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    GLint linked = 0;
    gl.GetProgramiv(prog, GL_LINK_STATUS_VAL, &linked);
    if (linked == 0) {
        gl.DeleteProgram(prog);
        return false;
    }
    m_depthSkinProgram = prog;
    m_skinMvpLoc = gl.GetUniformLocation(prog, "uLightMVP");
    m_skinBonesLoc = gl.GetUniformLocation(prog, "uBones");
    return true;
}

bool ShadowMapRendererGX2::Initialize(uint32_t resolution) {
    if (resolution < 256u || resolution > 2048u) {
        return false;
    }
    if (m_initialized && !m_isCsmAtlas && m_resolution == resolution) {
        return true;
    }
    Shutdown();

    m_resolution = resolution;
    m_atlasWidth = resolution;
    m_atlasHeight = resolution;
    m_isCsmAtlas = false;
    m_activeCascadeCount = 1u;
    return InitializeSurface(m_atlasWidth, m_atlasHeight);
}

bool ShadowMapRendererGX2::InitializeCSM(uint32_t cascadeResolution, uint32_t cascadeCount) {
    const uint32_t clampedCascades = std::clamp(cascadeCount, 1u, MAX_CSM_CASCADES);
    const uint32_t maxSingleRes = (clampedCascades == 1u) ? 2048u : 1024u;
    const uint32_t clampedRes = std::clamp(cascadeResolution, 256u, maxSingleRes);
    const uint32_t targetW = clampedRes * clampedCascades;
    const uint32_t targetH = clampedRes;
    if (m_initialized && m_isCsmAtlas == (clampedCascades > 1u) &&
        m_resolution == clampedRes && m_activeCascadeCount == clampedCascades &&
        m_atlasWidth == targetW && m_atlasHeight == targetH) {
        return true;
    }
    Shutdown();

    m_resolution = clampedRes;
    m_atlasWidth = targetW;
    m_atlasHeight = targetH;
    m_activeCascadeCount = clampedCascades;
    m_isCsmAtlas = (clampedCascades > 1u);
    return InitializeSurface(m_atlasWidth, m_atlasHeight);
}

bool ShadowMapRendererGX2::InitializeSurface(uint32_t width, uint32_t height) {
    if (!IsLoaded() && !LoadFunctions()) {
        return false;
    }

    const auto& gl = GetFunctions();
    if (!gl.GenFramebuffers || !gl.BindFramebuffer || !gl.GenTextures || !gl.BindTexture ||
        !gl.TexImage2D || !gl.FramebufferTexture2D || !gl.CheckFramebufferStatus ||
        !gl.GenVertexArrays || !gl.DrawBuffer || !gl.ReadBuffer) {
        return false;
    }

    if (!InitDepthShader()) {
        Shutdown();
        return false;
    }
    (void)InitDepthInstShader();
    (void)InitDepthSkinShader();

    GLuint fbo = 0u;
    GLuint tex = 0u;
    GLuint vao = 0u;
    GLuint instVao = 0u;
    GLuint skinVao = 0u;
    gl.GenFramebuffers(1, &fbo);
    gl.GenTextures(1, &tex);
    gl.GenVertexArrays(1, &vao);
    gl.GenVertexArrays(1, &instVao);
    gl.GenVertexArrays(1, &skinVao);
    if (fbo == 0u || tex == 0u || vao == 0u || instVao == 0u || skinVao == 0u) {
        if (skinVao != 0u && gl.DeleteVertexArrays) gl.DeleteVertexArrays(1, &skinVao);
        if (instVao != 0u && gl.DeleteVertexArrays) gl.DeleteVertexArrays(1, &instVao);
        if (vao != 0u && gl.DeleteVertexArrays) gl.DeleteVertexArrays(1, &vao);
        if (tex != 0u && gl.DeleteTextures) gl.DeleteTextures(1, &tex);
        if (fbo != 0u && gl.DeleteFramebuffers) gl.DeleteFramebuffers(1, &fbo);
        Shutdown();
        return false;
    }

    if (gl.ActiveTexture) gl.ActiveTexture(GL_TEXTURE0_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, tex);
    gl.TexImage2D(GL_TEXTURE_2D_VAL,
                  0,
                  static_cast<GLint>(GL_DEPTH_COMPONENT32F_VAL),
                  static_cast<GLsizei>(width),
                  static_cast<GLsizei>(height),
                  0,
                  GL_DEPTH_COMPONENT_VAL,
                  GL_FLOAT_VAL,
                  nullptr);
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_S_VAL, static_cast<GLint>(GL_CLAMP_TO_BORDER_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_T_VAL, static_cast<GLint>(GL_CLAMP_TO_BORDER_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAX_LEVEL_VAL, 0);
    if (gl.TexParameterfv) {
        static constexpr GLfloat kBorder[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        gl.TexParameterfv(GL_TEXTURE_2D_VAL, GL_TEXTURE_BORDER_COLOR_VAL, kBorder);
    }
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);

    gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, fbo);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER_VAL, GL_DEPTH_ATTACHMENT_VAL, GL_TEXTURE_2D_VAL, tex, 0);
    gl.DrawBuffer(GL_NONE_VAL);
    gl.ReadBuffer(GL_NONE_VAL);
    const GLenum status = gl.CheckFramebufferStatus(GL_FRAMEBUFFER_VAL);
    gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, 0u);

    if (status != GL_FRAMEBUFFER_COMPLETE_VAL) {
        gl.DeleteVertexArrays(1, &skinVao);
        gl.DeleteVertexArrays(1, &instVao);
        gl.DeleteVertexArrays(1, &vao);
        gl.DeleteTextures(1, &tex);
        gl.DeleteFramebuffers(1, &fbo);
        Shutdown();
        return false;
    }

    m_shadowFbo = fbo;
    m_shadowVao = vao;
    m_shadowInstVao = instVao;
    m_shadowSkinVao = skinVao;
    m_shadowTexture.glTextureId = tex;
    m_shadowTexture.width = width;
    m_shadowTexture.height = height;
    m_shadowTexture.mipLevels = 1u;
    m_shadowTexture.isCubeAtlas = false;
    m_inShadowPass = false;
    m_initialized = true;
    return true;
}

void ShadowMapRendererGX2::Shutdown() {
    if (IsLoaded()) {
        const auto& gl = GetFunctions();
        if (m_shadowFbo != 0u && gl.DeleteFramebuffers) {
            const GLuint id = m_shadowFbo;
            gl.DeleteFramebuffers(1, &id);
        }
        if (m_shadowVao != 0u && gl.DeleteVertexArrays) {
            const GLuint id = m_shadowVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_shadowInstVao != 0u && gl.DeleteVertexArrays) {
            const GLuint id = m_shadowInstVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_shadowSkinVao != 0u && gl.DeleteVertexArrays) {
            const GLuint id = m_shadowSkinVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_instMatrixVbo != 0u && gl.DeleteBuffers) {
            const GLuint id = m_instMatrixVbo;
            gl.DeleteBuffers(1, &id);
        }
        if (m_shadowTexture.glTextureId != 0u && gl.DeleteTextures) {
            const GLuint id = m_shadowTexture.glTextureId;
            gl.DeleteTextures(1, &id);
        }
        if (m_depthProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_depthProgram);
        }
        if (m_depthInstProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_depthInstProgram);
        }
        if (m_depthSkinProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_depthSkinProgram);
        }
    }
    m_shadowFbo = 0u;
    m_shadowVao = 0u;
    m_shadowInstVao = 0u;
    m_shadowSkinVao = 0u;
    m_instMatrixVbo = 0u;
    m_depthProgram = 0u;
    m_depthInstProgram = 0u;
    m_depthSkinProgram = 0u;
    m_mvpLoc = -1;
    m_instVpLoc = -1;
    m_skinMvpLoc = -1;
    m_skinBonesLoc = -1;
    m_boundShader = BoundShadowShader::DepthStatic;
    m_shadowTexture = GX2Texture{};
    m_hasSavedViewport = false;
    m_inShadowPass = false;
    m_shadowPassStartTicks = 0u;
    m_initialized = false;
}

bool ShadowMapRendererGX2::BeginShadowPass(const Matrix4x4& lightViewProj,
                                           void* contextState,
                                           bool cullFrontFaces,
                                           float depthBiasUnits,
                                           float depthBiasSlope) {
    (void)contextState;
    if (!m_initialized || !IsLoaded() || m_shadowFbo == 0u || m_depthProgram == 0u) return false;

    const auto& gl = GetFunctions();
    m_lightViewProj = lightViewProj;
    m_cascadeLightVP[0] = lightViewProj;
    m_inShadowPass = true;

    if (gl.GetIntegerv) {
        gl.GetIntegerv(GL_VIEWPORT_VAL, m_savedViewport);
        m_hasSavedViewport = true;
    }

    gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, m_shadowFbo);
    gl.Disable(GL_SCISSOR_TEST_VAL);
    gl.Viewport(0, 0, static_cast<GLsizei>(m_atlasWidth), static_cast<GLsizei>(m_atlasHeight));
    gl.Enable(GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL_TRUE_VAL);
    gl.DepthFunc(GL_LESS_VAL);
    gl.ColorMask(GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL);
    gl.Clear(GL_DEPTH_BUFFER_BIT_VAL);

    if (cullFrontFaces) {
        gl.Enable(GL_CULL_FACE_VAL);
        gl.CullFace(GL_FRONT_VAL);
        gl.FrontFace(GL_CCW_VAL);
    } else {
        gl.Disable(GL_CULL_FACE_VAL);
    }

    if ((depthBiasSlope != 0.0f || depthBiasUnits != 0.0f) && gl.PolygonOffset) {
        gl.Enable(GL_POLYGON_OFFSET_FILL_VAL);
        gl.PolygonOffset(depthBiasSlope, depthBiasUnits);
    } else {
        gl.Disable(GL_POLYGON_OFFSET_FILL_VAL);
    }

    gl.UseProgram(m_depthProgram);
    m_boundShader = BoundShadowShader::DepthStatic;
    m_shadowPassStartTicks = PlatformClock::GetPerformanceCounter();
    return true;
}

bool ShadowMapRendererGX2::BeginShadowPassCSM(const ShadowCascade* cascades,
                                              uint32_t cascadeCount,
                                              void* contextState,
                                              bool cullFrontFaces,
                                              float depthBiasUnits,
                                              float depthBiasSlope) {
    if (!cascades || cascadeCount == 0u) return false;
    const uint32_t count = std::min(cascadeCount, m_activeCascadeCount);
    for (uint32_t i = 0u; i < count; ++i) {
        m_cascadeLightVP[i] = cascades[i].lightViewProjMatrix;
        m_cascadeSplitFar[i] = cascades[i].splitDepthFar;
    }
    if (!BeginShadowPass(m_cascadeLightVP[0], contextState, cullFrontFaces, depthBiasUnits, depthBiasSlope)) {
        return false;
    }
    SelectCascade(0u);
    return true;
}

void ShadowMapRendererGX2::SelectCascade(uint32_t cascadeIndex) {
    if (!m_inShadowPass || !IsLoaded() || m_activeCascadeCount == 0u) return;
    const auto& gl = GetFunctions();
    const uint32_t idx = std::min(cascadeIndex, m_activeCascadeCount - 1u);
    m_lightViewProj = m_cascadeLightVP[idx];
    const GLint x = m_isCsmAtlas ? static_cast<GLint>(idx * m_resolution) : 0;
    const GLsizei res = static_cast<GLsizei>(m_resolution);
    gl.Viewport(x, 0, res, res);
    if (m_isCsmAtlas && gl.Scissor) {
        gl.Enable(GL_SCISSOR_TEST_VAL);
        gl.Scissor(x, 0, res, res);
    } else {
        gl.Disable(GL_SCISSOR_TEST_VAL);
    }
}

void ShadowMapRendererGX2::RenderCaster(const StaticMesh& mesh, const Matrix4x4& modelMatrix) {
    if (!mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;
    RenderCasterBuffers(*const_cast<GX2RBuffer*>(mesh.GetVBO()),
                        *const_cast<GX2RBuffer*>(mesh.GetIBO()),
                        mesh.GetIndexCount(),
                        mesh.GetHeader().vertexStride,
                        modelMatrix,
                        mesh.GetHeader().indexFormat == 1u);
}

void ShadowMapRendererGX2::RenderCasterInstanced(const StaticMesh& mesh,
                                                 const Matrix4x4* modelMatrices,
                                                 uint32_t instanceCount) {
    if (!m_inShadowPass || !IsLoaded() || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() ||
        !modelMatrices || instanceCount == 0u || mesh.GetIndexCount() == 0u) {
        return;
    }

    const GX2RBuffer& vbo = *mesh.GetVBO();
    const GX2RBuffer& ibo = *mesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    const auto& gl = GetFunctions();
    const GLenum idxType = (mesh.GetHeader().indexFormat == 1u) ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL;
    const GLsizei count = static_cast<GLsizei>(mesh.GetIndexCount());

    if (m_depthInstProgram != 0u && m_instMatrixVbo != 0u && m_shadowInstVao != 0u &&
        gl.DrawElementsInstanced && gl.VertexAttribDivisor && gl.BufferSubData) {
        if (m_boundShader != BoundShadowShader::DepthInst) {
            gl.UseProgram(m_depthInstProgram);
            m_boundShader = BoundShadowShader::DepthInst;
        }
        gl.UniformMatrix4fv(m_instVpLoc, 1, GL_FALSE_VAL, m_lightViewProj.m);
        gl.BindVertexArray(m_shadowInstVao);
        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
        gl.EnableVertexAttribArray(0u);
        gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL,
                               static_cast<GLsizei>(mesh.GetHeader().vertexStride),
                               reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
        gl.VertexAttribDivisor(0u, 0u);
        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, m_instMatrixVbo);
        for (GLuint col = 0u; col < 4u; ++col) {
            const GLuint loc = 1u + col;
            gl.EnableVertexAttribArray(loc);
            gl.VertexAttribPointer(loc, 4, GL_FLOAT_VAL, GL_FALSE_VAL,
                                   static_cast<GLsizei>(sizeof(Matrix4x4)),
                                   reinterpret_cast<const void*>(static_cast<uintptr_t>(col * 16u)));
            gl.VertexAttribDivisor(loc, 1u);
        }
        gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);

        uint32_t offset = 0u;
        while (offset < instanceCount) {
            const uint32_t batchCount = std::min(instanceCount - offset, SHADOW_INST_MAX_PER_DRAW);
            const GLsizeiptr batchBytes = static_cast<GLsizeiptr>(batchCount * sizeof(Matrix4x4));
            // Buffer orphaning para evitar stalls en drivers OpenGL al emitir múltiples batches por frame
            gl.BufferData(GL_ARRAY_BUFFER_VAL,
                          static_cast<GLsizeiptr>(SHADOW_INST_MAX_PER_DRAW * sizeof(Matrix4x4)),
                          nullptr,
                          GL_DYNAMIC_DRAW_VAL);
            gl.BufferSubData(GL_ARRAY_BUFFER_VAL, 0, batchBytes, modelMatrices + offset);
            gl.DrawElementsInstanced(GL_TRIANGLES_VAL, count, idxType, nullptr,
                                     static_cast<GLsizei>(batchCount));
            offset += batchCount;
        }
        return;
    }

    if (m_boundShader != BoundShadowShader::DepthStatic) {
        gl.UseProgram(m_depthProgram);
        m_boundShader = BoundShadowShader::DepthStatic;
    }

    gl.BindVertexArray(m_shadowVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL,
                           static_cast<GLsizei>(mesh.GetHeader().vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);

    for (uint32_t i = 0u; i < instanceCount; ++i) {
        const Matrix4x4 mvp = m_lightViewProj * modelMatrices[i];
        gl.UniformMatrix4fv(m_mvpLoc, 1, GL_FALSE_VAL, mvp.m);
        gl.DrawElements(GL_TRIANGLES_VAL, count, idxType, nullptr);
    }
}

void ShadowMapRendererGX2::RenderCasterBuffers(GX2RBuffer& vbo,
                                               GX2RBuffer& ibo,
                                               uint32_t indexCount,
                                               uint32_t vertexStride,
                                               const Matrix4x4& modelMatrix,
                                               bool use32BitIndices) {
    if (!m_inShadowPass || !IsLoaded() || vbo.glBufferId == 0u || ibo.glBufferId == 0u || indexCount == 0u) {
        return;
    }

    const auto& gl = GetFunctions();
    if (m_boundShader != BoundShadowShader::DepthStatic) {
        gl.UseProgram(m_depthProgram);
        m_boundShader = BoundShadowShader::DepthStatic;
    }
    const Matrix4x4 mvp = m_lightViewProj * modelMatrix;
    gl.UniformMatrix4fv(m_mvpLoc, 1, GL_FALSE_VAL, mvp.m);

    gl.BindVertexArray(m_shadowVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, static_cast<GLsizei>(vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(indexCount),
                    use32BitIndices ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);
}

void ShadowMapRendererGX2::RenderSkinnedCaster(const StaticMesh& skinnedMesh,
                                               const Matrix4x4& modelMatrix,
                                               const Matrix4x4* boneMatrices,
                                               uint32_t boneCount) {
    if (!m_inShadowPass || !IsLoaded() || m_depthSkinProgram == 0u || m_shadowSkinVao == 0u ||
        !skinnedMesh.IsLoaded() || !skinnedMesh.GetVBO() || !skinnedMesh.GetIBO() ||
        skinnedMesh.GetIndexCount() == 0u || !boneMatrices || boneCount == 0u ||
        skinnedMesh.GetHeader().vertexStride < SKINNED_VERTEX_STRIDE) {
        return;
    }

    const auto& gl = GetFunctions();
    if (m_boundShader != BoundShadowShader::DepthSkin) {
        gl.UseProgram(m_depthSkinProgram);
        m_boundShader = BoundShadowShader::DepthSkin;
    }

    const Matrix4x4 mvp = m_lightViewProj * modelMatrix;
    gl.UniformMatrix4fv(m_skinMvpLoc, 1, GL_FALSE_VAL, mvp.m);

    Matrix4x4 bonePalette[24];
    const uint32_t clampedBones = std::min<uint32_t>(boneCount, 24u);
    for (uint32_t b = 0u; b < clampedBones; ++b) {
        bonePalette[b] = boneMatrices[b];
    }
    for (uint32_t b = clampedBones; b < 24u; ++b) {
        bonePalette[b] = Matrix4x4::Identity();
    }
    if (m_skinBonesLoc >= 0) {
        gl.UniformMatrix4fv(m_skinBonesLoc, 24, GL_FALSE_VAL, bonePalette[0].m);
    }

    const GLsizei stride = static_cast<GLsizei>(skinnedMesh.GetHeader().vertexStride);
    gl.BindVertexArray(m_shadowSkinVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, skinnedMesh.GetVBO()->glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(SkinnedMeshVertex, pos)));
    gl.EnableVertexAttribArray(1u);
    if (gl.VertexAttribIPointer) {
        gl.VertexAttribIPointer(1u, 4, GL_UNSIGNED_BYTE_VAL, stride,
                                reinterpret_cast<const void*>(offsetof(SkinnedMeshVertex, boneIndices)));
    }
    gl.EnableVertexAttribArray(2u);
    gl.VertexAttribPointer(2u, 4, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(SkinnedMeshVertex, boneWeights)));

    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, skinnedMesh.GetIBO()->glBufferId);
    const bool use32 = (skinnedMesh.GetHeader().indexFormat == 1u);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(skinnedMesh.GetIndexCount()),
                    use32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);
}

void ShadowMapRendererGX2::EndShadowPass(void* contextState,
                                         void* restoreColor,
                                         void* restoreDepth,
                                         uint32_t restoreWidth,
                                         uint32_t restoreHeight) {
    (void)contextState;
    (void)restoreColor;
    (void)restoreDepth;
    if (!IsLoaded()) return;

    const auto& gl = GetFunctions();
    m_inShadowPass = false;
    gl.Disable(GL_SCISSOR_TEST_VAL);
    gl.Disable(GL_POLYGON_OFFSET_FILL_VAL);
    gl.CullFace(GL_BACK_VAL);
    gl.Disable(GL_CULL_FACE_VAL);
    gl.ColorMask(GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
    gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, 0u);
    if (m_hasSavedViewport && m_savedViewport[2] > 0 && m_savedViewport[3] > 0) {
        gl.Viewport(m_savedViewport[0], m_savedViewport[1], m_savedViewport[2], m_savedViewport[3]);
    } else {
        gl.Viewport(0, 0,
                    static_cast<GLsizei>(std::max(1u, restoreWidth)),
                    static_cast<GLsizei>(std::max(1u, restoreHeight)));
    }
    if (m_shadowPassStartTicks != 0u) {
        const uint64_t endTicks = PlatformClock::GetPerformanceCounter();
        const uint64_t delta = (endTicks >= m_shadowPassStartTicks) ? (endTicks - m_shadowPassStartTicks) : 0u;
        EngineProfiler::Instance().AddZoneTicks(ProfileZone::ShadowPass, delta);
        m_shadowPassStartTicks = 0u;
    }
}

void ShadowMapRendererGX2::BindShadowMap(uint32_t texSlot, uint32_t samplerSlot) const {
    BindShadowMapRaw(texSlot, samplerSlot);
}

void ShadowMapRendererGX2::BindShadowMapRaw(uint32_t texSlot, uint32_t samplerSlot) const {
    (void)samplerSlot;
    if (!m_initialized || !IsLoaded() || m_shadowTexture.glTextureId == 0u) return;
    const auto& gl = GetFunctions();
    gl.ActiveTexture(GL_TEXTURE0_VAL + texSlot);
    gl.BindTexture(GL_TEXTURE_2D_VAL, m_shadowTexture.glTextureId);
    if (texSlot != 0u) {
        gl.ActiveTexture(GL_TEXTURE0_VAL);
    }
}

} // namespace Neleo
