#include "Graphics/SSAOPassGX2.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo::Graphics {

namespace {

constexpr const char* kSsaoFullscreenVS = R"(
#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

constexpr const char* kSsaoFS = R"(
#version 330 core
in vec2 vUV;

uniform sampler2D uDepthTex;
uniform vec4 uSsaoData[3];

out vec4 fragColor;

vec3 ReconstructViewPos(vec2 uv, float depth) {
    float ndcZ = depth * 2.0 - 1.0;
    float nearZ = uSsaoData[0].z;
    float farZ  = uSsaoData[0].w;
    float linZ  = (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
    vec2 ndcXY  = uv * 2.0 - 1.0;
    return vec3(ndcXY.x * uSsaoData[0].x * linZ,
                ndcXY.y * uSsaoData[0].y * linZ,
                -linZ);
}

vec2 ProjectViewToUV(vec3 posVS) {
    float invNegZ = 1.0 / max(-posVS.z, 0.001);
    vec2 ndcXY = vec2((posVS.x / max(uSsaoData[0].x, 0.001)) * invNegZ,
                      (posVS.y / max(uSsaoData[0].y, 0.001)) * invNegZ);
    return ndcXY * 0.5 + 0.5;
}

void main() {
    float centerDepth = texture(uDepthTex, vUV).r;
    if (centerDepth >= 0.9999) {
        fragColor = vec4(1.0, 1.0, 0.0, 1.0);
        return;
    }

    vec3 posVS = ReconstructViewPos(vUV, centerDepth);
    float linZ = -posVS.z;
    float zEnc = clamp(linZ / (linZ + 8.0), 0.0, 1.0);

    vec3 dPdx = dFdx(posVS);
    vec3 dPdy = dFdy(posVS);
    vec3 N = cross(dPdx, dPdy);
    float nLenSq = dot(N, N);
    N = (nLenSq > 1e-12) ? (N * inversesqrt(nLenSq)) : vec3(0.0, 0.0, 1.0);
    if (N.z < 0.0) N = -N;

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = ign * 6.2831853;
    float ca = cos(angle);
    float sa = sin(angle);

    vec3 upRef = (abs(N.z) < 0.95) ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(upRef, N));
    vec3 B = cross(N, T);
    vec3 Trot = T * ca + B * sa;
    vec3 Brot = -T * sa + B * ca;

    const vec3 kKernel[8] = vec3[8](
        vec3( 0.24,  0.12, 0.18),
        vec3(-0.31,  0.22, 0.24),
        vec3( 0.14, -0.39, 0.28),
        vec3(-0.22, -0.34, 0.35),
        vec3( 0.56,  0.29, 0.31),
        vec3(-0.62,  0.16, 0.42),
        vec3( 0.28, -0.68, 0.46),
        vec3(-0.44, -0.64, 0.55)
    );

    float radius = max(uSsaoData[1].x, 0.05);
    float bias   = max(uSsaoData[1].y, 0.002);
    float occ    = 0.0;

    for (int i = 0; i < 8; ++i) {
        vec3 k = kKernel[i];
        vec3 sampleVS = posVS + (Trot * k.x + Brot * k.y + N * k.z) * radius;
        vec2 suv = ProjectViewToUV(sampleVS);
        if (suv.x >= 0.001 && suv.x <= 0.999 && suv.y >= 0.001 && suv.y <= 0.999) {
            float sDepth = texture(uDepthTex, suv).r;
            if (sDepth < 0.9999) {
                float sNdcZ = sDepth * 2.0 - 1.0;
                float nearZ = uSsaoData[0].z;
                float farZ  = uSsaoData[0].w;
                float sampleActualZ = -(2.0 * nearZ * farZ) / max(farZ + nearZ - sNdcZ * (farZ - nearZ), 0.0001);
                float rangeCheck = smoothstep(0.0, 1.0, radius / max(abs(posVS.z - sampleActualZ), 0.001));
                float occluded = (sampleActualZ >= sampleVS.z + bias) ? 1.0 : 0.0;
                occ += occluded * rangeCheck;
            }
        }
    }

    float rawAO = 1.0 - (occ * 0.125);
    float intensity = clamp(uSsaoData[1].z, 0.0, 2.5);
    float ao = clamp(exp2(log2(max(rawAO, 0.0001)) * max(uSsaoData[2].y, 0.5)), 0.0, 1.0);
    ao = mix(1.0, ao, clamp(intensity, 0.0, 1.0));
    fragColor = vec4(ao, zEnc, 0.0, 1.0);
}
)";

constexpr const char* kSsaoBlurFS = R"(
#version 330 core
in vec2 vUV;

uniform sampler2D uSsaoTex;
uniform vec4 uBlurData[1];

out vec4 fragColor;

void main() {
    vec4 center = texture(uSsaoTex, vUV);
    float cAO = center.r;
    float cZ  = center.g;
    if (cZ >= 0.998) {
        fragColor = center;
        return;
    }

    vec2 stepUV = uBlurData[0].xy;
    float invSigma = max(uBlurData[0].z, 12.0);
    float accumAO = cAO * 0.28;
    float accumW  = 0.28;

    const float kWeights[4] = float[4](0.12, 0.24, 0.24, 0.12);
    const float kOffsets[4] = float[4](-2.0, -1.0, 1.0, 2.0);

    for (int i = 0; i < 4; ++i) {
        vec2 suv = clamp(vUV + stepUV * kOffsets[i], vec2(0.001), vec2(0.999));
        vec4 s = texture(uSsaoTex, suv);
        float dz = abs(s.g - cZ) * invSigma;
        float w = kWeights[i] * exp(-dz * dz);
        accumAO += s.r * w;
        accumW  += w;
    }

    fragColor = vec4(accumAO / max(accumW, 0.0001), cZ, 0.0, 1.0);
}
)";

GL::GLuint CompileSSAOShader(GL::GLenum type, const char* src) noexcept {
    const auto& gl = GL::GetFunctions();
    const GL::GLuint sh = gl.CreateShader(type);
    if (sh == 0u) return 0u;
    gl.ShaderSource(sh, 1, &src, nullptr);
    gl.CompileShader(sh);
    GL::GLint ok = 0;
    gl.GetShaderiv(sh, GL::GL_COMPILE_STATUS_VAL, &ok);
    if (ok == 0) {
        gl.DeleteShader(sh);
        return 0u;
    }
    return sh;
}

GL::GLuint LinkSSAOProgram(const char* vsSrc, const char* fsSrc) noexcept {
    const auto& gl = GL::GetFunctions();
    const GL::GLuint vs = CompileSSAOShader(GL::GL_VERTEX_SHADER_VAL, vsSrc);
    const GL::GLuint fs = CompileSSAOShader(GL::GL_FRAGMENT_SHADER_VAL, fsSrc);
    if (vs == 0u || fs == 0u) {
        if (vs != 0u) gl.DeleteShader(vs);
        if (fs != 0u) gl.DeleteShader(fs);
        return 0u;
    }
    const GL::GLuint prog = gl.CreateProgram();
    if (prog == 0u) {
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);
        return 0u;
    }
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    GL::GLint linked = 0;
    gl.GetProgramiv(prog, GL::GL_LINK_STATUS_VAL, &linked);
    if (linked == 0) {
        gl.DeleteProgram(prog);
        return 0u;
    }
    return prog;
}

} // namespace

bool SSAOPassGX2::Initialize(uint32_t fullWidth, uint32_t fullHeight) {
    const uint32_t halfW = std::clamp(fullWidth / 2u, 32u, 960u);
    const uint32_t halfH = std::clamp(fullHeight / 2u, 32u, 540u);
    if (m_initialized && m_halfWidth == halfW && m_halfHeight == halfH) {
        return true;
    }
    Shutdown();

    if (!GL::IsLoaded() && !GL::LoadFunctions()) {
        return false;
    }

    m_halfWidth = halfW;
    m_halfHeight = halfH;

    if (!m_ssaoRT.Initialize(m_halfWidth, m_halfHeight, "SSAO_Raw_RT", RenderTargetFormat::RGBA8_UNorm, false, false) ||
        !m_blurRT.Initialize(m_halfWidth, m_halfHeight, "SSAO_Blur_RT", RenderTargetFormat::RGBA8_UNorm, false, false) ||
        !InitShadersAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool SSAOPassGX2::InitShadersAndQuad() {
    const auto& gl = GL::GetFunctions();
    if (!gl.GenVertexArrays) return false;

    m_ssaoProgram = LinkSSAOProgram(kSsaoFullscreenVS, kSsaoFS);
    m_blurProgram = LinkSSAOProgram(kSsaoFullscreenVS, kSsaoBlurFS);
    gl.GenVertexArrays(1, &m_fullscreenVao);
    if (m_ssaoProgram == 0u || m_blurProgram == 0u || m_fullscreenVao == 0u) {
        return false;
    }

    m_ssaoDepthLoc = gl.GetUniformLocation(m_ssaoProgram, "uDepthTex");
    m_ssaoDataLoc  = gl.GetUniformLocation(m_ssaoProgram, "uSsaoData");
    m_blurTexLoc   = gl.GetUniformLocation(m_blurProgram, "uSsaoTex");
    m_blurDataLoc  = gl.GetUniformLocation(m_blurProgram, "uBlurData");
    return true;
}

void SSAOPassGX2::Shutdown() {
    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (m_fullscreenVao != 0u && gl.DeleteVertexArrays) {
            const GL::GLuint id = m_fullscreenVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_ssaoProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_ssaoProgram);
        }
        if (m_blurProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_blurProgram);
        }
    }
    m_fullscreenVao = 0u;
    m_ssaoProgram = 0u;
    m_blurProgram = 0u;
    m_ssaoDepthLoc = -1;
    m_ssaoDataLoc = -1;
    m_blurTexLoc = -1;
    m_blurDataLoc = -1;
    m_blurRT.Shutdown();
    m_ssaoRT.Shutdown();
    m_initialized = false;
}

void SSAOPassGX2::Execute(GX2Texture* depthTexture,
                          float fovYRad,
                          float aspectRatio,
                          float nearPlane,
                          float farPlane,
                          float radius,
                          float intensity) {
    if (!m_initialized || !GL::IsLoaded() || !depthTexture || depthTexture->glTextureId == 0u ||
        m_ssaoProgram == 0u || m_blurProgram == 0u || m_fullscreenVao == 0u) {
        return;
    }

    const auto& gl = GL::GetFunctions();
    GL::GLint savedViewport[4]{0, 0, 1280, 720};
    bool hasSavedVP = false;
    if (gl.GetIntegerv) {
        gl.GetIntegerv(GL::GL_VIEWPORT_VAL, savedViewport);
        hasSavedVP = true;
    }

    const float tanHalfFovY = std::tan(std::clamp(fovYRad, 0.2f, 2.4f) * 0.5f);
    const float tanHalfFovX = tanHalfFovY * std::max(0.5f, aspectRatio);
    const float invW = 1.0f / static_cast<float>(std::max(1u, m_halfWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, m_halfHeight));

    gl.Disable(GL::GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL::GL_FALSE_VAL);
    gl.Disable(GL::GL_CULL_FACE_VAL);
    gl.Disable(GL::GL_BLEND_VAL);
    gl.Disable(GL::GL_SCISSOR_TEST_VAL);

    // 1. Pase SSAO raw
    if (m_ssaoRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        const float ssaoData[12] = {
            tanHalfFovX, tanHalfFovY, std::max(0.05f, nearPlane), std::max(nearPlane + 1.0f, farPlane),
            std::clamp(radius, 0.1f, 3.0f), 0.025f, std::clamp(intensity, 0.0f, 2.0f), invW,
            invH, 1.6f, 0.0f, 0.0f
        };
        gl.UseProgram(m_ssaoProgram);
        gl.Uniform4fv(m_ssaoDataLoc, 3, ssaoData);
        gl.Uniform1i(m_ssaoDepthLoc, 0);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTexture->glTextureId);
        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
        m_ssaoRT.FlushForSampling();
    }

    // 2. Blur Bilateral Separable Horizontal
    if (m_blurRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        const float blurDataH[4] = { invW, 0.0f, 28.0f, 0.0f };
        const GX2Texture* rawTex = m_ssaoRT.GetColorTexture();
        gl.UseProgram(m_blurProgram);
        gl.Uniform4fv(m_blurDataLoc, 1, blurDataH);
        gl.Uniform1i(m_blurTexLoc, 0);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, rawTex ? rawTex->glTextureId : 0u);
        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
        m_blurRT.FlushForSampling();
    }

    // 3. Blur Bilateral Separable Vertical
    if (m_ssaoRT.BeginPass(1.0f, 1.0f, 0.0f, 1.0f)) {
        const float blurDataV[4] = { 0.0f, invH, 28.0f, 0.0f };
        const GX2Texture* blurTex = m_blurRT.GetColorTexture();
        gl.UseProgram(m_blurProgram);
        gl.Uniform4fv(m_blurDataLoc, 1, blurDataV);
        gl.Uniform1i(m_blurTexLoc, 0);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, blurTex ? blurTex->glTextureId : 0u);
        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
        m_ssaoRT.FlushForSampling();
    }

    gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
    gl.DepthMask(GL::GL_TRUE_VAL);
    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, 0u);
    if (hasSavedVP && savedViewport[2] > 0 && savedViewport[3] > 0) {
        gl.Viewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    }
}

} // namespace Neleo::Graphics
