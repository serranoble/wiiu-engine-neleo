#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include "Core/AssetManager.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Neleo::Graphics {

namespace {

constexpr const char* kFullscreenVS = R"(
#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

constexpr const char* kPostProcessFS = R"(
#version 330 core
in vec2 vUV;

uniform sampler2D uSceneHDR;
uniform sampler2D uBloomTex;
uniform sampler2D uSsaoTex;
uniform sampler2D uGodRaysTex;
uniform vec4 uPostData[4];

out vec4 fragColor;

vec3 ToneMapACES(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 ToneMapReinhard(vec3 x) {
    return x / (x + vec3(1.0));
}

void main() {
    float passMode = uPostData[0].x;
    vec2 texel = uPostData[1].xy;

    if (passMode < 0.5) {
        vec3 hdr;
        if (uPostData[3].y > 0.5) {
            vec2 hTexel = texel * 0.5;
            vec3 c0 = clamp(texture(uSceneHDR, clamp(vUV + vec2(-hTexel.x, -hTexel.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(16.0));
            vec3 c1 = clamp(texture(uSceneHDR, clamp(vUV + vec2( hTexel.x, -hTexel.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(16.0));
            vec3 c2 = clamp(texture(uSceneHDR, clamp(vUV + vec2(-hTexel.x,  hTexel.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(16.0));
            vec3 c3 = clamp(texture(uSceneHDR, clamp(vUV + vec2( hTexel.x,  hTexel.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(16.0));
            vec3 lumaW = vec3(0.2126, 0.7152, 0.0722);
            float w0 = 1.0 / (1.0 + dot(c0, lumaW));
            float w1 = 1.0 / (1.0 + dot(c1, lumaW));
            float w2 = 1.0 / (1.0 + dot(c2, lumaW));
            float w3 = 1.0 / (1.0 + dot(c3, lumaW));
            hdr = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3) / max(w0 + w1 + w2 + w3, 0.0001);
        } else {
            hdr = clamp(texture(uSceneHDR, vUV).rgb, vec3(0.0), vec3(16.0));
        }
        float threshold = uPostData[1].z;
        float lum = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
        float knee = max(threshold * 0.45, 0.001);
        float soft = clamp((lum - threshold + knee) / (2.0 * knee), 0.0, 1.0);
        float contrib = max(lum - threshold, 0.0) + soft * soft * knee;
        float factor = contrib / max(lum, 0.0001);
        fragColor = vec4(clamp(hdr * clamp(factor, 0.0, 4.0), vec3(0.0), vec3(16.0)), 1.0);
        return;
    }

    if (passMode < 2.5) {
        vec2 off = texel * max(uPostData[2].z, 1.0);
        vec3 c0 = clamp(texture(uSceneHDR, vUV).rgb, vec3(0.0), vec3(8.0));
        vec3 c1 = clamp(texture(uSceneHDR, clamp(vUV + vec2(-off.x, -off.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(8.0));
        vec3 c2 = clamp(texture(uSceneHDR, clamp(vUV + vec2( off.x, -off.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(8.0));
        vec3 c3 = clamp(texture(uSceneHDR, clamp(vUV + vec2(-off.x,  off.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(8.0));
        vec3 c4 = clamp(texture(uSceneHDR, clamp(vUV + vec2( off.x,  off.y), 0.002, 0.998)).rgb, vec3(0.0), vec3(8.0));
        vec3 sum = c0 * 0.28 + (c1 + c2 + c3 + c4) * 0.18;
        fragColor = vec4(clamp(sum, vec3(0.0), vec3(8.0)), 1.0);
        return;
    }

    vec3 hdr = texture(uSceneHDR, vUV).rgb;
    vec3 bloom = texture(uBloomTex, vUV).rgb;
    float ssaoStrength = clamp(uPostData[2].w, 0.0, 1.5);
    float ssaoDebug = uPostData[3].x;
    float ao = 1.0;
    if (ssaoStrength > 0.001 || ssaoDebug > 0.5) {
        ao = clamp(texture(uSsaoTex, vUV).r, 0.0, 1.0);
    }
    if (ssaoDebug > 0.5) {
        fragColor = vec4(vec3(ao), 1.0);
        return;
    }
    float aoMod = mix(1.0, ao, clamp(ssaoStrength, 0.0, 1.0));
    float bloomEnabled = uPostData[2].y;
    float bloomIntensity = uPostData[0].w;
    float godRaysStrength = clamp(uPostData[3].z, 0.0, 2.0);
    vec3 godRays = (godRaysStrength > 0.001) ? clamp(texture(uGodRaysTex, vUV).rgb, vec3(0.0), vec3(8.0)) : vec3(0.0);
    vec3 combined = hdr * aoMod + bloom * (bloomIntensity * bloomEnabled) + godRays * godRaysStrength;

    float exposure = max(uPostData[0].z, 0.05);
    vec3 exposed = combined * exposure;

    float toneMode = uPostData[0].y;
    vec3 mapped;
    if (toneMode > 1.5) {
        mapped = ToneMapACES(exposed);
    } else if (toneMode > 0.5) {
        mapped = ToneMapReinhard(exposed);
    } else {
        mapped = clamp(exposed, 0.0, 1.0);
    }

    float vigStrength = uPostData[2].x;
    if (vigStrength > 0.001) {
        vec2 centered = vUV - vec2(0.5);
        float vig = 1.0 - dot(centered, centered) * vigStrength;
        mapped *= clamp(vig, 0.35, 1.0);
    }

    float gammaEnabled = uPostData[1].w;
    if (gammaEnabled > 0.5) {
        vec3 clamped = max(clamp(mapped, 0.0, 1.0), vec3(0.0001));
        mapped = exp2(log2(clamped) * 0.45454545);
    }

    fragColor = vec4(clamp(mapped, 0.0, 1.0), 1.0);
}
)";

constexpr const char* kFxaaLutFS = R"(
#version 330 core
in vec2 vUV;

uniform sampler2D uLdrScene;
uniform sampler2D uColorLUT;
uniform vec4 uFxaaData[2];

out vec4 fragColor;

float Luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 texel = uFxaaData[0].xy;
    vec3 rgbM = texture(uLdrScene, vUV).rgb;
    vec3 color = rgbM;

    if (uFxaaData[0].z > 0.5) {
        vec3 rgbNW = texture(uLdrScene, clamp(vUV + vec2(-texel.x, -texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbNE = texture(uLdrScene, clamp(vUV + vec2( texel.x, -texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbSW = texture(uLdrScene, clamp(vUV + vec2(-texel.x,  texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbSE = texture(uLdrScene, clamp(vUV + vec2( texel.x,  texel.y), vec2(0.0), vec2(1.0))).rgb;

        float lumaM  = Luma(rgbM);
        float lumaNW = Luma(rgbNW);
        float lumaNE = Luma(rgbNE);
        float lumaSW = Luma(rgbSW);
        float lumaSE = Luma(rgbSE);

        float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
        float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
        float lumaRange = lumaMax - lumaMin;

        float edgeMin = uFxaaData[1].x;
        float edgeThr = uFxaaData[1].y;
        if (lumaRange >= max(edgeMin, lumaMax * edgeThr)) {
            vec2 dir;
            dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
            dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

            float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 * (1.0 / 8.0)), 1.0 / 128.0);
            float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
            dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * texel;

            vec3 rgbA = 0.5 * (
                texture(uLdrScene, clamp(vUV + dir * (1.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb +
                texture(uLdrScene, clamp(vUV + dir * (2.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb);
            vec3 rgbB = rgbA * 0.5 + 0.25 * (
                texture(uLdrScene, clamp(vUV + dir * (-0.5), vec2(0.0), vec2(1.0))).rgb +
                texture(uLdrScene, clamp(vUV + dir * ( 0.5), vec2(0.0), vec2(1.0))).rgb);

            float lumaB = Luma(rgbB);
            float subpix = clamp(uFxaaData[1].z, 0.0, 1.0);
            vec3 fxaaColor = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
            color = mix(rgbM, fxaaColor, subpix);
        }
    }

    float lutStrength = clamp(uFxaaData[0].w, 0.0, 1.0);
    if (lutStrength > 0.001) {
        vec3 c = clamp(color, vec3(0.0), vec3(1.0));
        float blueSlice = c.b * 15.0;
        float s0 = floor(blueSlice);
        float s1 = min(s0 + 1.0, 15.0);
        float fracB = blueSlice - s0;
        float uBase = (c.r * 15.0 + 0.5) / 256.0;
        float vCoord = (c.g * 15.0 + 0.5) / 16.0;
        vec3 graded0 = texture(uColorLUT, vec2(uBase + s0 / 16.0, vCoord)).rgb;
        vec3 graded1 = texture(uColorLUT, vec2(uBase + s1 / 16.0, vCoord)).rgb;
        color = mix(color, mix(graded0, graded1, fracB), lutStrength);
    }

    fragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
)";

GL::GLuint CompilePostShader(GL::GLenum type, const char* src) noexcept {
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

GL::GLuint LinkFullscreenProgram(const char* fsSource) noexcept {
    const auto& gl = GL::GetFunctions();
    const GL::GLuint vs = CompilePostShader(GL::GL_VERTEX_SHADER_VAL, kFullscreenVS);
    const GL::GLuint fs = CompilePostShader(GL::GL_FRAGMENT_SHADER_VAL, fsSource);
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

bool PostProcessHDRGX2::InitializeForActiveTier() {
    return ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile(), true);
}

bool PostProcessHDRGX2::ApplyTierBudget(const TierBudgetProfile& profile, bool initializeIfNeeded) {
    const uint32_t targetW = std::clamp(profile.hdrRenderWidth, 64u, 1920u);
    const uint32_t targetH = std::clamp(profile.hdrRenderHeight, 64u, 1080u);
    if (!m_initialized && !initializeIfNeeded) {
        m_width = targetW;
        m_height = targetH;
        return true;
    }
    if (m_initialized && m_width == targetW && m_height == targetH) {
        return true;
    }
    return Initialize(targetW, targetH, m_hdrColorFormat);
}

bool PostProcessHDRGX2::Initialize(uint32_t width, uint32_t height, RenderTargetFormat hdrColorFormat) {
    if (m_initialized && m_width == width && m_height == height && m_hdrColorFormat == hdrColorFormat) {
        return true;
    }
    Shutdown();

    if (width < 64u || height < 64u || width > 1920u || height > 1080u) {
        return false;
    }
    if (!GL::IsLoaded() && !GL::LoadFunctions()) {
        return false;
    }

    m_width = width;
    m_height = height;
    m_hdrColorFormat = hdrColorFormat;

    const uint32_t rawBloomW = (width >= 256u) ? (width / 4u) : 64u;
    const uint32_t rawBloomH = (height >= 256u) ? (height / 4u) : 64u;
    const uint32_t bloomW = (rawBloomW + 31u) & ~31u;
    const uint32_t bloomH = (rawBloomH + 31u) & ~31u;

    if (!m_hdrRT.Initialize(m_width, m_height, "PostFX_HDR_RT", m_hdrColorFormat, true, true) ||
        !m_bloomPingRT.Initialize(bloomW, bloomH, "PostFX_BloomPing_RT", m_hdrColorFormat, false) ||
        !m_bloomPongRT.Initialize(bloomW, bloomH, "PostFX_BloomPong_RT", m_hdrColorFormat, false) ||
        !m_ldrRT.Initialize(m_width, m_height, "PostFX_LDR_RT", RenderTargetFormat::RGBA8_UNorm, false) ||
        !m_ssaoPass.Initialize(m_width, m_height) ||
        !m_cinematicPass.Initialize(m_width, m_height) ||
        !InitColorLUTs() ||
        !InitShaderAndQuad()) {
        Shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

bool PostProcessHDRGX2::InitColorLUTs() {
    static constexpr ColorLUTPreset kPresets[4] = {
        ColorLUTPreset::Neutral,
        ColorLUTPreset::WarmCinematic,
        ColorLUTPreset::CoolNoir,
        ColorLUTPreset::Vivid
    };
    static constexpr const char* kLabels[4] = {
        "PostFX_LUT_Neutral",
        "PostFX_LUT_Warm",
        "PostFX_LUT_Cool",
        "PostFX_LUT_Vivid"
    };
    for (size_t i = 0u; i < m_lutTextures.size(); ++i) {
        if (!TextureLoaderGX2::CreateProceduralColorLUT(m_lutTextures[i], kPresets[i], kLabels[i])) {
            m_lutReady = false;
            return false;
        }
    }
    m_lutReady = true;
    return true;
}

bool PostProcessHDRGX2::InitShaderAndQuad() {
    if (!GL::IsLoaded()) return false;
    const auto& gl = GL::GetFunctions();
    if (!gl.CreateProgram || !gl.GenVertexArrays) return false;

    const GL::GLuint prog = LinkFullscreenProgram(kPostProcessFS);
    if (prog == 0u) return false;

    const GL::GLuint fxaaProg = LinkFullscreenProgram(kFxaaLutFS);
    if (fxaaProg == 0u) {
        gl.DeleteProgram(prog);
        return false;
    }

    GL::GLuint vao = 0u;
    gl.GenVertexArrays(1, &vao);
    if (vao == 0u) {
        gl.DeleteProgram(fxaaProg);
        gl.DeleteProgram(prog);
        return false;
    }

    m_postProgram = prog;
    m_fxaaProgram = fxaaProg;
    m_fullscreenVao = vao;
    m_sceneTexLoc    = gl.GetUniformLocation(prog, "uSceneHDR");
    m_bloomTexLoc    = gl.GetUniformLocation(prog, "uBloomTex");
    m_ssaoTexLoc     = gl.GetUniformLocation(prog, "uSsaoTex");
    m_godRaysTexLoc  = gl.GetUniformLocation(prog, "uGodRaysTex");
    m_postDataLoc    = gl.GetUniformLocation(prog, "uPostData");
    m_fxaaSceneLoc   = gl.GetUniformLocation(fxaaProg, "uLdrScene");
    m_fxaaLutLoc     = gl.GetUniformLocation(fxaaProg, "uColorLUT");
    m_fxaaDataLoc    = gl.GetUniformLocation(fxaaProg, "uFxaaData");
    m_sceneTexSlot   = 0;
    m_bloomTexSlot   = 1;
    m_ssaoTexSlot    = 2;
    m_godRaysTexSlot = 3;
    m_fxaaSceneSlot = 0;
    m_fxaaLutSlot = 1;
    m_hasReflectedSamplers = (m_sceneTexLoc >= 0) && (m_bloomTexLoc >= 0) && (m_postDataLoc >= 0);
    m_fxaaReady = (m_fxaaSceneLoc >= 0) && (m_fxaaLutLoc >= 0) && (m_fxaaDataLoc >= 0);
    return true;
}

void PostProcessHDRGX2::Shutdown() {
    if (GL::IsLoaded()) {
        const auto& gl = GL::GetFunctions();
        if (m_fullscreenVao != 0u && gl.DeleteVertexArrays) {
            const GL::GLuint id = m_fullscreenVao;
            gl.DeleteVertexArrays(1, &id);
        }
        if (m_postProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_postProgram);
        }
        if (m_fxaaProgram != 0u && gl.DeleteProgram) {
            gl.DeleteProgram(m_fxaaProgram);
        }
    }
    for (auto& lut : m_lutTextures) {
        TextureLoaderGX2::DestroyTexture(lut);
    }
    m_lutReady = false;
    m_fxaaReady = false;
    m_postProgram = 0u;
    m_fxaaProgram = 0u;
    m_fullscreenVao = 0u;
    m_sceneTexLoc = -1;
    m_bloomTexLoc = -1;
    m_ssaoTexLoc = -1;
    m_godRaysTexLoc = -1;
    m_postDataLoc = -1;
    m_fxaaSceneLoc = -1;
    m_fxaaLutLoc = -1;
    m_fxaaDataLoc = -1;
    m_fxaaSceneSlot = -1;
    m_fxaaLutSlot = -1;
    m_cinematicPass.Shutdown();
    m_ssaoPass.Shutdown();
    m_ldrRT.Shutdown();
    m_bloomPongRT.Shutdown();
    m_bloomPingRT.Shutdown();
    m_hdrRT.Shutdown();
    m_hasReflectedSamplers = false;
    m_sceneTexSlot = -1;
    m_bloomTexSlot = -1;
    m_ssaoTexSlot = -1;
    m_godRaysTexSlot = -1;
    m_initialized = false;
}

bool PostProcessHDRGX2::BeginHDRScenePass(float clearR, float clearG, float clearB, float clearA) {
    if (!m_initialized) return false;
    return m_hdrRT.BeginPass(clearR, clearG, clearB, clearA, 1.0f);
}

void PostProcessHDRGX2::EndHDRScenePassAndCompose(const PostProcessHDRSettings& settings,
                                                  void* restoreContext,
                                                  void* restoreColor,
                                                  void* restoreDepth,
                                                  uint32_t restoreWidth,
                                                  uint32_t restoreHeight) {
    if (!m_initialized || !GL::IsLoaded() || m_postProgram == 0u || m_fullscreenVao == 0u) return;

    m_hdrRT.FlushForSampling();
    const auto& gl = GL::GetFunctions();

    const float bloomTexelX = 1.0f / static_cast<float>(std::max(1u, m_bloomPingRT.GetWidth()));
    const float bloomTexelY = 1.0f / static_cast<float>(std::max(1u, m_bloomPingRT.GetHeight()));

    float postData[16]{};
    postData[1]  = static_cast<float>(settings.toneMap);
    postData[2]  = settings.exposure;
    postData[3]  = settings.bloomIntensity;
    postData[4]  = bloomTexelX;
    postData[5]  = bloomTexelY;
    postData[6]  = settings.bloomThreshold;
    postData[7]  = settings.gammaEnabled ? 1.0f : 0.0f;
    postData[8]  = settings.vignetteStrength;
    postData[9]  = settings.bloomEnabled ? 1.0f : 0.0f;

    const bool ssaoActive = (settings.ssaoEnabled || settings.ssaoDebugView) &&
                            m_ssaoPass.IsReady() && m_hdrRT.HasSampleableDepth();
    if (ssaoActive) {
        const float aspect = static_cast<float>(std::max(1u, m_width)) / static_cast<float>(std::max(1u, m_height));
        m_ssaoPass.Execute(m_hdrRT.GetDepthTexture(),
                           settings.cameraFovYRad, aspect,
                           settings.cameraNear, settings.cameraFar,
                           settings.ssaoRadius, settings.ssaoIntensity);
    }
    postData[11] = ssaoActive ? settings.ssaoIntensity : 0.0f;
    postData[12] = (ssaoActive && settings.ssaoDebugView) ? 1.0f : 0.0f;
    postData[13] = settings.karisBloom ? 1.0f : 0.0f;

    CinematicPostParams cinParams{};
    cinParams.dofEnabled          = settings.dofEnabled;
    cinParams.dofFocusDist        = settings.dofFocusDist;
    cinParams.dofFocusRange       = settings.dofFocusRange;
    cinParams.dofMaxBlur          = settings.dofMaxBlur;
    cinParams.motionBlurEnabled   = settings.motionBlurEnabled;
    cinParams.motionBlurStrength  = settings.motionBlurStrength;
    cinParams.invViewProj         = settings.invViewProj;
    cinParams.prevViewProj        = settings.prevViewProj;
    cinParams.hasPrevViewProj     = settings.hasPrevViewProj;
    cinParams.godRaysEnabled      = settings.godRaysEnabled;
    cinParams.sunScreenX          = settings.sunScreenX;
    cinParams.sunScreenY          = settings.sunScreenY;
    cinParams.godRaysDensity      = settings.godRaysDensity;
    cinParams.godRaysIntensity    = settings.godRaysIntensity;
    cinParams.sunInFront          = settings.sunInFront;
    cinParams.sobelOutlineEnabled = settings.sobelOutlineEnabled;
    cinParams.sobelStrength       = settings.sobelStrength;
    cinParams.sobelDepthThreshold = settings.sobelDepthThreshold;
    cinParams.cameraNear            = settings.cameraNear;
    cinParams.cameraFar             = settings.cameraFar;
    cinParams.atmosphericFogEnabled = settings.atmosphericFogEnabled;
    cinParams.fogColor              = settings.fogColor;
    cinParams.fogSunColor           = settings.fogSunColor;
    cinParams.fogSunDir             = settings.fogSunDir;
    cinParams.fogCamPos             = settings.fogCamPos;
    cinParams.fogDensity            = settings.fogDensity;
    cinParams.fogStartDist          = settings.fogStartDist;
    cinParams.fogBaseHeight         = settings.fogBaseHeight;
    cinParams.fogHeightFalloff      = settings.fogHeightFalloff;
    cinParams.fogSunScatter         = settings.fogSunScatter;
    cinParams.fogMaxOpacity         = settings.fogMaxOpacity;
    cinParams.aerialExtinction      = settings.aerialExtinction;
    cinParams.aerialStartDist       = settings.aerialStartDist;
    cinParams.aerialScaleHeight     = settings.aerialScaleHeight;
    cinParams.mistDensity           = settings.mistDensity;
    cinParams.mistBaseHeight        = settings.mistBaseHeight;
    cinParams.mistFalloff           = settings.mistFalloff;

    const GX2Texture* activeHdrTex = m_cinematicPass.Execute(
        m_hdrRT.GetColorTexture(),
        m_hdrRT.HasSampleableDepth() ? m_hdrRT.GetDepthTexture() : nullptr,
        cinParams);
    if (!activeHdrTex) {
        activeHdrTex = m_hdrRT.GetColorTexture();
    }
    const bool godRaysActive = settings.godRaysEnabled && m_cinematicPass.IsGodRaysReady() && m_hdrRT.HasSampleableDepth();
    const GX2Texture* godRaysTex = godRaysActive ? m_cinematicPass.GetGodRaysTexture() : activeHdrTex;
    postData[14] = godRaysActive ? settings.godRaysIntensity : 0.0f;

    const GX2Texture* ssaoTex = ssaoActive ? m_ssaoPass.GetAOTexture() : activeHdrTex;

    auto drawFullscreen = [&](const GX2Texture* sceneTex, const GX2Texture* bloomTex, const GX2Texture* aoTex, const GX2Texture* raysTex) noexcept {
        gl.UseProgram(m_postProgram);
        gl.Uniform4fv(m_postDataLoc, 4, postData);
        gl.Uniform1i(m_sceneTexLoc, 0);
        gl.Uniform1i(m_bloomTexLoc, 1);
        if (m_ssaoTexLoc >= 0) gl.Uniform1i(m_ssaoTexLoc, 2);
        if (m_godRaysTexLoc >= 0) gl.Uniform1i(m_godRaysTexLoc, 3);

        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, sceneTex ? sceneTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, bloomTex ? bloomTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE2_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, aoTex ? aoTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE3_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, raysTex ? raysTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);

        gl.Disable(GL::GL_DEPTH_TEST_VAL);
        gl.DepthMask(GL::GL_FALSE_VAL);
        gl.Disable(GL::GL_CULL_FACE_VAL);
        gl.Disable(GL::GL_BLEND_VAL);
        gl.Disable(GL::GL_SCISSOR_TEST_VAL);

        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
    };

    if (settings.bloomEnabled) {
        if (m_bloomPingRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 0.0f;
            drawFullscreen(activeHdrTex, activeHdrTex, ssaoTex, godRaysTex);
            m_bloomPingRT.FlushForSampling();
        }
        if (m_bloomPongRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 1.0f;
            postData[10] = 1.5f;
            drawFullscreen(m_bloomPingRT.GetColorTexture(), m_bloomPingRT.GetColorTexture(), ssaoTex, godRaysTex);
            m_bloomPongRT.FlushForSampling();
        }
        if (m_bloomPingRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
            postData[0] = 1.0f;
            postData[10] = 2.75f;
            drawFullscreen(m_bloomPongRT.GetColorTexture(), m_bloomPongRT.GetColorTexture(), ssaoTex, godRaysTex);
            m_bloomPingRT.FlushForSampling();
        }
    }

    const GX2Texture* bloomTex = settings.bloomEnabled ? m_bloomPingRT.GetColorTexture() : activeHdrTex;
    const bool lutActive = settings.lutEnabled && (settings.lutStrength > 0.001f) && m_lutReady;
    const bool runFxaaOrLut = (settings.fxaaEnabled || lutActive) && m_ldrRT.IsReady() && m_fxaaReady && (m_fxaaProgram != 0u);

    if (runFxaaOrLut && m_ldrRT.BeginPass(0.0f, 0.0f, 0.0f, 1.0f)) {
        postData[0] = 3.0f;
        drawFullscreen(activeHdrTex, bloomTex, ssaoTex, godRaysTex);
        m_ldrRT.FlushForSampling();

        m_hdrRT.EndPass(restoreContext, restoreColor, restoreDepth, restoreWidth, restoreHeight);

        const float fxaaData[8] = {
            1.0f / static_cast<float>(std::max(1u, m_width)),
            1.0f / static_cast<float>(std::max(1u, m_height)),
            settings.fxaaEnabled ? 1.0f : 0.0f,
            lutActive ? std::clamp(settings.lutStrength, 0.0f, 1.0f) : 0.0f,
            0.0312f,
            0.125f,
            0.75f,
            16.0f
        };
        const size_t lutIdx = std::min<size_t>(static_cast<size_t>(settings.lutPreset), m_lutTextures.size() - 1u);
        const GX2Texture* ldrTex = m_ldrRT.GetColorTexture();
        const GX2Texture* lutTex = &m_lutTextures[lutIdx];

        gl.UseProgram(m_fxaaProgram);
        gl.Uniform4fv(m_fxaaDataLoc, 2, fxaaData);
        gl.Uniform1i(m_fxaaSceneLoc, 0);
        gl.Uniform1i(m_fxaaLutLoc, 1);

        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, ldrTex ? ldrTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
        gl.BindTexture(GL::GL_TEXTURE_2D_VAL, lutTex ? lutTex->glTextureId : 0u);
        gl.ActiveTexture(GL::GL_TEXTURE0_VAL);

        gl.Disable(GL::GL_DEPTH_TEST_VAL);
        gl.DepthMask(GL::GL_FALSE_VAL);
        gl.Disable(GL::GL_CULL_FACE_VAL);
        gl.Disable(GL::GL_BLEND_VAL);
        gl.Disable(GL::GL_SCISSOR_TEST_VAL);

        gl.BindVertexArray(m_fullscreenVao);
        gl.DrawArrays(GL::GL_TRIANGLES_VAL, 0, 3);
    } else {
        m_hdrRT.EndPass(restoreContext, restoreColor, restoreDepth, restoreWidth, restoreHeight);
        postData[0] = 3.0f;
        drawFullscreen(activeHdrTex, bloomTex, ssaoTex, godRaysTex);
    }

    gl.ActiveTexture(GL::GL_TEXTURE3_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL::GL_TEXTURE2_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL::GL_TEXTURE1_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL::GL_TEXTURE0_VAL);
    gl.BindTexture(GL::GL_TEXTURE_2D_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.UseProgram(0u);
    gl.DepthMask(GL::GL_TRUE_VAL);
}

} // namespace Neleo::Graphics
