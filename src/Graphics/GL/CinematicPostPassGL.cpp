#include "Graphics/CinematicPostPassGX2.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include <algorithm>
#include <cstring>

namespace Neleo::Graphics {

namespace {

constexpr const char* kCinFullscreenVS = R"(
#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

constexpr const char* kCinAtmoFogFS = R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;
uniform vec4 uFogData[11];
out vec4 fragColor;

void main() {
    vec3 sceneCol = texture(uSceneHDR, vUV).rgb;
    float depth = texture(uDepthTex, vUV).r;
    if (depth >= 0.9998) {
        fragColor = vec4(sceneCol, 1.0);
        return;
    }

    float ySign = uFogData[8].z;
    vec3 ndc = vec3(vUV.x * 2.0 - 1.0, (vUV.y * 2.0 - 1.0) * ySign, depth * 2.0 - 1.0);
    vec4 wp = uFogData[0] * ndc.x + uFogData[1] * ndc.y + uFogData[2] * ndc.z + uFogData[3];
    float invW = 1.0 / max(abs(wp.w), 1e-5);
    vec3 worldPos = wp.xyz * invW;

    vec3 toFrag = worldPos - uFogData[4].xyz;
    float distSq = dot(toFrag, toFrag);
    float invDist = inversesqrt(max(distSq, 1e-5));
    float dist = distSq * invDist;
    vec3 viewDir = toFrag * invDist;

    float fogAmt = 0.0;
    float aerialExt = uFogData[9].x;
    float mistDens = uFogData[9].w;
    if (aerialExt > 0.00001 || mistDens > 0.00001) {
        float aerialDist = max(dist - uFogData[9].y, 0.0);
        float scaleH = max(uFogData[9].z, 50.0);
        float aerialH = exp(-max(worldPos.y, 0.0) / scaleH);
        float aerialAmt = 1.0 - exp(-aerialDist * max(aerialExt, 0.0) * aerialH);

        float mistH = exp(-max(worldPos.y - uFogData[8].w, 0.0) * max(uFogData[10].x, 0.0));
        float mistAmt = (1.0 - exp(-dist * max(mistDens, 0.0))) * mistH;
        fogAmt = 1.0 - (1.0 - clamp(aerialAmt, 0.0, 1.0)) * (1.0 - clamp(mistAmt, 0.0, 1.0));
    } else {
        float fogDist = max(dist - uFogData[5].w, 0.0);
        float heightFactor = exp(-max(worldPos.y - uFogData[6].w, 0.0) * max(uFogData[7].w, 0.0));
        fogAmt = (1.0 - exp(-fogDist * max(uFogData[4].w, 0.0))) * clamp(heightFactor, 0.05, 1.0);
    }
    fogAmt = clamp(fogAmt, 0.0, clamp(uFogData[8].y, 0.0, 1.0));

    float sunDot = max(dot(viewDir, normalize(uFogData[7].xyz)), 0.0);
    float sun2 = sunDot * sunDot;
    float mie = sun2 * sun2;
    vec3 fogCol = mix(uFogData[5].rgb, uFogData[6].rgb, mie * clamp(uFogData[8].x, 0.0, 1.0));

    fragColor = vec4(mix(sceneCol, fogCol, fogAmt), 1.0);
}
)";

constexpr const char* kCinDoFFS = R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;
uniform sampler2D uHalfDofTex;
uniform vec4 uDofData[2];
out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    float nearZ = max(uDofData[1].z, 0.05);
    float farZ  = max(uDofData[1].w, nearZ + 1.0);
    float depth = texture(uDepthTex, vUV).r;
    float linZ  = LinearizeDepth(depth, nearZ, farZ);

    float focusDist  = max(uDofData[0].y, 0.25);
    float focusRange = max(uDofData[0].z, 0.25);
    float maxRadius  = max(uDofData[0].w, 0.0);
    float coc = clamp(abs(linZ - focusDist) / focusRange, 0.0, 1.0);
    if (depth >= 0.9995) {
        coc = min(clamp((farZ - focusDist) / focusRange, 0.0, 1.0), 0.65);
    }

    if (uDofData[0].x < 0.5) {
        vec2 stepUV = uDofData[1].xy * (maxRadius * coc);
        vec3 acc = texture(uSceneHDR, vUV).rgb;
        float wSum = 1.0;

        vec2 suv = clamp(vUV + vec2(1.000, 0.000) * stepUV, vec2(0.002), vec2(0.998));
        float scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        float w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(0.500, 0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-0.500, 0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-1.000, 0.000) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-0.500, -0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(0.500, -0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        fragColor = vec4(acc / max(wSum, 0.0001), coc);
        return;
    }

    vec3 sharpCol = texture(uSceneHDR, vUV).rgb;
    vec4 halfBlur = texture(uHalfDofTex, vUV);
    float blendCoc = clamp(coc, 0.0, 1.0);
    fragColor = vec4(mix(sharpCol, halfBlur.rgb, smoothstep(0.06, 0.90, blendCoc)), 1.0);
}
)";

constexpr const char* kCinMBlurFS = R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;
uniform vec4 uMBlurData[6];
out vec4 fragColor;

void main() {
    float depth = texture(uDepthTex, vUV).r;

    float ySign = uMBlurData[5].x;
    vec3 ndc = vec3(vUV.x * 2.0 - 1.0, (vUV.y * 2.0 - 1.0) * ySign, depth * 2.0 - 1.0);
    vec4 prevClip = uMBlurData[0] * ndc.x +
                    uMBlurData[1] * ndc.y +
                    uMBlurData[2] * ndc.z +
                    uMBlurData[3];
    float validW = step(0.05, prevClip.w);
    float invW = 1.0 / max(prevClip.w, 0.05);
    vec2 prevNDC = clamp(prevClip.xy * invW, vec2(-2.0), vec2(2.0));
    vec2 prevUV = vec2(prevNDC.x * 0.5 + 0.5, (prevNDC.y * ySign) * 0.5 + 0.5);

    float skyScale = (depth >= 0.9995) ? 0.30 : 1.0;
    vec2 rawVel = (vUV - prevUV) * (uMBlurData[4].x * validW * skyScale);
    float maxVel = clamp(uMBlurData[4].y, 0.001, 0.035);
    vec2 vel = clamp(rawVel, vec2(-maxVel), vec2(maxVel));
    float vLen = length(vel);
    if (vLen > maxVel) {
        vel *= maxVel / max(vLen, 0.0001);
    }
    if (dot(vel, vel) < 1e-7) {
        fragColor = vec4(texture(uSceneHDR, vUV).rgb, 1.0);
        return;
    }

    vec3 c0 = clamp(texture(uSceneHDR, vUV).rgb, vec3(0.0), vec3(8.0));
    vec2 uv1 = clamp(vUV - vel * 0.45, 0.002, 0.998);
    vec2 uv2 = clamp(vUV - vel * 0.18, 0.002, 0.998);
    vec2 uv3 = clamp(vUV + vel * 0.18, 0.002, 0.998);
    vec2 uv4 = clamp(vUV + vel * 0.45, 0.002, 0.998);
    float dTol = 0.006 + (1.0 - depth) * 0.02;
    float w1 = 0.12 * clamp(1.0 - abs(texture(uDepthTex, uv1).r - depth) / dTol, 0.0, 1.0);
    float w2 = 0.20 * clamp(1.0 - abs(texture(uDepthTex, uv2).r - depth) / dTol, 0.0, 1.0);
    float w3 = 0.20 * clamp(1.0 - abs(texture(uDepthTex, uv3).r - depth) / dTol, 0.0, 1.0);
    float w4 = 0.12 * clamp(1.0 - abs(texture(uDepthTex, uv4).r - depth) / dTol, 0.0, 1.0);
    float wSum = 0.36 + w1 + w2 + w3 + w4;
    vec3 acc = (c0 * 0.36
              + clamp(texture(uSceneHDR, uv1).rgb, vec3(0.0), vec3(8.0)) * w1
              + clamp(texture(uSceneHDR, uv2).rgb, vec3(0.0), vec3(8.0)) * w2
              + clamp(texture(uSceneHDR, uv3).rgb, vec3(0.0), vec3(8.0)) * w3
              + clamp(texture(uSceneHDR, uv4).rgb, vec3(0.0), vec3(8.0)) * w4) / max(wSum, 0.001);
    fragColor = vec4(acc, 1.0);
}
)";

constexpr const char* kCinGodRaysFS = R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uDepthTex;
uniform vec4 uGodRaysData[2];
out vec4 fragColor;

void main() {
    vec2 sunUV = uGodRaysData[0].xy;
    float density = clamp(uGodRaysData[0].z, 0.1, 1.25);
    float decay   = clamp(uGodRaysData[0].w, 0.70, 0.99);
    float weight  = uGodRaysData[1].x;
    float exposure = uGodRaysData[1].y * step(0.5, uGodRaysData[1].z);

    vec2 deltaUV = (vUV - sunUV) * (density * 0.125);
    vec2 aspect = vec2(1.7778, 1.0);
    float illumDecay = weight;
    float raySum = 0.0;
    for (int i = 1; i <= 8; ++i) {
        vec2 suv = clamp(vUV - deltaUV * float(i), vec2(0.002), vec2(0.998));
        float skyMask = step(0.9985, texture(uDepthTex, suv).r);
        vec2 sToSun = (suv - sunUV) * aspect;
        float sunCore = exp2(-dot(sToSun, sToSun) * 42.0);
        raySum += skyMask * sunCore * illumDecay;
        illumDecay *= decay;
    }

    vec2 toSun = (vUV - sunUV) * aspect;
    float distAtten = exp2(-dot(toSun, toSun) * 5.5);
    float intensity = clamp(raySum * exposure * distAtten * 1.45, 0.0, 1.15);
    fragColor = vec4(vec3(1.00, 0.80, 0.48) * intensity, 1.0);
}
)";

constexpr const char* kCinSobelFS = R"(
#version 330 core
in vec2 vUV;
uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;
uniform vec4 uSobelData[3];
out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec3 baseCol = texture(uSceneHDR, vUV).rgb;
    float strength = clamp(uSobelData[1].w, 0.0, 1.0);
    vec2 t = uSobelData[0].xy;
    float nearZ = max(uSobelData[2].x, 0.05);
    float farZ  = max(uSobelData[2].y, nearZ + 1.0);

    float d11 = LinearizeDepth(texture(uDepthTex, vUV).r, nearZ, farZ);
    float gxD = 0.0;
    float gyD = 0.0;
    float z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= z; gyD -= z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( 0.0, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gyD -= 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD += z; gyD -= z;

    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, 0.0), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, 0.0), 0.002, 0.998)).r, nearZ, farZ);
    gxD += 2.0 * z;

    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= z; gyD += z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( 0.0, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gyD += 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD += z; gyD += z;

    float gradDepth = sqrt(gxD * gxD + gyD * gyD) / max(d11, 0.35);

    vec3 lumaW = vec3(0.2126, 0.7152, 0.0722);
    float l10 = dot(texture(uSceneHDR, clamp(vUV + vec2( 0.0, -t.y), 0.002, 0.998)).rgb, lumaW);
    float l12 = dot(texture(uSceneHDR, clamp(vUV + vec2( 0.0,  t.y), 0.002, 0.998)).rgb, lumaW);
    float l01 = dot(texture(uSceneHDR, clamp(vUV + vec2(-t.x,  0.0), 0.002, 0.998)).rgb, lumaW);
    float l21 = dot(texture(uSceneHDR, clamp(vUV + vec2( t.x,  0.0), 0.002, 0.998)).rgb, lumaW);
    float gradLuma = abs(l21 - l01) + abs(l12 - l10);

    float depthEdge = smoothstep(uSobelData[0].z, uSobelData[0].z * 2.5, gradDepth);
    float lumaEdge  = smoothstep(uSobelData[0].w, uSobelData[0].w * 2.5, gradLuma) * 0.55;
    float edge = clamp(max(depthEdge, lumaEdge), 0.0, 1.0) * strength;

    fragColor = vec4(mix(baseCol, uSobelData[1].rgb, edge), 1.0);
}
)";

GL::GLuint CompileCinShader(GL::GLenum type, const char* src) noexcept {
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

GL::GLuint LinkCinProgram(const char* fsSrc) noexcept {
    const auto& gl = GL::GetFunctions();
    const GL::GLuint vs = CompileCinShader(GL::GL_VERTEX_SHADER_VAL, kCinFullscreenVS);
    const GL::GLuint fs = CompileCinShader(GL::GL_FRAGMENT_SHADER_VAL, fsSrc);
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

bool CinematicPostPassGX2::Initialize(uint32_t fullWidth, uint32_t fullHeight) {
    const uint32_t w = std::clamp(fullWidth, 64u, 1920u);
    const uint32_t h = std::clamp(fullHeight, 64u, 1080u);
    if (m_initialized && m_width == w && m_height == h) {
        return true;
    }
    Shutdown();

    if (!GL::IsLoaded() && !GL::LoadFunctions()) {
        return false;
    }

    m_width  = w;
    m_height = h;
    const uint32_t rawHalfW = std::max(64u, w / 2u);
    const uint32_t rawHalfH = std::max(64u, h / 2u);
    const uint32_t rawGodW  = std::max(64u, w / 4u);
    const uint32_t rawGodH  = std::max(64u, h / 4u);
    m_halfWidth     = (rawHalfW + 31u) & ~31u;
    m_halfHeight    = (rawHalfH + 31u) & ~31u;
    m_godRaysWidth  = (rawGodW + 31u) & ~31u;
    m_godRaysHeight = (rawGodH + 31u) & ~31u;

    if (!m_halfRT.Initialize(m_halfWidth, m_halfHeight, "Cinematic_Half_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_godRaysRT.Initialize(m_godRaysWidth, m_godRaysHeight, "Cinematic_GodRays_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_pingHDRRT.Initialize(m_width, m_height, "Cinematic_PingHDR_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !m_pongHDRRT.Initialize(m_width, m_height, "Cinematic_PongHDR_RT", RenderTargetFormat::RGBA16_Float, false, false) ||
        !InitShadersAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool CinematicPostPassGX2::InitShadersAndQuad() {
    const auto& gl = GL::GetFunctions();
    if (!gl.GenVertexArrays) return false;

    m_dofProgram     = LinkCinProgram(kCinDoFFS);
    m_mblurProgram   = LinkCinProgram(kCinMBlurFS);
    m_godRaysProgram = LinkCinProgram(kCinGodRaysFS);
    m_sobelProgram   = LinkCinProgram(kCinSobelFS);
    m_atmoFogProgram = LinkCinProgram(kCinAtmoFogFS);
    gl.GenVertexArrays(1, &m_fullscreenVao);
    if (m_fullscreenVao == 0u || m_dofProgram == 0u || m_mblurProgram == 0u ||
        m_godRaysProgram == 0u || m_sobelProgram == 0u || m_atmoFogProgram == 0u) {
        return false;
    }

    m_dofSceneLoc     = gl.GetUniformLocation(m_dofProgram, "uSceneHDR");
    m_dofDepthLoc     = gl.GetUniformLocation(m_dofProgram, "uDepthTex");
    m_dofHalfLoc      = gl.GetUniformLocation(m_dofProgram, "uHalfDofTex");
    m_dofDataLoc      = gl.GetUniformLocation(m_dofProgram, "uDofData");
    m_dofReady        = (m_dofSceneLoc >= 0) && (m_dofDepthLoc >= 0) && (m_dofDataLoc >= 0);

    m_mblurSceneLoc   = gl.GetUniformLocation(m_mblurProgram, "uSceneHDR");
    m_mblurDepthLoc   = gl.GetUniformLocation(m_mblurProgram, "uDepthTex");
    m_mblurDataLoc    = gl.GetUniformLocation(m_mblurProgram, "uMBlurData");
    m_mblurReady      = (m_mblurSceneLoc >= 0) && (m_mblurDepthLoc >= 0) && (m_mblurDataLoc >= 0);

    m_godRaysDepthLoc = gl.GetUniformLocation(m_godRaysProgram, "uDepthTex");
    m_godRaysDataLoc  = gl.GetUniformLocation(m_godRaysProgram, "uGodRaysData");
    m_godRaysReady    = (m_godRaysDepthLoc >= 0) && (m_godRaysDataLoc >= 0);

    m_sobelSceneLoc   = gl.GetUniformLocation(m_sobelProgram, "uSceneHDR");
    m_sobelDepthLoc   = gl.GetUniformLocation(m_sobelProgram, "uDepthTex");
    m_sobelDataLoc    = gl.GetUniformLocation(m_sobelProgram, "uSobelData");
    m_sobelReady      = (m_sobelSceneLoc >= 0) && (m_sobelDepthLoc >= 0) && (m_sobelDataLoc >= 0);

    m_atmoFogSceneLoc = gl.GetUniformLocation(m_atmoFogProgram, "uSceneHDR");
    m_atmoFogDepthLoc = gl.GetUniformLocation(m_atmoFogProgram, "uDepthTex");
    m_atmoFogDataLoc  = gl.GetUniformLocation(m_atmoFogProgram, "uFogData");
    m_atmoFogReady    = (m_atmoFogSceneLoc >= 0) && (m_atmoFogDepthLoc >= 0) && (m_atmoFogDataLoc >= 0);

    return m_dofReady && m_mblurReady && m_godRaysReady && m_sobelReady && m_atmoFogReady;
}

void CinematicPostPassGX2::Shutdown() {
    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (m_fullscreenVao != 0u && gl.DeleteVertexArrays) {
            const GL::GLuint id = m_fullscreenVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_dofProgram != 0u && gl.DeleteProgram)     gl.DeleteProgram(m_dofProgram);
        if (m_mblurProgram != 0u && gl.DeleteProgram)   gl.DeleteProgram(m_mblurProgram);
        if (m_godRaysProgram != 0u && gl.DeleteProgram) gl.DeleteProgram(m_godRaysProgram);
        if (m_sobelProgram != 0u && gl.DeleteProgram)   gl.DeleteProgram(m_sobelProgram);
        if (m_atmoFogProgram != 0u && gl.DeleteProgram) gl.DeleteProgram(m_atmoFogProgram);
    }
    m_fullscreenVao = 0u;
    m_dofProgram = 0u;
    m_mblurProgram = 0u;
    m_godRaysProgram = 0u;
    m_sobelProgram = 0u;
    m_atmoFogProgram = 0u;
    m_dofReady = false;
    m_mblurReady = false;
    m_godRaysReady = false;
    m_sobelReady = false;
    m_atmoFogReady = false;
    m_pongHDRRT.Shutdown();
    m_pingHDRRT.Shutdown();
    m_godRaysRT.Shutdown();
    m_halfRT.Shutdown();
    m_initialized = false;
}

const GX2Texture* CinematicPostPassGX2::Execute(const GX2Texture* sceneHdrTex,
                                                const GX2Texture* depthTex,
                                                const CinematicPostParams& params) {
    if (!m_initialized || !GL::IsLoaded() || !sceneHdrTex || sceneHdrTex->glTextureId == 0u ||
        m_fullscreenVao == 0u) {
        return sceneHdrTex;
    }

    const bool runAtmoFog = params.atmosphericFogEnabled && depthTex && depthTex->glTextureId != 0u && m_atmoFogReady;
    const bool runMBlur   = params.motionBlurEnabled && params.hasPrevViewProj && depthTex && depthTex->glTextureId != 0u && m_mblurReady;
    const bool runDoF     = params.dofEnabled && depthTex && depthTex->glTextureId != 0u && m_dofReady;
    const bool runGodRays = params.godRaysEnabled && depthTex && depthTex->glTextureId != 0u && m_godRaysReady;
    const bool runSobel   = params.sobelOutlineEnabled && depthTex && depthTex->glTextureId != 0u && m_sobelReady;
    if (!runAtmoFog && !runMBlur && !runDoF && !runGodRays && !runSobel) {
        return sceneHdrTex;
    }

    const auto& gl = GL::GetFunctions();
    GL::GLint savedViewport[4]{0, 0, 1280, 720};
    bool hasSavedVP = false;
    if (gl.GetIntegerv) {
        gl.GetIntegerv(GL::GL_VIEWPORT_VAL, savedViewport);
        hasSavedVP = true;
    }

    gl.Disable(GL::GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL::GL_FALSE_VAL);
    gl.Disable(GL::GL_CULL_FACE_VAL);
    gl.Disable(GL::GL_BLEND_VAL);
    gl.Disable(GL::GL_SCISSOR_TEST_VAL);

    const GX2Texture* activeHDR = sceneHdrTex;
    bool nextToPong = false;
    auto pickDestRT = [&]() noexcept -> RenderTargetGX2& {
        RenderTargetGX2& rt = nextToPong ? m_pongHDRRT : m_pingHDRRT;
        nextToPong = !nextToPong;
        return rt;
    };

    const float fullInvW = 1.0f / static_cast<float>(std::max(1u, m_width));
    const float fullInvH = 1.0f / static_cast<float>(std::max(1u, m_height));
    const float safeNear = std::max(0.05f, params.cameraNear);
    const float safeFar  = std::max(safeNear + 1.0f, params.cameraFar);

    // 0. Niebla Atmosférica y de Altura reconstruida desde Depth + Mie solar
    if (runAtmoFog) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            float fogData[44]{};
            std::memcpy(&fogData[0], params.invViewProj.m, 16u * sizeof(float));
            fogData[16] = params.fogCamPos.x;
            fogData[17] = params.fogCamPos.y;
            fogData[18] = params.fogCamPos.z;
            fogData[19] = params.fogDensity;
            fogData[20] = params.fogColor.x;
            fogData[21] = params.fogColor.y;
            fogData[22] = params.fogColor.z;
            fogData[23] = params.fogStartDist;
            fogData[24] = params.fogSunColor.x;
            fogData[25] = params.fogSunColor.y;
            fogData[26] = params.fogSunColor.z;
            fogData[27] = params.fogBaseHeight;
            fogData[28] = params.fogSunDir.x;
            fogData[29] = params.fogSunDir.y;
            fogData[30] = params.fogSunDir.z;
            fogData[31] = params.fogHeightFalloff;
            fogData[32] = params.fogSunScatter;
            fogData[33] = params.fogMaxOpacity;
            fogData[34] = 1.0f; // ndcYSign GL (UV y=1 arriba -> ndc=+1)
            fogData[35] = params.mistBaseHeight;
            fogData[36] = params.aerialExtinction;
            fogData[37] = params.aerialStartDist;
            fogData[38] = params.aerialScaleHeight;
            fogData[39] = params.mistDensity;
            fogData[40] = params.mistFalloff;
            fogData[41] = 0.0f;
            fogData[42] = 0.0f;
            fogData[43] = 0.0f;

            gl.UseProgram(m_atmoFogProgram);
            gl.Uniform4fv(m_atmoFogDataLoc, 11, fogData);
            gl.Uniform1i(m_atmoFogSceneLoc, 0);
            gl.Uniform1i(m_atmoFogDepthLoc, 1);

            gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
            gl.BindVertexArray(m_fullscreenVao);
            gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 1. Camera Motion Blur
    if (runMBlur) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            const Matrix4x4 reproj = params.prevViewProj * params.invViewProj;
            float mbData[24]{};
            std::memcpy(&mbData[0], reproj.m, 16u * sizeof(float));
            mbData[16] = std::clamp(params.motionBlurStrength, 0.0f, 2.0f);
            mbData[17] = 0.014f;
            mbData[18] = fullInvW;
            mbData[19] = fullInvH;
            mbData[20] = 1.0f; // ndcYSign GL (UV y=1 arriba -> ndc=+1)

            gl.UseProgram(m_mblurProgram);
            gl.Uniform4fv(m_mblurDataLoc, 6, mbData);
            gl.Uniform1i(m_mblurSceneLoc, 0);
            gl.Uniform1i(m_mblurDepthLoc, 1);

            gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
            gl.BindVertexArray(m_fullscreenVao);
            gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 2. Depth of Field Half-Res
    if (runDoF) {
        const float halfInvW = 1.0f / static_cast<float>(std::max(1u, m_halfWidth));
        const float halfInvH = 1.0f / static_cast<float>(std::max(1u, m_halfHeight));

        if (m_halfRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            const float dofData0[8] = {
                0.0f,
                std::max(0.25f, params.dofFocusDist),
                std::max(0.25f, params.dofFocusRange),
                std::clamp(params.dofMaxBlur, 0.0f, 4.0f),
                halfInvW * 2.0f,
                halfInvH * 2.0f,
                safeNear,
                safeFar
            };
            gl.UseProgram(m_dofProgram);
            gl.Uniform4fv(m_dofDataLoc, 2, dofData0);
            gl.Uniform1i(m_dofSceneLoc, 0);
            gl.Uniform1i(m_dofDepthLoc, 1);
            if (m_dofHalfLoc >= 0) gl.Uniform1i(m_dofHalfLoc, 2);

            gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE2_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.BindVertexArray(m_fullscreenVao);
            gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
            m_halfRT.FlushForSampling();
        }

        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            const float dofData1[8] = {
                1.0f,
                std::max(0.25f, params.dofFocusDist),
                std::max(0.25f, params.dofFocusRange),
                std::clamp(params.dofMaxBlur, 0.0f, 4.0f),
                fullInvW,
                fullInvH,
                safeNear,
                safeFar
            };
            const GX2Texture* halfTex = m_halfRT.GetColorTexture();
            gl.UseProgram(m_dofProgram);
            gl.Uniform4fv(m_dofDataLoc, 2, dofData1);
            gl.Uniform1i(m_dofSceneLoc, 0);
            gl.Uniform1i(m_dofDepthLoc, 1);
            if (m_dofHalfLoc >= 0) gl.Uniform1i(m_dofHalfLoc, 2);

            gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE2_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, halfTex ? halfTex->glTextureId : activeHDR->glTextureId);
            gl.BindVertexArray(m_fullscreenVao);
            gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    // 3. Screen-Space God Rays (320x192)
    if (runGodRays && m_godRaysRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
        const float grData[8] = {
            params.sunScreenX,
            1.0f - params.sunScreenY, // GL UV tiene y=0 abajo; sunScreenY es top-down
            std::clamp(params.godRaysDensity, 0.1f, 1.25f),
            0.86f,
            0.22f,
            1.0f,
            params.sunInFront ? 1.0f : 0.0f,
            0.0f
        };
        gl.UseProgram(m_godRaysProgram);
        gl.Uniform4fv(m_godRaysDataLoc, 2, grData);
        gl.Uniform1i(m_godRaysDepthLoc, 0);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
        m_godRaysRT.FlushForSampling();
    }

    // 4. Outlines Screen-Space Sobel
    if (runSobel) {
        RenderTargetGX2& dstRT = pickDestRT();
        if (dstRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            const float sobelData[12] = {
                fullInvW,
                fullInvH,
                std::max(0.01f, params.sobelDepthThreshold),
                std::max(0.01f, params.sobelLumaThreshold),
                params.inkR,
                params.inkG,
                params.inkB,
                std::clamp(params.sobelStrength, 0.0f, 1.0f),
                safeNear,
                safeFar,
                0.0f,
                0.0f
            };
            gl.UseProgram(m_sobelProgram);
            gl.Uniform4fv(m_sobelDataLoc, 3, sobelData);
            gl.Uniform1i(m_sobelSceneLoc, 0);
            gl.Uniform1i(m_sobelDepthLoc, 1);

            gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, activeHDR->glTextureId);
            gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
            gl.BindTexture(GL::GL_TEXTURE_2D_VAL, depthTex->glTextureId);
            gl.BindVertexArray(m_fullscreenVao);
            gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
            dstRT.FlushForSampling();
            activeHDR = dstRT.GetColorTexture();
        }
    }

    gl.ActiveTexture(GL::GL_TEXTURE2_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
    gl.DepthMask(GL::GL_TRUE_VAL);
    gl.BindFramebuffer(GL::GL_FRAMEBUFFER_VAL, 0u);
    if (hasSavedVP && savedViewport[2] > 0 && savedViewport[3] > 0) {
        gl.Viewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    }
    return activeHDR;
}

} // namespace Neleo::Graphics
