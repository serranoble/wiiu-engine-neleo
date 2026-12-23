#include "Graphics/ForwardRendererGX2.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Graphics/Mesh/MorphTargetMesh.hpp"
#include "Graphics/DecalSystem.hpp"
#include "Graphics/ClusteredLightCuller.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace Neleo {

namespace {

using namespace Graphics::GL;

struct GLRendererState {
    GLuint meshProgram{0u};
    GLuint instProgram{0u};
    GLuint skelProgram{0u};
    GLuint skyProgram{0u};
    GLuint depthProgram{0u};
    GLuint lightmapProgram{0u};
    GLuint atmoSkyProgram{0u};
    GLuint softPartProgram{0u};
    GLuint softPartBatchProgram{0u};
    GLuint morphProgram{0u};
    GLuint decalProgram{0u};
    GLuint clusteredProgram{0u};

    GLuint staticVao{0u};
    GLuint instVao{0u};
    GLuint skinnedVao{0u};
    GLuint skyVao{0u};
    GLuint depthVao{0u};
    GLuint lightmapVao{0u};
    GLuint atmoSkyVao{0u};
    GLuint softPartVao{0u};
    GLuint softPartBatchVao{0u};
    GLuint softPartBatchVbo{0u};
    GLuint morphVao{0u};
    GLuint decalVao{0u};
    GLuint clusteredVao{0u};
    GLuint clusterGridTex{0u};
    GLuint clusterLightTex{0u};
    uint32_t uploadedClusterGen{0u};
    const ClusteredLightCuller* uploadedClusterPtr{nullptr};
    GLuint instanceVbo{0u};
    GLuint whiteFallbackTex{0u};
    GLuint softDepthFbo{0u};
    GLuint softDepthTex{0u};
    uint32_t softDepthW{0u};
    uint32_t softDepthH{0u};
    GX2Texture softDepthWrapper{};

    // Uniform locations: MeshProgram
    GLint mModel{-1}, mViewProj{-1}, mLightVP{-1}, mLightVP1{-1}, mCamPos{-1}, mAlbedoTint{-1};
    GLint mHasDiffuse{-1}, mDiffuseTex{-1}, mHasEnv{-1}, mEnvTex{-1}, mShadowTex{-1}, mBrdfLut{-1};
    GLint mUvTiling{-1}, mAlphaCutout{-1}, mCustomParam{-1}, mShaderTime{-1};
    GLint mMatParams{-1}, mShadowParams{-1}, mCsmParams{-1};
    GLint mRoughness{-1}, mMetallic{-1}, mEmissive{-1}, mShadingMode{-1};
    GLint mDirLightDir{-1}, mDirLightColor{-1};
    GLint mPointCount{-1}, mPointPosRad{-1}, mPointColInt{-1};
    GLint mSpotPosRange{-1}, mSpotDirInner{-1}, mSpotColOuter{-1}, mSpotInt{-1};
    GLint mExtraSpotPosRange{-1}, mExtraSpotDirInner{-1}, mExtraSpotColOuter{-1}, mExtraSpotInt{-1};
    GLint mShData{-1};
    GLint mMaterialDomain{-1}, mAdvPbrParams{-1}, mPomSssParams{-1};
    GLint mAreaLightPosRad{-1}, mAreaLightColInt{-1};
    GLint mLinearHdr{-1}, mGlobalWetness{-1};

    // Uniform locations: InstProgram
    GLint iViewProj{-1}, iLightVP{-1}, iLightVP1{-1}, iCamPos{-1}, iAlbedoTint{-1};
    GLint iHasDiffuse{-1}, iDiffuseTex{-1}, iHasEnv{-1}, iEnvTex{-1}, iShadowTex{-1}, iBrdfLut{-1};
    GLint iUvTiling{-1}, iAlphaCutout{-1}, iCustomParam{-1}, iShaderTime{-1};
    GLint iMatParams{-1}, iShadowParams{-1}, iCsmParams{-1};
    GLint iRoughness{-1}, iMetallic{-1}, iEmissive{-1}, iShadingMode{-1};
    GLint iDirLightDir{-1}, iDirLightColor{-1};
    GLint iPointCount{-1}, iPointPosRad{-1}, iPointColInt{-1};
    GLint iSpotPosRange{-1}, iSpotDirInner{-1}, iSpotColOuter{-1}, iSpotInt{-1};
    GLint iExtraSpotPosRange{-1}, iExtraSpotDirInner{-1}, iExtraSpotColOuter{-1}, iExtraSpotInt{-1};
    GLint iShData{-1};
    GLint iMaterialDomain{-1}, iAdvPbrParams{-1}, iPomSssParams{-1};
    GLint iAreaLightPosRad{-1}, iAreaLightColInt{-1};
    GLint iLinearHdr{-1}, iGlobalWetness{-1};

    // Uniform locations: SkelProgram
    GLint sModel{-1}, sViewProj{-1}, sCamPos{-1}, sBones{-1}, sBoneCount{-1};
    GLint sHasDiffuse{-1}, sDiffuseTex{-1}, sClayMode{-1}, sReflection{-1};
    GLint sDirLightDir{-1}, sDirLightColor{-1};

    // Uniform locations: SkyProgram
    GLint kSkyVP{-1}, kSkyTex{-1}, kIsCubeAtlas{-1};

    // Uniform locations: DepthProgram (misma secuencia uModel/uViewProj que kMeshVS para invariancia Z)
    GLint dModel{-1}, dViewProj{-1};

    // Uniform locations: LightmapProgram
    GLint lmModel{-1}, lmViewProj{-1}, lmCamPos{-1}, lmAlbedoTint{-1};
    GLint lmHasDiffuse{-1}, lmDiffuseTex{-1}, lmHasEnv{-1}, lmEnvTex{-1}, lmBrdfLut{-1}, lmLightmapTex{-1};
    GLint lmUvTiling{-1}, lmAlphaCutout{-1}, lmMatParams{-1}, lmRoughness{-1}, lmMetallic{-1}, lmEmissive{-1};
    GLint lmDirLightDir{-1}, lmDirLightColor{-1};

    // Uniform locations: AtmoSkyProgram
    GLint aSkyVP{-1}, aAtmoData{-1};

    // Uniform locations: SoftParticleProgram
    GLint spMVP{-1}, spTex{-1}, spDepthTex{-1}, spData{-1};

    // Uniform locations: SoftParticleBatchProgram
    GLint spbVsData{-1}, spbPsData{-1}, spbDepthTex{-1};

    // Uniform locations: MorphPBRProgram
    GLint mpVsData{-1}, mpPsData{-1}, mpTex{-1};

    // Uniform locations: DecalProgram
    GLint dcVsData{-1}, dcPsData{-1}, dcTex{-1}, dcDepthTex{-1};

    // Uniform locations: ClusteredProgram
    GLint clVsData{-1}, clPsData{-1}, clTex{-1}, clGridTex{-1}, clLightTex{-1};

    bool inDepthPrePass{false};
    bool supportsAnisotropy{false};
    float hardwareMaxAnisotropy{1.0f};
    uint32_t tierMaxAnisotropy{16u};
};

GLRendererState g_state{};

GLuint CompileShader(GLenum type, const char* source) noexcept {
    const auto& gl = GetFunctions();
    if (!gl.CreateShader || !gl.ShaderSource || !gl.CompileShader || !gl.GetShaderiv) {
        return 0u;
    }
    const GLuint sh = gl.CreateShader(type);
    if (sh == 0u) return 0u;
    gl.ShaderSource(sh, 1, &source, nullptr);
    gl.CompileShader(sh);
    GLint ok = 0;
    gl.GetShaderiv(sh, GL_COMPILE_STATUS_VAL, &ok);
    if (ok == 0) {
        if (gl.DeleteShader) gl.DeleteShader(sh);
        return 0u;
    }
    return sh;
}

GLuint LinkProgram(const char* vsSrc, const char* fsSrc) noexcept {
    const auto& gl = GetFunctions();
    if (!gl.CreateProgram || !gl.AttachShader || !gl.LinkProgram || !gl.GetProgramiv) {
        return 0u;
    }
    const GLuint vs = CompileShader(GL_VERTEX_SHADER_VAL, vsSrc);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER_VAL, fsSrc);
    if (vs == 0u || fs == 0u) {
        if (gl.DeleteShader) {
            if (vs != 0u) gl.DeleteShader(vs);
            if (fs != 0u) gl.DeleteShader(fs);
        }
        return 0u;
    }
    const GLuint prog = gl.CreateProgram();
    if (prog == 0u) {
        if (gl.DeleteShader) { gl.DeleteShader(vs); gl.DeleteShader(fs); }
        return 0u;
    }
    gl.AttachShader(prog, vs);
    gl.AttachShader(prog, fs);
    gl.LinkProgram(prog);

    GLint linked = 0;
    gl.GetProgramiv(prog, GL_LINK_STATUS_VAL, &linked);
    if (gl.DeleteShader) {
        gl.DeleteShader(vs);
        gl.DeleteShader(fs);
    }
    if (linked == 0) {
        if (gl.DeleteProgram) gl.DeleteProgram(prog);
        return 0u;
    }
    return prog;
}

constexpr const char* kMeshVS = R"(
#version 330 core
invariant gl_Position;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat4 uLightVP;
uniform mat4 uLightVP1;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec2 vTexCoord;
out vec4 vColor;
out vec4 vLightSpacePos;
out vec4 vLightSpacePos1;
out vec3 vLocalPos;

void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    mat3 m3 = mat3(uModel);
    float det = determinant(m3);
    mat3 nMat = (abs(det) > 1e-6) ? transpose(inverse(m3)) : m3;
    vec3 nWorld = nMat * aNormal;
    vWorldPos = worldPos.xyz;
    vWorldNormal = (length(nWorld) > 1e-5) ? normalize(nWorld) : vec3(0.0, 1.0, 0.0);
    vTexCoord = aTexCoord;
    vColor = aColor;
    vLightSpacePos = uLightVP * worldPos;
    vLightSpacePos1 = uLightVP1 * worldPos;
    vLocalPos = aPos;
    gl_Position = uViewProj * worldPos;
}
)";

constexpr const char* kInstVS = R"(
#version 330 core
invariant gl_Position;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec4 aInstCol0;
layout(location = 5) in vec4 aInstCol1;
layout(location = 6) in vec4 aInstCol2;
layout(location = 7) in vec4 aInstCol3;

uniform mat4 uViewProj;
uniform mat4 uLightVP;
uniform mat4 uLightVP1;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec2 vTexCoord;
out vec4 vColor;
out vec4 vLightSpacePos;
out vec4 vLightSpacePos1;
out vec3 vLocalPos;

void main() {
    mat4 instModel = mat4(aInstCol0, aInstCol1, aInstCol2, aInstCol3);
    vec4 worldPos = instModel * vec4(aPos, 1.0);
    mat3 m3 = mat3(instModel);
    float det = determinant(m3);
    mat3 nMat = (abs(det) > 1e-6) ? transpose(inverse(m3)) : m3;
    vec3 nWorld = nMat * aNormal;
    vWorldPos = worldPos.xyz;
    vWorldNormal = (length(nWorld) > 1e-5) ? normalize(nWorld) : vec3(0.0, 1.0, 0.0);
    vTexCoord = aTexCoord;
    vColor = aColor;
    vLightSpacePos = uLightVP * worldPos;
    vLightSpacePos1 = uLightVP1 * worldPos;
    vLocalPos = aPos;
    gl_Position = uViewProj * worldPos;
}
)";

constexpr const char* kMeshFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vTexCoord;
in vec4 vColor;
in vec4 vLightSpacePos;
in vec4 vLightSpacePos1;
in vec3 vLocalPos;

uniform vec3 uCamPos;
uniform vec4 uAlbedoTint;
uniform int uHasDiffuseTex;
uniform sampler2D uDiffuseTex;
uniform int uHasEnvTex;
uniform sampler2D uEnvTex;
uniform sampler2D uShadowMap;
uniform sampler2D uBrdfLUT;
uniform float uUvTiling;
uniform float uAlphaCutout;
uniform float uCustomParam;
uniform float uShaderTime;
uniform vec4 uMatParams;    // x=refl/alphaCutout/toon, y=norm/fog/outline, z=bump/fogDensity, w=ambient/alpha
uniform vec4 uShadowParams; // x=mode(0..6), y=depthBias, z=texelSize, w=minLit
uniform vec4 uCsmParams;    // x=csmEnabled, y=splitDistSq, z=texelSizeX, w=texelSizeY
uniform float uRoughness;
uniform float uMetallic;
uniform vec4 uEmissive;
uniform int uShadingMode;

uniform vec4 uDirLightDir;
uniform vec4 uDirLightColor;
uniform int uPointLightCount;
uniform vec4 uPointLightPosRadius[8];
uniform vec4 uPointLightColorIntensity[8];
uniform vec4 uSpotPosRange;
uniform vec4 uSpotDirInner;
uniform vec4 uSpotColorOuter;
uniform float uSpotIntensity;
uniform vec4 uExtraSpotPosRange[2];
uniform vec4 uExtraSpotDirInner[2];
uniform vec4 uExtraSpotColorOuter[2];
uniform vec2 uExtraSpotIntensity;
uniform vec4 uShData[7];
uniform int uMaterialDomain;
uniform vec4 uAdvPbrParams;
uniform vec4 uPomSssParams;
uniform vec4 uAreaLightPosRad;
uniform vec4 uAreaLightColInt;
uniform float uLinearHdr;
uniform float uGlobalWetness;

out vec4 FragColor;

const float PI = 3.14159265359;

vec3 EvalSHIrradianceL2(vec3 N) {
    vec4 n1 = vec4(N, 1.0);
    vec4 vB = N.xyzz * N.yzzx;
    vec3 x1 = vec3(
        dot(uShData[0], n1),
        dot(uShData[1], n1),
        dot(uShData[2], n1)
    );
    vec3 x2 = vec3(
        dot(uShData[3], vB),
        dot(uShData[4], vB),
        dot(uShData[5], vB)
    );
    float vC = N.x * N.x - N.y * N.y;
    return max(x1 + x2 + uShData[6].rgb * vC, vec3(0.0));
}

float Hash31(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

float Noise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);

    float n000 = Hash31(i + vec3(0.0, 0.0, 0.0));
    float n100 = Hash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = Hash31(i + vec3(0.0, 1.0, 0.0));
    float n110 = Hash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = Hash31(i + vec3(0.0, 0.0, 1.0));
    float n101 = Hash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = Hash31(i + vec3(0.0, 1.0, 1.0));
    float n111 = Hash31(i + vec3(1.0, 1.0, 1.0));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

float Fbm3D(vec3 p) {
    float v = 0.54 * Noise3D(p);
    v += 0.30 * Noise3D(p * 2.03 + vec3(1.7, 9.2, 4.1));
    v += 0.16 * Noise3D(p * 4.07 + vec3(8.3, 2.8, 6.5));
    return v;
}

vec3 SampleSkyAtlas(vec3 d) {
    vec3 ad = abs(d);
    float face = 0.0;
    float u = 0.5;
    float v = 0.5;
    if (ad.x >= ad.y && ad.x >= ad.z) {
        float invM = 1.0 / max(ad.x, 0.00001);
        if (d.x >= 0.0) { face = 0.0; u = -d.z * invM; v = -d.y * invM; }
        else            { face = 1.0; u =  d.z * invM; v = -d.y * invM; }
    } else if (ad.y >= ad.x && ad.y >= ad.z) {
        float invM = 1.0 / max(ad.y, 0.00001);
        if (d.y >= 0.0) { face = 2.0; u =  d.x * invM; v =  d.z * invM; }
        else            { face = 3.0; u =  d.x * invM; v = -d.z * invM; }
    } else {
        float invM = 1.0 / max(ad.z, 0.00001);
        if (d.z >= 0.0) { face = 4.0; u =  d.x * invM; v = -d.y * invM; }
        else            { face = 5.0; u = -d.x * invM; v = -d.y * invM; }
    }
    u = clamp(u * 0.5 + 0.5, 0.004, 0.996);
    v = clamp(v * 0.5 + 0.5, 0.004, 0.996);
    float col = mod(face, 3.0);
    float row = floor(face / 3.0);
    return texture(uEnvTex, vec2((col + u) / 3.0, (row + v) / 2.0)).rgb;
}

float ComputeDirectionalShadow(vec4 lightSpacePos0, vec4 lightSpacePos1, vec3 N, vec3 L, out float outCascadeIdx) {
    outCascadeIdx = 0.0;
    float shadowMode = uShadowParams.x;
    if (shadowMode < 0.5) return 1.0;

    float csmEnabled = uCsmParams.x;
    vec4 activeLSP = lightSpacePos0;
    if (csmEnabled > 0.5) {
        vec3 camDiff = uCamPos - vWorldPos;
        if (dot(camDiff, camDiff) > uCsmParams.y) {
            activeLSP = lightSpacePos1;
            outCascadeIdx = 1.0;
        }
    }

    vec3 projCoords = activeLSP.xyz / max(activeLSP.w, 0.0001);
    vec2 localUV = projCoords.xy * 0.5 + 0.5;
    float currentDepth = projCoords.z * 0.5 + 0.5;

    if (localUV.x <= 0.002 || localUV.x >= 0.998 ||
        localUV.y <= 0.002 || localUV.y >= 0.998 ||
        currentDepth >= 1.0 || currentDepth <= 0.0) {
        return 1.0;
    }

    vec2 shadowUV = localUV;
    float uvMinX = 0.001;
    float uvMaxX = 0.999;
    vec2 texelStep = vec2(max(uShadowParams.z, 1.0 / 2048.0));
    if (csmEnabled > 0.5) {
        uvMinX = outCascadeIdx * 0.5 + 0.001;
        uvMaxX = outCascadeIdx * 0.5 + 0.499;
        shadowUV.x = clamp(outCascadeIdx * 0.5 + localUV.x * 0.5, uvMinX, uvMaxX);
        texelStep = max(uCsmParams.zw, vec2(1.0 / 2048.0));
    }

    float baseBias = uShadowParams.y;
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    float bias = (baseBias > 0.00001) ? max(baseBias * (1.0 - NdotL) * 2.5, baseBias) : 0.0;
    if (outCascadeIdx > 0.5) {
        bias *= 1.35;
    }
    float minLit = uShadowParams.w;
    float cmpZ = currentDepth - bias;

    float lit = 1.0;
    if (shadowMode < 1.5) {
        float closestDepth = texture(uShadowMap, shadowUV).r;
        lit = (cmpZ <= closestDepth) ? 1.0 : 0.0;
    } else if (shadowMode < 2.5) {
        float sum = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                vec2 uv = shadowUV + vec2(float(x), float(y)) * texelStep;
                uv.x = clamp(uv.x, uvMinX, uvMaxX);
                float d = texture(uShadowMap, uv).r;
                sum += (cmpZ <= d) ? 1.0 : 0.0;
            }
        }
        lit = sum / 9.0;
    } else if (shadowMode < 4.5) {
        float sum = 0.0;
        for (int y = -2; y <= 2; ++y) {
            for (int x = -2; x <= 2; ++x) {
                vec2 uv = shadowUV + vec2(float(x), float(y)) * texelStep;
                uv.x = clamp(uv.x, uvMinX, uvMaxX);
                float d = texture(uShadowMap, uv).r;
                sum += (cmpZ <= d) ? 1.0 : 0.0;
            }
        }
        lit = sum / 25.0;
    } else {
        float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        float angle = ign * 6.2831853;
        float ca = cos(angle);
        float sa = sin(angle);
        vec2 rad = texelStep * 2.25;
        vec2 r0 = vec2(ca, sa) * rad;
        vec2 r1 = vec2(-sa, ca) * rad;
        const vec2 kPoisson[8] = vec2[8](
            vec2(-0.613,  0.627), vec2(-0.170,  0.922),
            vec2( 0.340,  0.665), vec2( 0.892,  0.278),
            vec2(-0.822, -0.341), vec2(-0.295, -0.608),
            vec2( 0.214, -0.848), vec2( 0.681, -0.354)
        );
        float sum = 0.0;
        for (int i = 0; i < 8; ++i) {
            vec2 p = kPoisson[i];
            vec2 uv = shadowUV + r0 * p.x + r1 * p.y;
            uv.x = clamp(uv.x, uvMinX, uvMaxX);
            sum += (cmpZ <= texture(uShadowMap, uv).r) ? 1.0 : 0.0;
        }
        lit = sum * 0.125;
    }
    return mix(minLit, 1.0, lit);
}

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySmith(float NdotV, float NdotL, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    float ggxV = NdotV / (NdotV * (1.0 - k) + k);
    float ggxL = NdotL / (NdotL * (1.0 - k) + k);
    return ggxV * ggxL;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    float f = clamp(1.0 - cosTheta, 0.0, 1.0);
    float f2 = f * f;
    return F0 + (vec3(1.0) - F0) * (f2 * f2 * f);
}

vec3 ToneMapACES(vec3 x) {
    vec3 a = x * (2.51 * x + vec3(0.03));
    vec3 b = x * (2.43 * x + vec3(0.59)) + vec3(0.14);
    return clamp(a / max(b, vec3(0.0001)), 0.0, 1.0);
}

vec3 EvalPBRLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 F0, float roughness, float metallic) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 halfVec = V + L;
    float hLen = length(halfVec);
    vec3 H = (hLen > 1e-5) ? (halfVec / hLen) : N;
    float NdotV = max(dot(N, V), 0.001);
    float D = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

vec3 EvalClearcoatLightGL(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, vec3 F0,
                          float roughness, float metallic, float ccInt, float ccRough) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotV = max(dot(N, V), 0.001);
    float HdotV = max(dot(H, V), 0.0);
    float D = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    vec3 F = FresnelSchlick(HdotV, F0);
    vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 baseLayer = (kD * albedo / PI + spec) * NdotL;

    float Dcc = DistributionGGX(N, H, ccRough);
    float Fc = FresnelSchlick(HdotV, vec3(0.04)).r * ccInt;
    float specCC = (Dcc * 0.25) * Fc * NdotL;
    return (baseLayer * (1.0 - Fc) + vec3(specCC)) * radiance;
}

vec3 EvalClothSSSLightGL(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedoLin, vec3 F0,
                         float roughness, float metallic, float sheenInt, float sssInt, vec3 sssTint) {
    float rawNdotL = dot(N, L);
    float NdotL = max(rawNdotL, 0.0);
    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotH = max(dot(N, H), 0.0);
    float D = DistributionGGX(N, H, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 diff = (albedoLin * ((1.0 - metallic) / PI)) * (vec3(1.0) - F) * NdotL;
    vec3 spec = F * (D * 0.25 * NdotL);

    float sin2 = max(1.0 - NdotH * NdotH, 0.001);
    float sheenD = sin2 * sin2 * (0.45 * sheenInt) * NdotL;
    vec3 sheenTint = mix(vec3(0.85, 0.88, 0.96), albedoLin, 0.35);

    float wrap = 0.45 * sssInt;
    float wrapNdotL = clamp((rawNdotL + wrap) / ((1.0 + wrap) * (1.0 + wrap)), 0.0, 1.0);
    vec3 backH = L + N * 0.45;
    backH = backH * inversesqrt(max(dot(backH, backH), 1e-6));
    float backDot = clamp(dot(V, -backH), 0.0, 1.0);
    float backTrans = (backDot * backDot * backDot) * (0.55 * sssInt);
    vec3 sssContrib = albedoLin * sssTint * (wrapNdotL * 0.38 * sssInt + backTrans);
    return (diff + sssContrib + spec + sheenTint * sheenD) * radiance;
}

void main() {
    vec2 uv = vTexCoord * max(uUvTiling, 0.001);
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 Ldir = normalize(uDirLightDir.xyz);

    // Modo 9: Partículas Billboard Suaves (uCustomParam >= 0.5) o Toon / Cel Shading NPR con Outline
    if (uShadingMode >= 9) {
        if (uCustomParam >= 0.5) {
            vec2 c = vTexCoord * 2.0 - vec2(1.0);
            float r2 = dot(c, c);
            if (r2 > 1.0) discard;
            float mask = pow(clamp(1.0 - r2, 0.0, 1.0), 1.8);
            vec3 pCol = uAlbedoTint.rgb * (0.75 + 0.85 * mask);
            FragColor = vec4(clamp(pCol, 0.0, 1.0), clamp(mask * uMatParams.w, 0.0, 1.0));
            return;
        }
        float NdotV9 = clamp(dot(N, V), 0.0, 1.0);
        if (uMatParams.y > 0.5 && NdotV9 < 0.24) {
            FragColor = vec4(0.04, 0.05, 0.08, 1.0);
            return;
        }
        float NdotL9 = max(dot(N, Ldir), 0.0);
        float toonDiff = (floor(NdotL9 * 4.0) + 0.35) / 4.0;
        vec3 H9 = normalize(V + Ldir);
        float toonSpec = step(0.92, max(dot(N, H9), 0.0)) * 0.65;
        float rim = smoothstep(0.62, 0.92, 1.0 - NdotV9) * 0.32;
        vec3 vertRgb9 = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(1.0);
        vec3 col9 = (vertRgb9 * uAlbedoTint.rgb) * (0.24 + toonDiff * 0.92) * uDirLightColor.rgb + vec3(toonSpec + rim);
        FragColor = vec4(clamp(col9, 0.0, 1.0), 1.0);
        return;
    }

    // Modo 8: Terreno Heightmap Splatting (sub=0), Mármol 3D (sub=1), Madera 3D (sub=2)
    if (uShadingMode == 8) {
        float subMode = uCustomParam;
        vec3 albedo8 = vec3(0.5);
        if (subMode < 0.5) {
            float h = clamp(vColor.r + (Noise3D(vWorldPos * 0.45) - 0.5) * 0.08, 0.0, 1.0);
            float slope = clamp(vColor.g, 0.0, 1.0);
            float detail = 0.86 + 0.28 * Noise3D(vWorldPos * 1.65);

            vec3 sandCol  = vec3(0.56, 0.46, 0.32) * detail;
            vec3 grassCol = vec3(0.20, 0.48, 0.19) * detail;
            vec3 rockCol  = vec3(0.42, 0.40, 0.39) * detail;
            vec3 snowCol  = vec3(0.92, 0.95, 0.99);

            vec3 ground = mix(sandCol, grassCol, smoothstep(0.08, 0.24, h));
            ground = mix(ground, rockCol, smoothstep(0.18, 0.42, slope));
            ground = mix(ground, snowCol, smoothstep(0.62, 0.80, h) * (1.0 - smoothstep(0.32, 0.58, slope)));
            albedo8 = ground;
        } else if (subMode < 1.5) {
            vec3 p3 = vLocalPos * 2.4;
            float turb = Fbm3D(p3);
            float vein = 0.5 + 0.5 * sin(p3.x * 3.8 + p3.y * 1.4 + turb * 6.2);
            vein = pow(clamp(vein, 0.0, 1.0), 0.55);
            albedo8 = mix(vec3(0.16, 0.20, 0.26), vec3(0.95, 0.94, 0.90), vein);
        } else {
            vec3 p3 = vLocalPos * 2.2;
            float turb = Fbm3D(p3 * 1.35);
            float ringDist = length(p3.xz * vec2(1.0, 1.3)) * 4.2 + turb * 0.95;
            float ring = 0.5 + 0.5 * sin(ringDist * 6.283185);
            albedo8 = mix(vec3(0.30, 0.16, 0.07), vec3(0.68, 0.44, 0.22), smoothstep(0.15, 0.85, ring));
        }

        float NdotV8 = clamp(dot(N, V), 0.0, 1.0);
        bool toonOn = (uMatParams.x > 0.5);
        if (toonOn && uMatParams.y > 0.5 && subMode >= 0.5 && NdotV8 < 0.22) {
            FragColor = vec4(0.04, 0.05, 0.08, 1.0);
            return;
        }

        float NdotL8 = max(dot(N, Ldir), 0.0);
        float diff8 = toonOn ? ((floor(NdotL8 * 4.0) + 0.35) / 4.0) : NdotL8;
        vec3 H8 = normalize(V + Ldir);
        float spec8 = toonOn ? (step(0.92, max(dot(N, H8), 0.0)) * 0.45)
                             : (pow(max(dot(N, H8), 0.0), 36.0) * 0.28);
        vec3 hemi8 = mix(vec3(0.12, 0.14, 0.18), vec3(0.30, 0.38, 0.50), N.y * 0.5 + 0.5);
        vec3 col8 = albedo8 * (hemi8 + uDirLightColor.rgb * (diff8 * 1.10)) + uDirLightColor.rgb * spec8;

        int ptCount8 = clamp(uPointLightCount, 0, 8);
        for (int i = 0; i < ptCount8; ++i) {
            vec3 toL = uPointLightPosRadius[i].xyz - vWorldPos;
            float d = length(toL);
            float rad = max(uPointLightPosRadius[i].w, 0.1);
            if (d < rad) {
                vec3 Lp = toL / max(d, 0.0001);
                float ff = clamp(1.0 - d / rad, 0.0, 1.0);
                float att = (ff * ff) / (1.0 + 0.20 * d * d);
                float ndl = max(dot(N, Lp), 0.0);
                col8 += albedo8 * uPointLightColorIntensity[i].rgb *
                        (uPointLightColorIntensity[i].w * att * (toonOn ? (floor(ndl * 3.0 + 0.5) / 3.0) : ndl));
            }
        }
        FragColor = vec4(clamp(col8, 0.0, 1.0), 1.0);
        return;
    }

    // Modo 7: Escena HDR Lineal (Emisivos > 1.0, Alpha-Cutout, Vitrales y Niebla)
    if (uShadingMode == 7) {
        vec4 texCol = (uHasDiffuseTex != 0) ? texture(uDiffuseTex, uv) : vec4(0.0);
        if (uMatParams.x > 0.5 && texCol.a < 0.5) {
            discard;
        }
        vec3 vertRgb7 = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(1.0);
        vec3 baseCol = (uHasDiffuseTex != 0) ? (texCol.rgb * uAlbedoTint.rgb) : (vertRgb7 * uAlbedoTint.rgb);
        vec3 albedoLin = pow(clamp(baseCol, 0.0, 1.0), vec3(2.2));

        vec3 hdrCol;
        if (uCustomParam > 0.05) {
            float core = 0.65 + 0.35 * clamp(abs(dot(N, V)), 0.0, 1.0);
            hdrCol = albedoLin * (uCustomParam * core);
        } else {
            float NdotL = max(dot(N, Ldir), 0.0);
            vec3 H7 = normalize(V + Ldir);
            float r7 = clamp(uRoughness, 0.08, 1.0);
            float specPow = mix(96.0, 12.0, r7);
            float spec = pow(max(dot(N, H7), 0.0), specPow) * (1.0 - r7 * 0.7);
            vec3 hemi = mix(vec3(0.03, 0.04, 0.07), vec3(0.10, 0.13, 0.20), N.y * 0.5 + 0.5);
            hdrCol = albedoLin * (hemi + uDirLightColor.rgb * (NdotL * 1.15)) + uDirLightColor.rgb * (spec * 0.55);

            int ptCount7 = clamp(uPointLightCount, 0, 8);
            for (int i = 0; i < ptCount7; ++i) {
                vec3 toL = uPointLightPosRadius[i].xyz - vWorldPos;
                float d = length(toL);
                float rad = max(uPointLightPosRadius[i].w, 0.1);
                if (d < rad) {
                    vec3 Lp = toL / max(d, 0.0001);
                    float ff = clamp(1.0 - d / rad, 0.0, 1.0);
                    float att = (ff * ff) / (1.0 + 0.22 * d * d);
                    float ndl = max(dot(N, Lp), 0.0);
                    hdrCol += albedoLin * uPointLightColorIntensity[i].rgb * (uPointLightColorIntensity[i].w * att * ndl);
                }
            }
        }

        float fogMode = uMatParams.y;
        if (fogMode > 0.5) {
            float dist = length(uCamPos - vWorldPos);
            float density = max(uMatParams.z, 0.001);
            float fogFactor = 1.0;
            if (fogMode < 1.5) {
                fogFactor = clamp((38.0 - dist) / (38.0 - 6.0), 0.0, 1.0);
            } else if (fogMode < 2.5) {
                fogFactor = exp(-dist * density);
            } else {
                float f = dist * density;
                fogFactor = exp(-(f * f));
            }
            hdrCol = mix(vec3(0.035, 0.055, 0.095), hdrCol, clamp(fogFactor, 0.0, 1.0));
        }

        float alphaOut = clamp(uMatParams.w, 0.05, 1.0);
        FragColor = vec4(max(hdrCol, vec3(0.0)), alphaOut);
        return;
    }

    // Modo 6: Skybox CubeMap Atlas 3x2
    if (uShadingMode == 6) {
        vec3 skyCol = (uHasEnvTex != 0) ? SampleSkyAtlas(normalize(vLocalPos)) : vec3(0.45, 0.68, 0.90);
        FragColor = vec4(skyCol, 1.0);
        return;
    }

    // Modo 5: Agua Física Realista con Ondas + Reflexión Planar RTT + Refracción + Fresnel
    if (uShadingMode == 5) {
        float t = uShaderTime;
        float amp = max(uCustomParam, 0.05);
        vec2 p = vWorldPos.xz;
        float distCam = length(uCamPos - vWorldPos);
        float detailFade = clamp(1.0 - distCam / 60.0, 0.12, 1.0);

        float w1 = p.x * 0.48 + p.y * 0.28 + t * 1.45;
        float w2 = p.x * -0.36 + p.y * 0.62 + t * 1.15;
        float w3 = p.x * 0.85 - p.y * 0.72 + t * 1.95;

        float dhdx = (cos(w1) * 0.48 * 0.055 + cos(w2) * -0.36 * 0.048 + cos(w3) * 0.85 * 0.026) * amp;
        float dhdz = (cos(w1) * 0.28 * 0.055 + cos(w2) *  0.62 * 0.048 + cos(w3) * -0.72 * 0.026) * amp;
        float crest = sin(w1) * 0.45 + sin(w2) * 0.35 + sin(w3) * 0.20;

        float r1 = p.x * 2.35 + p.y * 1.75 + t * 2.90;
        float r2 = p.x * -2.85 + p.y * 2.40 - t * 2.45;
        float r3 = p.x * 4.60 - p.y * 3.85 + t * 3.70;
        float r4 = p.x * -5.10 - p.y * 4.30 - t * 3.25;

        float ripScale = amp * detailFade;
        dhdx += (cos(r1) * 2.35 * 0.015 + cos(r2) * -2.85 * 0.013 + cos(r3) * 4.60 * 0.007 + cos(r4) * -5.10 * 0.006) * ripScale;
        dhdz += (cos(r1) * 1.75 * 0.015 + cos(r2) *  2.40 * 0.013 + cos(r3) * -3.85 * 0.007 + cos(r4) * -4.30 * 0.006) * ripScale;

        vec3 Nw = normalize(vec3(-dhdx, 1.0, -dhdz));
        float NdotV = clamp(dot(Nw, V), 0.0, 1.0);

        vec3 R = reflect(-V, Nw);
        vec3 skyRefl = (uHasEnvTex != 0) ? SampleSkyAtlas(vec3(R.x, max(R.y, 0.01), R.z)) : vec3(0.46, 0.68, 0.88);
        vec3 reflCol = skyRefl;
        if (uMatParams.x > 0.5 && uHasDiffuseTex != 0) {
            vec2 reflNDC = vLightSpacePos.xy / max(vLightSpacePos.w, 0.0001);
            vec2 baseReflUV = reflNDC * 0.5 + 0.5;
            vec2 distUV = baseReflUV + Nw.xz * (0.068 * detailFade);
            vec2 clampedUV = clamp(distUV, 0.004, 0.996);
            vec3 planarCol = texture(uDiffuseTex, clampedUV).rgb;
            vec2 edgeDist = min(clampedUV, 1.0 - clampedUV);
            float edgeMask = smoothstep(0.004, 0.055, min(edgeDist.x, edgeDist.y));
            reflCol = mix(skyRefl, planarCol, edgeMask);
        }

        vec3 refrDir = refract(-V, Nw, 0.75);
        float radialDist = length(p - vec2(1.0, -1.8));
        float waterDepth = clamp(1.35 + radialDist * 0.14, 1.35, 5.20);
        float tBed = waterDepth / max(-refrDir.y, 0.18);
        vec2 bedXZ = p + refrDir.xz * tBed;

        float sandWave = 0.5 + 0.5 * sin(bedXZ.x * 0.9 + sin(bedXZ.y * 0.55) * 1.4);
        vec3 seabedCol = mix(vec3(0.42, 0.39, 0.30), vec3(0.62, 0.56, 0.42), sandWave);
        float cA = sin(bedXZ.x * 2.1 + bedXZ.y * 1.6 + t * 1.8) * cos(bedXZ.x * 1.5 - bedXZ.y * 2.3 - t * 1.4);
        float cB = sin(bedXZ.x * 3.1 - bedXZ.y * 2.4 - t * 2.2) * cos(bedXZ.x * 2.2 + bedXZ.y * 3.0 + t * 1.7);
        float caustics = pow(clamp(0.5 + 0.5 * (cA + cB), 0.0, 1.0), 4.0) * exp(-waterDepth * 0.32) * detailFade;
        seabedCol += uDirLightColor.rgb * (caustics * 0.72);

        vec3 transmittance = exp(-tBed * vec3(0.44, 0.14, 0.065));
        vec3 underwaterCol = mix(vec3(0.012, 0.075, 0.145), seabedCol, transmittance);

        float fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);
        vec3 col = mix(underwaterCol, reflCol, clamp(fresnel, 0.0, 1.0));

        float sss = pow(clamp(dot(V, -Ldir + Nw * 0.55), 0.0, 1.0), 3.0) * clamp(crest * 0.5 + 0.5, 0.0, 1.0);
        col += vec3(0.03, 0.34, 0.38) * (sss * 0.42 * detailFade);

        vec3 H = normalize(V + Ldir);
        float NdotH = max(dot(Nw, H), 0.0);
        float glitter = pow(NdotH, 384.0) * 3.4 * detailFade + pow(NdotH, 56.0) * 0.14;
        col += uDirLightColor.rgb * glitter;

        float horizonFade = smoothstep(32.0, 66.0, distCam);
        vec3 horizonSky = (uHasEnvTex != 0) ? SampleSkyAtlas(normalize(vec3(-V.x, max(-V.y, 0.015), -V.z)))
                                            : vec3(0.55, 0.72, 0.88);
        col = mix(col, horizonSky, horizonFade);
        FragColor = vec4((uLinearHdr > 0.5) ? max(col, vec3(0.0)) : clamp(col, 0.0, 1.0), 1.0);
        return;
    }

    // Modo 4: Vidrio / Cristal Refractivo + Reflexión Fresnel
    if (uShadingMode == 4) {
        float ior = max(uCustomParam, 1.01);
        float ratio = 1.0 / ior;
        vec3 R = reflect(-V, N);
        vec3 T = refract(-V, N, ratio);
        if (dot(T, T) < 0.0001) T = R;
        float f0Scalar = (ior - 1.0) / (ior + 1.0);
        f0Scalar *= f0Scalar;
        float NdotV = clamp(dot(N, V), 0.0, 1.0);
        float fresnel = f0Scalar + (1.0 - f0Scalar) * pow(1.0 - NdotV, 5.0);
        vec3 reflCol = (uHasEnvTex != 0) ? SampleSkyAtlas(R) : vec3(0.55, 0.72, 0.90);
        vec3 refrCol = ((uHasEnvTex != 0) ? SampleSkyAtlas(T) : vec3(0.35, 0.55, 0.75)) * uAlbedoTint.rgb;
        vec3 col = mix(refrCol, reflCol, clamp(fresnel, 0.0, 1.0));
        vec3 H = normalize(V + Ldir);
        col += uDirLightColor.rgb * (pow(max(dot(N, H), 0.0), 128.0) * 1.2);
        FragColor = vec4((uLinearHdr > 0.5) ? max(col, vec3(0.0)) : clamp(col, 0.0, 1.0), 1.0);
        return;
    }

    // Modos 0..3: PBR / Blinn-Phong / Debug + Shadow Map PCF
    vec2 finalUV = uv;
    if (uShadingMode == 0 && uMaterialDomain == 1 && uHasDiffuseTex != 0) {
        vec3 dPosX = dFdx(vWorldPos);
        vec3 dPosY = dFdy(vWorldPos);
        vec2 dUvX = dFdx(uv);
        vec2 dUvY = dFdy(uv);
        vec3 r1 = cross(dPosY, N);
        vec3 r2 = cross(N, dPosX);
        float det = dot(dPosX, r1);
        if (abs(det) > 1e-6) {
            float invDet = 1.0 / det;
            vec3 T = (r1 * dUvX.x + r2 * dUvY.x) * invDet;
            vec3 B = (r1 * dUvX.y + r2 * dUvY.y) * invDet;
            float pomScale = clamp(uPomSssParams.x, 0.0, 0.12);
            if (pomScale > 0.0005) {
                vec3 vTS = vec3(dot(T, V), dot(B, V), dot(N, V));
                vec2 pDir = (vTS.xy / max(abs(vTS.z) + 0.15, 0.2)) * pomScale;
                float numSteps = clamp(uPomSssParams.y, 3.0, 6.0);
                float layerDepth = 1.0 / numSteps;
                vec2 deltaUV = pDir * layerDepth;
                float currLayer = 0.0;
                vec2 currUV = uv;
                float currH = 1.0 - dot(textureLod(uDiffuseTex, currUV, 0.0).rgb, vec3(0.299, 0.587, 0.114));
                for (int s = 0; s < 6; ++s) {
                    if (float(s) >= numSteps || currLayer >= currH) break;
                    currUV -= deltaUV;
                    currH = 1.0 - dot(textureLod(uDiffuseTex, currUV, 0.0).rgb, vec3(0.299, 0.587, 0.114));
                    currLayer += layerDepth;
                }
                vec2 prevUV = currUV + deltaUV;
                float afterD = currH - currLayer;
                float prevH = 1.0 - dot(textureLod(uDiffuseTex, prevUV, 0.0).rgb, vec3(0.299, 0.587, 0.114));
                float beforeD = prevH - currLayer + layerDepth;
                float weight = clamp(afterD / min(afterD - beforeD, -0.0001), 0.0, 1.0);
                finalUV = mix(currUV, prevUV, weight);
            }
        }
    }
    vec4 texSample = (uHasDiffuseTex != 0) ? texture(uDiffuseTex, finalUV) : vec4(1.0);
    if (uAlphaCutout > 0.5 && texSample.a < 0.5) {
        discard;
    }
    bool isTangentNormalMap = (uShadingMode == 0 && uHasDiffuseTex != 0 && uMatParams.y > 1.5);
    if (uShadingMode == 0 && (uMaterialDomain == 0 || uMaterialDomain == 1) && uHasDiffuseTex != 0 && uMatParams.y > 0.5 && uMatParams.z > 0.01) {
        vec3 dPosX = dFdx(vWorldPos);
        vec3 dPosY = dFdy(vWorldPos);
        vec3 r1 = cross(dPosY, N);
        vec3 r2 = cross(N, dPosX);
        float det = dot(dPosX, r1);
        if (abs(det) > 1e-6) {
            if (isTangentNormalMap) {
                vec2 dUvX = dFdx(finalUV);
                vec2 dUvY = dFdy(finalUV);
                float detSign = (det >= 0.0) ? 1.0 : -1.0;
                vec3 T = (r1 * dUvX.x + r2 * dUvY.x) * detSign;
                vec3 B = (r1 * dUvX.y + r2 * dUvY.y) * detSign;
                float maxTB = max(dot(T, T), dot(B, B));
                if (maxTB > 1e-10) {
                    float invMax = inversesqrt(maxTB);
                    vec3 tn = texSample.xyz * 2.0 - 1.0;
                    tn.xy *= uMatParams.z;
                    vec3 pertN = T * (invMax * tn.x) + B * (invMax * tn.y) + N * max(tn.z, 0.05);
                    N = pertN * inversesqrt(max(dot(pertN, pertN), 1e-12));
                }
            } else {
                float hC = dot(texSample.rgb, vec3(0.299, 0.587, 0.114));
                vec3 surfGrad = sign(det) * (dFdx(hC) * r1 + dFdy(hC) * r2);
                vec3 bumped = abs(det) * N - surfGrad * (uMatParams.z * 0.30);
                N = bumped * inversesqrt(max(dot(bumped, bumped), 1e-12));
            }
        }
    }

    float vColSum = vColor.r + vColor.g + vColor.b;
    vec3 vertRgb = (vColSum > 0.001) ? vColor.rgb : vec3(1.0);
    float vertAlpha = (vColor.a > 0.001) ? vColor.a : 1.0;
    vec3 albedo = (isTangentNormalMap ? vec3(1.0) : texSample.rgb) * vertRgb * uAlbedoTint.rgb;
    float alpha = texSample.a * vertAlpha * uAlbedoTint.a;

    if (uShadingMode == 2) {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    }
    if (uShadingMode == 3) {
        FragColor = vec4(clamp(uRoughness, 0.0, 1.0), clamp(uMetallic, 0.0, 1.0), 0.15, 1.0);
        return;
    }

    float cascadeIdx = 0.0;
    float shadowFactor = ComputeDirectionalShadow(vLightSpacePos, vLightSpacePos1, N, Ldir, cascadeIdx);
    if (uShadowParams.x > 3.5 && uShadowParams.x < 4.5) {
        vec3 dbgCol = mix(vec3(0.08, 0.12, 0.28), vec3(0.95, 0.96, 0.98), shadowFactor);
        FragColor = vec4(dbgCol, 1.0);
        return;
    }
    if (uShadowParams.x > 5.5) {
        vec3 cTint = (cascadeIdx < 0.5) ? vec3(0.25, 0.92, 0.42) : vec3(0.28, 0.62, 0.98);
        FragColor = vec4(cTint * mix(0.22, 1.0, shadowFactor), 1.0);
        return;
    }

    vec3 albedoLin = albedo * albedo;
    vec3 dirRad = uDirLightColor.rgb * (1.25 * shadowFactor);
    vec3 color = vec3(0.0);
    if (uShadingMode == 0) {
        float rawRough = clamp(uRoughness, 0.05, 1.0);
        float metal = clamp(uMetallic, 0.0, 1.0);
        float wetMask = clamp(uGlobalWetness, 0.0, 1.0) * (1.0 - metal) * smoothstep(0.35, 0.85, rawRough);
        albedoLin *= mix(1.0, 0.72, wetMask);
        float baseRough = mix(rawRough, max(0.10, rawRough * 0.30), wetMask);
        vec3 F0 = mix(vec3(0.04), albedoLin, metal);
        float NdotV = max(dot(N, V), 0.001);

        if (uMaterialDomain != 0) {
            // Ruta especializada 1:1 con Wii U (POM / Clearcoat / ClothSSS + Area Light Representative Point)
            vec3 specDirRad = uDirLightColor.rgb * (1.25 * ((uMaterialDomain == 2) ? shadowFactor : 1.0));
            bool hasArea = (uAreaLightColInt.w > 0.01 && uAreaLightPosRad.w > 0.001);
            vec3 L_area = Ldir;
            vec3 areaRad = vec3(0.0);
            float rPrime = baseRough;
            float ccRough = clamp(uAdvPbrParams.y, 0.04, 1.0);
            float ccRPrime = ccRough;
            if (hasArea) {
                vec3 Lvec = uAreaLightPosRad.xyz - vWorldPos;
                float distSq = dot(Lvec, Lvec);
                vec3 R_area = reflect(-V, N);
                vec3 centerToRay = dot(Lvec, R_area) * R_area - Lvec;
                vec3 closestPt = Lvec + centerToRay * clamp(uAreaLightPosRad.w * inversesqrt(max(dot(centerToRay, centerToRay), 1e-6)), 0.0, 1.0);
                L_area = closestPt * inversesqrt(max(dot(closestPt, closestPt), 1e-6));
                float aAreaTerm = uAreaLightPosRad.w * 0.5 * inversesqrt(max(distSq, 1e-4));
                rPrime = clamp(sqrt(baseRough * baseRough + aAreaTerm), 0.05, 1.0);
                ccRPrime = clamp(sqrt(ccRough * ccRough + aAreaTerm), 0.04, 1.0);
                areaRad = uAreaLightColInt.rgb * (uAreaLightColInt.w / (1.0 + 0.08 * distSq));
            }

            if (uMaterialDomain == 2) {
                float ccInt = clamp(uAdvPbrParams.x, 0.0, 1.0);
                color += EvalClearcoatLightGL(N, V, Ldir, specDirRad, albedoLin, F0, baseRough, metal, ccInt, ccRough);
                int ccPtCount = clamp(uPointLightCount, 0, 8);
                for (int i = 0; i < ccPtCount; ++i) {
                    vec3 toLight = uPointLightPosRadius[i].xyz - vWorldPos;
                    float dist = length(toLight);
                    float rad = max(uPointLightPosRadius[i].w, 0.001);
                    if (dist < rad) {
                        float att = clamp(1.0 - (dist / rad), 0.0, 1.0);
                        att = att * att / (1.0 + dist * dist * 0.08);
                        vec3 pRad = uPointLightColorIntensity[i].rgb * uPointLightColorIntensity[i].w * att;
                        color += EvalClearcoatLightGL(N, V, toLight / max(dist, 0.0001), pRad, albedoLin, F0, baseRough, metal, ccInt, ccRough);
                    }
                }
                if (hasArea) {
                    color += EvalClearcoatLightGL(N, V, L_area, areaRad, albedoLin, F0, rPrime, metal, ccInt, ccRPrime);
                }
                for (int s = 0; s < 3; ++s) {
                    float sInt = (s == 0) ? uSpotIntensity : ((s == 1) ? uExtraSpotIntensity.x : uExtraSpotIntensity.y);
                    if (sInt <= 0.001) continue;
                    vec4 sPosR = (s == 0) ? uSpotPosRange : uExtraSpotPosRange[s - 1];
                    vec4 sDirI = (s == 0) ? uSpotDirInner : uExtraSpotDirInner[s - 1];
                    vec4 sColO = (s == 0) ? uSpotColorOuter : uExtraSpotColorOuter[s - 1];
                    vec3 toSpot = sPosR.xyz - vWorldPos;
                    float dist = length(toSpot);
                    float range = max(sPosR.w, 0.001);
                    if (dist < range) {
                        vec3 sL = toSpot / max(dist, 0.0001);
                        float theta = dot(sL, normalize(-sDirI.xyz));
                        float coneT = clamp((theta - sColO.w) / max(sDirI.w - sColO.w, 0.0001), 0.0, 1.0);
                        float cone = coneT * coneT * (3.0 - 2.0 * coneT);
                        float att = clamp(1.0 - dist / range, 0.0, 1.0);
                        vec3 sRad = sColO.rgb * sInt * cone * att * att;
                        color += EvalClearcoatLightGL(N, V, sL, sRad, albedoLin, F0, baseRough, metal, ccInt, ccRough);
                    }
                }
            } else if (uMaterialDomain == 3) {
                float clothRough = max(baseRough, 0.08);
                float clothRPrime = max(rPrime, 0.08);
                float sheenInt = clamp(uAdvPbrParams.z, 0.0, 1.5);
                float sssInt = clamp(uAdvPbrParams.w, 0.0, 1.5);
                vec3 sssTint = vec3(uPomSssParams.z, uPomSssParams.w, (uEmissive.a > 0.001) ? uEmissive.a : 0.16);
                color += EvalClothSSSLightGL(N, V, Ldir, specDirRad, albedoLin, F0, clothRough, metal, sheenInt, sssInt, sssTint);
                if (hasArea) {
                    color += EvalClothSSSLightGL(N, V, L_area, areaRad, albedoLin, F0, clothRPrime, metal, sheenInt, sssInt, sssTint);
                }
            } else {
                color += EvalPBRLight(N, V, Ldir, specDirRad, albedoLin, F0, baseRough, metal);
                if (hasArea) {
                    color += EvalPBRLight(N, V, L_area, areaRad, albedoLin, F0, rPrime, metal);
                }
            }

            vec3 baseHemi = mix(vec3(0.52, 0.56, 0.64), vec3(0.95, 0.98, 1.05), N.y * 0.5 + 0.5);
            vec3 ambient = baseHemi * albedoLin * max(uMatParams.w, 0.08) * ((uMaterialDomain == 3) ? 1.0 : (1.0 - 0.55 * metal));
            vec3 envRefl = vec3(0.0);
            if (uHasEnvTex != 0 && uMatParams.x > 0.01) {
                vec3 R = reflect(-V, N);
                vec3 envSpec = SampleSkyAtlas(R);
                envSpec *= envSpec;
                vec3 envIrr = SampleSkyAtlas(N);
                envIrr *= envIrr;
                vec2 brdf = texture(uBrdfLUT, vec2(NdotV, baseRough)).rg;
                vec3 F_ibl = FresnelSchlick(NdotV, F0);
                vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metal);
                vec3 specBlur = mix(envSpec, envIrr, baseRough * baseRough);
                float iblW = uMatParams.x;
                if (uMaterialDomain == 2) {
                    float ccInt = clamp(uAdvPbrParams.x, 0.0, 1.0);
                    float FcIbl = FresnelSchlick(NdotV, vec3(0.04)).r * ccInt;
                    ambient = (kD_ibl * envIrr * albedoLin * (0.45 * iblW) + ambient * (1.0 - 0.5 * iblW)) * (1.0 - FcIbl);
                    envRefl = specBlur * (F0 * brdf.x + vec3(brdf.y)) * (iblW * 1.15 * (1.0 - FcIbl)) +
                              mix(envSpec, envIrr, ccRough * ccRough) * (FcIbl * iblW * 1.25);
                } else if (uMaterialDomain == 3) {
                    float fGraz = clamp(1.0 - NdotV, 0.0, 1.0);
                    float fGraz2 = fGraz * fGraz;
                    float sheenRim = (fGraz2 * fGraz2 * fGraz) * clamp(uAdvPbrParams.z, 0.0, 1.5) * 0.35;
                    ambient = kD_ibl * envIrr * albedoLin * (0.48 * iblW) + ambient * (1.0 - 0.5 * iblW);
                    envRefl = specBlur * (F0 * brdf.x + vec3(brdf.y)) * (iblW * 1.15) + envIrr * (sheenRim * iblW);
                } else {
                    ambient = kD_ibl * envIrr * albedoLin * (0.45 * iblW) + ambient * (1.0 - 0.5 * iblW);
                    envRefl = specBlur * (F0 * brdf.x + vec3(brdf.y)) * (iblW * 1.15);
                }
            }
            color += ambient + envRefl;
        } else {
            // StandardPBR: Direccional + Puntuales + Spot + Sombras PCF + SH L2 + Split-Sum IBL
            vec3 dNdx = dFdx(N);
            vec3 dNdy = dFdy(N);
            float nVar = min(max(dot(dNdx, dNdx), dot(dNdy, dNdy)), 0.09);
            float rough = (uMatParams.y > 0.5) ? clamp(baseRough + nVar, 0.06, 1.0) : max(baseRough, 0.06);
            color += EvalPBRLight(N, V, Ldir, dirRad, albedoLin, F0, rough, metal);

            int ptCount = clamp(uPointLightCount, 0, 8);
            for (int i = 0; i < ptCount; ++i) {
                vec3 toLight = uPointLightPosRadius[i].xyz - vWorldPos;
                float dist = length(toLight);
                float rad = max(uPointLightPosRadius[i].w, 0.001);
                if (dist < rad) {
                    float att = clamp(1.0 - (dist / rad), 0.0, 1.0);
                    att = att * att / (1.0 + dist * dist * 0.08);
                    vec3 pRad = uPointLightColorIntensity[i].rgb * uPointLightColorIntensity[i].w * att;
                    color += EvalPBRLight(N, V, toLight / max(dist, 0.0001), pRad, albedoLin, F0, rough, metal);
                }
            }

            for (int s = 0; s < 3; ++s) {
                float sInt = (s == 0) ? uSpotIntensity : ((s == 1) ? uExtraSpotIntensity.x : uExtraSpotIntensity.y);
                if (sInt <= 0.001) continue;
                vec4 sPosR = (s == 0) ? uSpotPosRange : uExtraSpotPosRange[s - 1];
                vec4 sDirI = (s == 0) ? uSpotDirInner : uExtraSpotDirInner[s - 1];
                vec4 sColO = (s == 0) ? uSpotColorOuter : uExtraSpotColorOuter[s - 1];
                vec3 toSpot = sPosR.xyz - vWorldPos;
                float dist = length(toSpot);
                float range = max(sPosR.w, 0.001);
                if (dist < range) {
                    vec3 sL = toSpot / max(dist, 0.0001);
                    float theta = dot(sL, normalize(-sDirI.xyz));
                    float coneT = clamp((theta - sColO.w) / max(sDirI.w - sColO.w, 0.0001), 0.0, 1.0);
                    float cone = coneT * coneT * (3.0 - 2.0 * coneT);
                    float att = clamp(1.0 - dist / range, 0.0, 1.0);
                    vec3 sRad = sColO.rgb * sInt * cone * att * att;
                    color += EvalPBRLight(N, V, sL, sRad, albedoLin, F0, rough, metal);
                }
            }

            // [OPT-454 + OPT-482] Paridad IBL fisico real PC <-> Wii U + Light Probe SH L2 opcional
            float shW = clamp(uShData[6].w, 0.0, 1.0);
            vec3 shIrr = (shW > 0.001) ? EvalSHIrradianceL2(N) : vec3(0.0);
            vec3 indirectAmb = max(uMatParams.w, 0.08) * mix(vec3(1.0), shIrr, shW);
            vec3 ambient = albedoLin * indirectAmb;
            if (uHasEnvTex != 0 && uMatParams.x > 0.01) {
                vec3 R = reflect(-V, N);
                vec3 envSpec = SampleSkyAtlas(R);
                envSpec = envSpec * envSpec;
                vec3 envIrr = SampleSkyAtlas(N);
                envIrr = envIrr * envIrr;
                if (shW > 0.001) {
                    envIrr = mix(envIrr, shIrr, shW);
                }
                vec3 envColor = mix(envSpec, envIrr, rough * rough);
                vec2 brdf = texture(uBrdfLUT, vec2(NdotV, rough)).rg;
                vec3 F_ibl = FresnelSchlick(NdotV, F0);
                vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metal);
                ambient = (kD_ibl * envIrr * albedoLin * 0.55) +
                          (envColor * (F0 * brdf.x + vec3(brdf.y)) * (uMatParams.x * 1.15));
            }
            color += ambient;
        }
    } else {
        float halfLam = dot(N, Ldir) * 0.5 + 0.5;
        vec3 H = normalize(V + Ldir);
        float spec = pow(max(dot(N, H), 0.0), max(uDirLightColor.w, 4.0)) * 0.35 * shadowFactor;
        float shW = clamp(uShData[6].w, 0.0, 1.0);
        vec3 indirectAmb = max(uMatParams.w, 0.08) * mix(vec3(1.0), EvalSHIrradianceL2(N), shW);
        color = albedoLin * (indirectAmb + uDirLightColor.rgb * (halfLam * 0.85 * shadowFactor)) + uDirLightColor.rgb * spec;
        if (uHasEnvTex != 0 && uMatParams.x > 0.01) {
            vec3 R = reflect(-V, N);
            vec3 envSpec = SampleSkyAtlas(R);
            envSpec = envSpec * envSpec;
            float fresnel = FresnelSchlick(max(dot(N, V), 0.0), vec3(0.08)).r;
            color = mix(color, envSpec, clamp(uMatParams.x * fresnel, 0.0, 0.9));
        }
    }

    color += uEmissive.rgb;
    if (uLinearHdr < 0.5) {
        color = ToneMapACES(color * 1.18);
        color = sqrt(clamp(color, 0.0, 1.0));
    } else {
        color = max(color, vec3(0.0));
    }
    FragColor = vec4(color, alpha);
}
)";

constexpr const char* kSkinnedVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;
layout(location = 4) in uvec4 aBoneIndices;
layout(location = 5) in vec4 aBoneWeights;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat4 uBones[64];
uniform int uBoneCount;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec2 vTexCoord;
out vec4 vColor;

void main() {
    mat4 skinMat = mat4(0.0);
    float wSum = aBoneWeights.x + aBoneWeights.y + aBoneWeights.z + aBoneWeights.w;
    if (uBoneCount > 0 && wSum > 0.0001) {
        float invW = 1.0 / wSum;
        int maxB = uBoneCount - 1;
        skinMat += uBones[clamp(int(aBoneIndices.x), 0, maxB)] * (aBoneWeights.x * invW);
        skinMat += uBones[clamp(int(aBoneIndices.y), 0, maxB)] * (aBoneWeights.y * invW);
        skinMat += uBones[clamp(int(aBoneIndices.z), 0, maxB)] * (aBoneWeights.z * invW);
        skinMat += uBones[clamp(int(aBoneIndices.w), 0, maxB)] * (aBoneWeights.w * invW);
    } else {
        skinMat = mat4(1.0);
    }

    vec4 localPos = skinMat * vec4(aPos, 1.0);
    vec4 worldPos = uModel * localPos;
    mat3 m3 = mat3(uModel) * mat3(skinMat);
    vec3 nWorld = m3 * aNormal;
    vWorldPos = worldPos.xyz;
    vWorldNormal = (length(nWorld) > 1e-5) ? normalize(nWorld) : vec3(0.0, 1.0, 0.0);
    vTexCoord = aTexCoord;
    vColor = aColor;
    gl_Position = uViewProj * worldPos;
}
)";

constexpr const char* kSkinnedFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vTexCoord;
in vec4 vColor;

uniform vec3 uCamPos;
uniform int uHasDiffuseTex;
uniform sampler2D uDiffuseTex;
uniform float uClayMode;
uniform float uReflection;
uniform vec4 uDirLightDir;
uniform vec4 uDirLightColor;

out vec4 FragColor;

vec3 SafeNormalizeSkinned(vec3 v, vec3 fallback) {
    float lenSq = dot(v, v);
    return (lenSq > 1e-8) ? (v * inversesqrt(max(lenSq, 1e-8))) : fallback;
}

void main() {
    vec4 texSample = (uHasDiffuseTex != 0) ? texture(uDiffuseTex, vTexCoord) : vec4(0.0);
    vec3 albedo;
    if (uClayMode > 0.5) {
        albedo = vec3(0.85, 0.82, 0.78);
    } else if (uHasDiffuseTex != 0) {
        albedo = texSample.rgb;
    } else {
        albedo = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(0.8);
    }

    vec3 N = SafeNormalizeSkinned(vWorldNormal, vec3(0.0, 1.0, 0.0));
    vec3 L = SafeNormalizeSkinned(uDirLightDir.xyz, vec3(0.0, 1.0, 0.0));
    vec3 V = SafeNormalizeSkinned(uCamPos - vWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 H = SafeNormalizeSkinned(V + L, N);

    // 1. Key Light con Half-Lambert Diffuse Wrap (paridad con advanced_skel_gx2.frag)
    float NdotL = dot(N, L);
    float wrapKey = clamp((NdotL + 0.35) / 1.35, 0.0, 1.0);
    vec3 keyDiffuse = uDirLightColor.rgb * (wrapKey * wrapKey);

    // 2. Fill Light opuesta elevada
    vec3 fillDir = SafeNormalizeSkinned(vec3(-L.x, 0.45, -L.z), vec3(0.0, 1.0, 0.0));
    float wrapFill = clamp((dot(N, fillDir) + 0.30) / 1.30, 0.0, 1.0);
    vec3 fillDiffuse = (uDirLightColor.rgb * 0.40 + vec3(0.15, 0.18, 0.22)) * (wrapFill * wrapFill * 0.45);

    // 3. Luz ambiental calibrada (gradiente cielo/suelo)
    vec3 ambient = (uDirLightColor.rgb * 0.30 + vec3(0.12, 0.14, 0.16)) * (N.y * 0.25 + 0.75);

    // 4. Especular Blinn-Phong
    float specPower = max(uDirLightColor.w, 16.0);
    float spec = pow(max(dot(N, H), 0.0), specPower) * 0.40;

    // 5. Rim Light Fresnel Schlick (sin NaN)
    float NdotV = clamp(dot(N, V), 0.0, 1.0);
    float oneMinusNdotV = 1.0 - NdotV;
    float r2 = oneMinusNdotV * oneMinusNdotV;
    float rimFactor = r2 * r2;
    vec3 rimLight = (uDirLightColor.rgb * 0.35 + vec3(0.15, 0.18, 0.22)) * (rimFactor * 0.35);

    vec3 litColor = albedo * (ambient + keyDiffuse + fillDiffuse) + uDirLightColor.rgb * spec + rimLight;

    // 6. Reflexion ambiental hemisferica analitica
    float reflMask = (uHasDiffuseTex != 0) ? texSample.a : 1.0;
    if (uReflection > 0.01 && reflMask > 0.01) {
        vec3 R = reflect(-V, N);
        vec3 envColor = mix(vec3(0.18, 0.22, 0.28), vec3(0.55, 0.72, 0.92), clamp(R.y * 0.5 + 0.5, 0.0, 1.0));
        float f0 = mix(0.04, 0.22, reflMask);
        float f5 = rimFactor * oneMinusNdotV;
        float fresnel = f0 + (1.0 - f0) * f5;
        litColor = mix(litColor, envColor, clamp(uReflection * fresnel * reflMask, 0.0, 1.0));
    }

    FragColor = vec4(max(litColor, vec3(0.0)), 1.0);
}
)";

constexpr const char* kSkyVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uSkyViewProj;

out vec3 vDir;
out vec2 vTexCoord;

void main() {
    vDir = aPos;
    vTexCoord = aTexCoord;
    vec4 pos = uSkyViewProj * vec4(aPos, 1.0);
    gl_Position = pos.xyww;
}
)";

constexpr const char* kSkyFS = R"(
#version 330 core
in vec3 vDir;
in vec2 vTexCoord;

uniform sampler2D uSkyTex;
uniform int uIsCubeAtlas;

out vec4 FragColor;

vec3 SampleSkyAtlas(vec3 d) {
    vec3 ad = abs(d);
    float face = 0.0;
    float u = 0.5;
    float v = 0.5;
    if (ad.x >= ad.y && ad.x >= ad.z) {
        float invM = 1.0 / max(ad.x, 0.00001);
        if (d.x >= 0.0) { face = 0.0; u = -d.z * invM; v = -d.y * invM; }
        else            { face = 1.0; u =  d.z * invM; v = -d.y * invM; }
    } else if (ad.y >= ad.x && ad.y >= ad.z) {
        float invM = 1.0 / max(ad.y, 0.00001);
        if (d.y >= 0.0) { face = 2.0; u =  d.x * invM; v =  d.z * invM; }
        else            { face = 3.0; u =  d.x * invM; v = -d.z * invM; }
    } else {
        float invM = 1.0 / max(ad.z, 0.00001);
        if (d.z >= 0.0) { face = 4.0; u =  d.x * invM; v = -d.y * invM; }
        else            { face = 5.0; u = -d.x * invM; v = -d.y * invM; }
    }
    u = clamp(u * 0.5 + 0.5, 0.004, 0.996);
    v = clamp(v * 0.5 + 0.5, 0.004, 0.996);
    float col = mod(face, 3.0);
    float row = floor(face / 3.0);
    return texture(uSkyTex, vec2((col + u) / 3.0, (row + v) / 2.0)).rgb;
}

void main() {
    vec3 col = (uIsCubeAtlas != 0)
        ? SampleSkyAtlas(normalize(vDir))
        : texture(uSkyTex, vTexCoord).rgb;
    FragColor = vec4(col, 1.0);
}
)";

constexpr const char* kDepthVS = R"(
#version 330 core
invariant gl_Position;
layout(location = 0) in vec3 aPos;
uniform mat4 uModel;
uniform mat4 uViewProj;
void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    gl_Position = uViewProj * worldPos;
}
)";

constexpr const char* kDepthFS = R"(
#version 330 core
void main() {
}
)";

constexpr const char* kLightmapVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec2 aTexCoord2;

uniform mat4 uModel;
uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec2 vTexCoord2;
out vec4 vColor;

void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    mat3 m3 = mat3(uModel);
    float det = determinant(m3);
    mat3 nMat = (abs(det) > 1e-6) ? transpose(inverse(m3)) : m3;
    vec3 nWorld = nMat * aNormal;
    vWorldPos = worldPos.xyz;
    vNormal = (length(nWorld) > 1e-5) ? normalize(nWorld) : vec3(0.0, 1.0, 0.0);
    vTexCoord = aTexCoord;
    vTexCoord2 = aTexCoord2;
    vColor = aColor;
    gl_Position = uViewProj * worldPos;
}
)";

constexpr const char* kLightmapFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec2 vTexCoord2;
in vec4 vColor;

out vec4 FragColor;

uniform vec3 uCamPos;
uniform vec4 uAlbedoTint;
uniform int uHasDiffuseTex;
uniform sampler2D uDiffuseTex;
uniform int uHasEnvTex;
uniform sampler2D uEnvTex;
uniform sampler2D uBrdfLUT;
uniform sampler2D uLightmapTex;
uniform float uUvTiling;
uniform float uAlphaCutout;
uniform vec4 uMatParams;
uniform float uRoughness;
uniform float uMetallic;
uniform vec4 uEmissive;
uniform vec4 uDirLightDir;
uniform vec4 uDirLightColor;

const float PI = 3.14159265359;

vec3 SampleSkyAtlas(vec3 d) {
    vec3 ad = abs(d);
    float face = 0.0;
    float u = 0.5;
    float v = 0.5;
    if (ad.x >= ad.y && ad.x >= ad.z) {
        float invM = 1.0 / max(ad.x, 0.00001);
        if (d.x >= 0.0) { face = 0.0; u = -d.z * invM; v = -d.y * invM; }
        else            { face = 1.0; u =  d.z * invM; v = -d.y * invM; }
    } else if (ad.y >= ad.x && ad.y >= ad.z) {
        float invM = 1.0 / max(ad.y, 0.00001);
        if (d.y >= 0.0) { face = 2.0; u =  d.x * invM; v =  d.z * invM; }
        else            { face = 3.0; u =  d.x * invM; v = -d.z * invM; }
    } else {
        float invM = 1.0 / max(ad.z, 0.00001);
        if (d.z >= 0.0) { face = 4.0; u =  d.x * invM; v = -d.y * invM; }
        else            { face = 5.0; u = -d.x * invM; v = -d.y * invM; }
    }
    u = clamp(u * 0.5 + 0.5, 0.004, 0.996);
    v = clamp(v * 0.5 + 0.5, 0.004, 0.996);
    float col = mod(face, 3.0);
    float row = floor(face / 3.0);
    return texture(uEnvTex, vec2((col + u) / 3.0, (row + v) / 2.0)).rgb;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    float f = clamp(1.0 - cosTheta, 0.0, 1.0);
    float f2 = f * f;
    return F0 + (vec3(1.0) - F0) * (f2 * f2 * f);
}

vec3 ToneMapACES(vec3 x) {
    vec3 a = x * (2.51 * x + vec3(0.03));
    vec3 b = x * (2.43 * x + vec3(0.59)) + vec3(0.14);
    return clamp(a / max(b, vec3(0.0001)), 0.0, 1.0);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 dirL = normalize(uDirLightDir.xyz);

    vec2 uv = vTexCoord * max(uUvTiling, 1.0);
    vec4 texSample = (uHasDiffuseTex != 0) ? texture(uDiffuseTex, uv) : vec4(1.0);
    if (uAlphaCutout > 0.5 && texSample.a < 0.5) {
        discard;
    }

    float vColSum = vColor.r + vColor.g + vColor.b;
    vec3 vertRgb = (vColSum > 0.001) ? vColor.rgb : vec3(1.0);
    vec3 baseAlbedo = clamp(texSample.rgb * vertRgb * uAlbedoTint.rgb, 0.0, 1.0);
    vec3 albedoLin = baseAlbedo * baseAlbedo;

    vec3 lmSample = texture(uLightmapTex, vTexCoord2).rgb;
    vec3 lmLinear = lmSample * lmSample * max(uMatParams.w * 2.4, 0.35);

    float roughness = clamp(uRoughness, 0.05, 1.0);
    float metallic  = clamp(uMetallic, 0.0, 1.0);
    float iblStrength = uMatParams.x;

    vec3 F0 = mix(vec3(0.04), albedoLin, metallic);
    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, dirL), 0.0);

    vec3 Lo = vec3(0.0);
    if (NdotL > 0.0) {
        vec3 hv = V + dirL;
        vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
        float NdotH = max(dot(N, H), 0.0);
        float a = roughness * roughness;
        float a2 = a * a;
        float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        float r1 = roughness + 1.0;
        float k = (r1 * r1) * 0.125;
        float inv1mK = 1.0 - k;
        float ggxV = NdotV / (NdotV * inv1mK + k);
        float specScalar = (a2 * (0.25 / PI) * (ggxV / NdotV) * NdotL) /
                           max((denom * denom) * (NdotL * inv1mK + k), 0.00001);
        vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
        vec3 diff = albedoLin * ((1.0 - metallic) * (1.0 / PI)) * (vec3(1.0) - F) * NdotL;
        Lo = (diff + F * specScalar) * (uDirLightColor.rgb * 0.90);
    }

    vec3 indirect = albedoLin * lmLinear * (1.0 - 0.5 * metallic);
    vec3 envRefl = vec3(0.0);
    if (uHasEnvTex != 0 && iblStrength > 0.01) {
        vec3 R = reflect(-V, N);
        vec3 envSpecS = clamp(SampleSkyAtlas(R), 0.0, 1.0);
        vec3 envSpec = envSpecS * envSpecS;
        vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
        envRefl = mix(envSpec, lmLinear * 0.5, roughness * roughness) *
                  (F0 * brdf.x + vec3(brdf.y)) * (iblStrength * 0.85);
    }

    vec3 color = indirect + envRefl + Lo + uEmissive.rgb;
    color = ToneMapACES(color * 1.15);
    color = sqrt(color);
    FragColor = vec4(color, 1.0);
}
)";

constexpr const char* kAtmoSkyVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uVP;
out vec3 vWorldDir;
void main() {
    vWorldDir = aPos;
    vec4 pos = uVP * vec4(aPos, 1.0);
    gl_Position = pos.xyww;
}
)";

constexpr const char* kAtmoSkyFS = R"(
#version 330 core
in vec3 vWorldDir;
uniform vec4 uAtmoData[2];
out vec4 fragColor;

void main() {
    vec3 dir = normalize(vWorldDir);
    vec3 sunDir = normalize(uAtmoData[0].xyz);
    float turbidity   = clamp(uAtmoData[0].w, 1.0, 8.0);
    float rayleighStr = max(uAtmoData[1].x, 0.0);
    float mieStr      = max(uAtmoData[1].y, 0.0);
    float sunInt      = max(uAtmoData[1].z, 0.0);
    float exposure    = max(uAtmoData[1].w, 0.1);

    float cosTheta = clamp(dot(dir, sunDir), -1.0, 1.0);
    float zenith = clamp(dir.y, 0.0, 1.0);
    float sunHeight = clamp(sunDir.y, -0.25, 1.0);

    float airMass = 1.0 / (zenith + 0.14);
    float sunAir  = 1.0 / (max(sunHeight, 0.0) + 0.16);

    vec3 betaR = vec3(0.24, 0.54, 0.98);
    vec3 zenithCol  = vec3(0.03, 0.11, 0.36);
    vec3 horizonDay = vec3(0.20, 0.34, 0.58);
    vec3 horizonSet = vec3(0.78, 0.28, 0.08);
    float sunsetFactor = clamp(1.0 - sunHeight * 2.6, 0.0, 1.0);
    vec3 horizonCol = mix(horizonDay, horizonSet, sunsetFactor);

    float rayPhase = 0.75 * (1.0 + cosTheta * cosTheta);
    float horizMix = exp2(-zenith * 4.2);
    vec3 rayleigh = mix(zenithCol, horizonCol, horizMix) * (0.55 + 0.25 * rayPhase) * rayleighStr;
    rayleigh *= (betaR * (0.45 + 0.06 * airMass * 0.25) + vec3(0.35)) * 0.72;
    float dayVis = clamp(sunHeight * 3.0 + 0.45, 0.08, 1.0);
    rayleigh *= dayVis;

    float g = 0.86;
    float denom = max(1.0 + g * g - 2.0 * g * cosTheta, 0.004);
    float miePhase = min((1.0 - g * g) / (denom * sqrt(denom)), 45.0);
    vec3 mieCol = mix(vec3(1.00, 0.94, 0.82), vec3(1.00, 0.48, 0.18), sunsetFactor);
    vec3 mie = mieCol * (miePhase * 0.0085 * mieStr * turbidity * dayVis);

    float sunDisc = smoothstep(0.9978, 0.9995, cosTheta) * step(-0.06, sunDir.y) * step(-0.04, dir.y);
    vec3 sunCol = mix(vec3(1.0, 0.96, 0.86), vec3(1.0, 0.58, 0.22), sunsetFactor) * (sunDisc * sunInt);

    vec3 groundCol = mix(vec3(0.05, 0.06, 0.08), horizonCol * 0.35, exp2(-max(-dir.y, 0.0) * 8.0)) * dayVis;
    vec3 skyHDR = (dir.y >= -0.02) ? (rayleigh + mie + sunCol) : mix(groundCol, rayleigh + mie, 0.25);

    skyHDR *= exposure / (0.85 + 0.06 * sunAir);
    fragColor = vec4(max(skyHDR, vec3(0.0)), 1.0);
}
)";

constexpr const char* kMorphPBRVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec3 aMorphPos0;
layout(location = 5) in vec3 aMorphPos1;
layout(location = 6) in vec3 aMorphPos2;
layout(location = 7) in vec3 aMorphPos3;
layout(location = 8) in vec3 aMorphNorm0;
layout(location = 9) in vec3 aMorphNorm1;
layout(location = 10) in vec3 aMorphNorm2;
layout(location = 11) in vec3 aMorphNorm3;

uniform vec4 uMorphVsData[9];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec4 vColor;

void main() {
    vec4 w = uMorphVsData[8];
    vec3 morphedPos = aPos + aMorphPos0 * w.x + aMorphPos1 * w.y + aMorphPos2 * w.z + aMorphPos3 * w.w;
    vec3 rawNorm = aNormal + aMorphNorm0 * w.x + aMorphNorm1 * w.y + aMorphNorm2 * w.z + aMorphNorm3 * w.w;
    float nLenSq = dot(rawNorm, rawNorm);
    vec3 morphedNorm = (nLenSq > 1e-8) ? (rawNorm * inversesqrt(nLenSq)) : aNormal;

    vec4 worldPos = uMorphVsData[4] * morphedPos.x +
                    uMorphVsData[5] * morphedPos.y +
                    uMorphVsData[6] * morphedPos.z +
                    uMorphVsData[7];
    vWorldPos = worldPos.xyz;
    vNormal = (uMorphVsData[4].xyz * morphedNorm.x) +
              (uMorphVsData[5].xyz * morphedNorm.y) +
              (uMorphVsData[6].xyz * morphedNorm.z);
    vTexCoord = aTexCoord;
    vColor = aColor;

    gl_Position = uMorphVsData[0] * morphedPos.x +
                  uMorphVsData[1] * morphedPos.y +
                  uMorphVsData[2] * morphedPos.z +
                  uMorphVsData[3];
}
)";

constexpr const char* kMorphPBRFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uTexture;
uniform vec4 uMorphPsData[6];

out vec4 fragColor;

vec3 ToneMapACES(vec3 x) {
    vec3 a = x * (2.51 * x + vec3(0.03));
    vec3 b = x * (2.43 * x + vec3(0.59)) + vec3(0.14);
    return clamp(a / max(b, vec3(0.0001)), 0.0, 1.0);
}

vec3 SafeNormalize(vec3 v, vec3 fallback) {
    float lenSq = dot(v, v);
    return (lenSq > 1e-6) ? (v * inversesqrt(lenSq)) : fallback;
}

void main() {
    vec3 N = SafeNormalize(vNormal, vec3(0.0, 1.0, 0.0));
    vec3 V = SafeNormalize(uMorphPsData[0].xyz - vWorldPos, vec3(0.0, 0.0, 1.0));
    vec3 L = SafeNormalize(uMorphPsData[1].xyz, vec3(0.0, 1.0, 0.0));

    vec2 uv = vTexCoord * max(uMorphPsData[4].y, 1.0);
    vec4 texCol = (uMorphPsData[3].w > 0.5) ? texture(uTexture, uv) : vec4(1.0);
    float vColSum = vColor.r + vColor.g + vColor.b;
    vec3 vRgb = (vColSum > 0.001) ? vColor.rgb : vec3(1.0);
    vec3 baseCol = clamp(texCol.rgb * vRgb * uMorphPsData[3].rgb, 0.0, 1.0);
    vec3 albedoLin = baseCol * baseCol;

    float roughness = clamp(uMorphPsData[0].w, 0.06, 1.0);
    float metallic  = clamp(uMorphPsData[1].w, 0.0, 1.0);
    vec3 F0 = mix(vec3(0.04), albedoLin, metallic);

    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    vec3 H = SafeNormalize(V + L, N);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = clamp(dot(H, V), 0.0, 1.0);

    float f = 1.0 - VdotH;
    float f2 = f * f;
    vec3 F = F0 + (vec3(1.0) - F0) * (f2 * f2 * f);

    float a = roughness * roughness;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float k = (roughness + 1.0);
    k = (k * k) * 0.125;
    float invK = 1.0 - k;
    float ggxV = NdotV / (NdotV * invK + k);
    float specScalar = (a2 * 0.07957747 * (ggxV / NdotV) * NdotL) /
                       max((denom * denom) * (NdotL * invK + k), 0.00001);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 direct = (albedoLin * (kD * 0.31830989) + F * specScalar) * (uMorphPsData[2].rgb * max(uMorphPsData[2].w, 0.25) * NdotL);
    vec3 hemi = mix(vec3(0.06, 0.07, 0.10), vec3(0.18, 0.22, 0.28), NdotV * 0.5 + 0.5);
    vec3 color = direct + albedoLin * hemi * max(uMorphPsData[4].x, 0.25) + uMorphPsData[5].rgb;

    color = sqrt(ToneMapACES(color * 1.10));
    fragColor = vec4(color, 1.0);
}
)";

constexpr const char* kDecalVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
uniform vec4 uDecalVsData[4];
void main() {
    gl_Position = uDecalVsData[0] * aPos.x +
                  uDecalVsData[1] * aPos.y +
                  uDecalVsData[2] * aPos.z +
                  uDecalVsData[3];
}
)";

constexpr const char* kDecalFS = R"(
#version 330 core
uniform sampler2D uTexture;
uniform sampler2D uSceneDepth;
uniform vec4 uDecalPsData[7];
out vec4 fragColor;

void main() {
    vec2 screenUV = gl_FragCoord.xy * uDecalPsData[5].xy;
    float sceneDepthRaw = texture(uSceneDepth, clamp(screenUV, vec2(0.001), vec2(0.999))).r;
    if (sceneDepthRaw >= 0.9999) discard;

    float ndcX = screenUV.x * 2.0 - 1.0;
    float ndcY = screenUV.y * uDecalPsData[5].z + uDecalPsData[5].w;
    float ndcZ = sceneDepthRaw * 2.0 - 1.0;

    vec4 localH = uDecalPsData[0] * ndcX +
                  uDecalPsData[1] * ndcY +
                  uDecalPsData[2] * ndcZ +
                  uDecalPsData[3];
    if (abs(localH.w) < 1e-5) discard;

    vec3 localPos = localH.xyz / localH.w;
    if (abs(localPos.x) > 0.5 || abs(localPos.y) > 0.5 || abs(localPos.z) > 0.5) discard;

    vec2 uv = localPos.xz + vec2(0.5);
    float yFade = smoothstep(0.5, 0.35, abs(localPos.y));

    vec4 texCol = vec4(1.0);
    if (uDecalPsData[6].x > 0.5) {
        texCol = texture(uTexture, clamp(uv, vec2(0.0), vec2(1.0)));
    } else {
        vec2 p = localPos.xz * 2.0;
        float r2 = dot(p, p);
        if (r2 >= 1.0) discard;
        float ring = 1.0 - r2;
        texCol = vec4(vec3(0.85 + 0.15 * ring), smoothstep(0.0, 0.35, ring));
    }

    float outAlpha = texCol.a * uDecalPsData[4].a * yFade;
    if (outAlpha < 0.01) discard;
    fragColor = vec4(texCol.rgb * uDecalPsData[4].rgb, outAlpha);
}
)";

constexpr const char* kSoftParticleVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aTexCoord;
uniform mat4 uMVP;
out vec2 vTexCoord;
void main() {
    vTexCoord = aTexCoord;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

constexpr const char* kSoftParticleFS = R"(
#version 330 core
in vec2 vTexCoord;
uniform sampler2D uTexture;
uniform sampler2D uSceneDepth;
uniform vec4 uSoftData[3];
out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec2 centered = vTexCoord * 2.0 - vec2(1.0);
    float rSq = dot(centered, centered);
    if (rSq >= 1.0) discard;

    float radial = clamp(1.0 - rSq, 0.0, 1.0);
    radial *= radial;

    float texMask = 1.0;
    vec3 texRGB = vec3(1.0);
    if (uSoftData[2].w > 0.5) {
        vec4 s = texture(uTexture, vTexCoord);
        texRGB = s.rgb;
        texMask = s.a;
    }

    float softFade = 1.0;
    if (uSoftData[2].y > 0.5) {
        vec2 screenUV = gl_FragCoord.xy * vec2(uSoftData[1].w, uSoftData[2].x);
        float sceneRaw = texture(uSceneDepth, clamp(screenUV, vec2(0.001), vec2(0.999))).r;
        float nearZ = max(uSoftData[1].x, 0.05);
        float farZ  = max(uSoftData[1].y, nearZ + 1.0);
        float sceneZ = LinearizeDepth(sceneRaw, nearZ, farZ);
        float partZ  = LinearizeDepth(gl_FragCoord.z, nearZ, farZ);
        float softRange = max(uSoftData[1].z, 0.05);
        softFade = smoothstep(0.0, softRange, sceneZ - partZ);
    }

    float alpha = clamp(radial * texMask * uSoftData[0].a * softFade, 0.0, 1.0);
    vec3 col = uSoftData[0].rgb * texRGB;
    if (uSoftData[2].z < 0.5) {
        col *= (1.1 + 1.6 * radial);
    }
    fragColor = vec4(col, alpha);
}
)";

constexpr const char* kClusteredVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

uniform vec4 uClusterVsData[12];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec4 vColor;
out vec4 vClipPos;
out float vLinearDepth;

void main() {
    vec4 worldPos = uClusterVsData[4] * aPos.x +
                    uClusterVsData[5] * aPos.y +
                    uClusterVsData[6] * aPos.z +
                    uClusterVsData[7];
    vWorldPos = worldPos.xyz;
    vNormal = (uClusterVsData[4].xyz * aNormal.x) +
              (uClusterVsData[5].xyz * aNormal.y) +
              (uClusterVsData[6].xyz * aNormal.z);
    vTexCoord = aTexCoord;
    vColor = aColor;

    vec4 viewPos = uClusterVsData[8]  * worldPos.x +
                   uClusterVsData[9]  * worldPos.y +
                   uClusterVsData[10] * worldPos.z +
                   uClusterVsData[11];
    vLinearDepth = -viewPos.z;

    vec4 clipPos = uClusterVsData[0] * aPos.x +
                   uClusterVsData[1] * aPos.y +
                   uClusterVsData[2] * aPos.z +
                   uClusterVsData[3];
    vClipPos = clipPos;
    gl_Position = clipPos;
}
)";

constexpr const char* kClusteredFS = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;
in vec4 vClipPos;
in float vLinearDepth;

out vec4 fragColor;

uniform sampler2D uTexture;
uniform sampler2D uClusterGrid;
uniform sampler2D uLightData;
uniform vec4 uClusterPsData[8];

const float INV_PI = 0.31830988618;

vec3 FresnelSchlickFast(float cosTheta, vec3 F0) {
    float f = clamp(1.0 - cosTheta, 0.0, 1.0);
    float f2 = f * f;
    return F0 + (1.0 - F0) * (f2 * f2 * f);
}

vec3 EvalClusterPoint(vec3 P, vec3 N, vec3 V, float lIdx,
                      vec3 diffBase, vec3 F0, float specScale,
                      float a2m1, float k, float inv1mK) {
    float uL = (lIdx + 0.5) * (1.0 / 64.0);
    vec4 lpN = texture(uLightData, vec2(uL, 0.25));
    vec4 lcN = texture(uLightData, vec2(uL, 0.75));
    vec4 lp = vec4(uClusterPsData[6].xyz + lpN.xyz * uClusterPsData[7].xyz,
                   max(lpN.w * uClusterPsData[6].w, 0.05));
    vec4 lc = vec4(lcN.rgb, lcN.a * uClusterPsData[7].w);
    vec3 toLight = lp.xyz - P;
    float distSq = dot(toLight, toLight);
    float attenBase = clamp(1.0 - distSq / max(lp.w * lp.w, 0.01), 0.0, 1.0);
    vec3 L = toLight * inversesqrt(max(distSq, 1e-5));
    float NdotL = max(dot(N, L), 0.0);
    float atten = (attenBase * attenBase) / (1.0 + distSq * 0.25);

    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * a2m1 + 1.0;
    float specScalar = (specScale * NdotL) / max((denom * denom) * (NdotL * inv1mK + k), 0.0001);
    vec3 F = FresnelSchlickFast(max(dot(H, V), 0.0), F0);

    return (diffBase * (vec3(1.0) - F) + F * specScalar) * (NdotL * lc.a * atten) * lc.rgb;
}

void main() {
    float uvTiling = max(uClusterPsData[4].z, 0.01);
    vec4 texCol = texture(uTexture, vTexCoord * uvTiling);
    vec3 baseLin = texCol.rgb * texCol.rgb * uClusterPsData[3].rgb * vColor.rgb;
    float alpha = texCol.a * uClusterPsData[3].a * vColor.a;

    vec3 N = vNormal * inversesqrt(max(dot(vNormal, vNormal), 1e-6));
    vec3 toCam = uClusterPsData[0].xyz - vWorldPos;
    vec3 V = toCam * inversesqrt(max(dot(toCam, toCam), 1e-6));
    float NdotV = max(dot(N, V), 0.001);

    float rough = clamp(uClusterPsData[4].x, 0.06, 0.99);
    float metal = clamp(uClusterPsData[4].y, 0.0, 1.0);
    float a = rough * rough;
    float a2 = a * a;
    float a2m1 = a2 - 1.0;
    float rp1 = rough + 1.0;
    float k = (rp1 * rp1) * 0.125;
    float inv1mK = 1.0 - k;
    float specScale = (a2 * INV_PI) / (4.0 * max(NdotV * inv1mK + k, 0.001));

    vec3 F0 = mix(vec3(0.04), baseLin, metal);
    vec3 diffBase = baseLin * (1.0 - metal) * INV_PI;

    vec3 Ld = uClusterPsData[1].xyz * inversesqrt(max(dot(uClusterPsData[1].xyz, uClusterPsData[1].xyz), 1e-6));
    float NdotLd = max(dot(N, Ld), 0.0);
    vec3 colorOut = baseLin * uClusterPsData[4].w * (0.6 + 0.4 * N.y);
    if (NdotLd > 0.0) {
        vec3 Hd = (V + Ld) * inversesqrt(max(dot(V + Ld, V + Ld), 1e-6));
        float NdotHd = max(dot(N, Hd), 0.0);
        float dDen = NdotHd * NdotHd * a2m1 + 1.0;
        float dSpec = (specScale * NdotLd) / max((dDen * dDen) * (NdotLd * inv1mK + k), 0.0001);
        vec3 Fd = FresnelSchlickFast(max(dot(Hd, V), 0.0), F0);
        colorOut += (diffBase * (vec3(1.0) - Fd) + Fd * dSpec) * NdotLd * uClusterPsData[2].rgb;
    }

    float invW = 1.0 / max(vClipPos.w, 0.001);
    vec2 ndcXY = vClipPos.xy * invW;
    float cx = clamp(floor((ndcXY.x * 0.5 + 0.5) * 16.0), 0.0, 15.0);
    float cy = clamp(floor((ndcXY.y * 0.5 + 0.5) * 8.0), 0.0, 7.0);
    float cz = clamp(floor(log2(max(max(vLinearDepth, 0.001) * uClusterPsData[0].w, 1.0)) * uClusterPsData[1].w), 0.0, 15.0);
    float clusterIdx = (cz * 8.0 + cy) * 16.0 + cx;

    float row = floor(clusterIdx * 0.015625);
    float colPair = (clusterIdx - row * 64.0) * 2.0;
    float vCoord = (row + 0.5) * (1.0 / 32.0);
    vec4 g0 = floor(texture(uClusterGrid, vec2((colPair + 0.5) * (1.0 / 128.0), vCoord)) * 255.0 + 0.5);
    vec4 g1 = floor(texture(uClusterGrid, vec2((colPair + 1.5) * (1.0 / 128.0), vCoord)) * 255.0 + 0.5);

    bool linearHdr = (uClusterPsData[5].w > 1.5);
    float clusteredFlag = linearHdr ? (uClusterPsData[5].w - 2.0) : uClusterPsData[5].w;
    if (clusteredFlag <= 0.5) {
        g0 = vec4(0.0, 1.0, 2.0, 3.0);
        g1 = vec4(4.0, 5.0, 6.0, 7.0);
    }

    float lightCountInCluster = 0.0;
    if (g0.x < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g0.x, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g0.y < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g0.y, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g0.z < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g0.z, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g0.w < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g0.w, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g1.x < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g1.x, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g1.y < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g1.y, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g1.z < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g1.z, diffBase, F0, specScale, a2m1, k, inv1mK); }
    if (g1.w < 63.5) { lightCountInCluster += 1.0; colorOut += EvalClusterPoint(vWorldPos, N, V, g1.w, diffBase, F0, specScale, a2m1, k, inv1mK); }

    colorOut += uClusterPsData[5].rgb;
    vec3 mapped = linearHdr
        ? max(colorOut, vec3(0.0))
        : clamp((colorOut * (2.51 * colorOut + 0.03)) / (colorOut * (2.43 * colorOut + 0.59) + 0.14), 0.0, 1.0);

    if (uClusterPsData[2].w > 0.5) {
        float t = clamp(lightCountInCluster * 0.125, 0.0, 1.0);
        vec3 heat = mix(vec3(0.05, 0.18, 0.65), vec3(0.10, 0.92, 0.35), clamp(t * 2.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.22, 0.05), clamp((t - 0.5) * 2.0, 0.0, 1.0));
        mapped = mix(mapped * 0.35, heat, 0.75);
    }

    fragColor = vec4(mapped, alpha);
}
)";

constexpr const char* kSoftPartBatchVS = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aTexCoord;
layout(location = 4) in vec4 aInstPosRadius;
layout(location = 5) in vec4 aInstColorAlpha;
layout(location = 6) in vec4 aInstStretchSoft;

uniform vec4 uBatchVsData[6];

out vec2 vTexCoord;
out vec4 vColor;
out float vSoftRange;

void main() {
    vec3 center = aInstPosRadius.xyz;
    float rad = max(aInstPosRadius.w, 0.01);
    vec3 stretch = aInstStretchSoft.xyz;
    float stretchLenSq = dot(stretch, stretch);

    vec3 rightVec = uBatchVsData[4].xyz * rad;
    vec3 upVec = uBatchVsData[5].xyz * rad;
    if (stretchLenSq > 1e-4) {
        vec3 side = cross(stretch, cross(uBatchVsData[4].xyz, uBatchVsData[5].xyz));
        float sLenSq = dot(side, side);
        if (sLenSq > 1e-5) {
            rightVec = (side * inversesqrt(sLenSq)) * rad;
            upVec = stretch * 0.5;
        }
    }

    vec3 worldPos = center + rightVec * aPos.x + upVec * aPos.y;
    vTexCoord = aTexCoord;
    vColor = aInstColorAlpha;
    vSoftRange = aInstStretchSoft.w;

    gl_Position = uBatchVsData[0] * worldPos.x +
                  uBatchVsData[1] * worldPos.y +
                  uBatchVsData[2] * worldPos.z +
                  uBatchVsData[3];
}
)";

constexpr const char* kSoftPartBatchFS = R"(
#version 330 core
in vec2 vTexCoord;
in vec4 vColor;
in float vSoftRange;

uniform sampler2D uSceneDepth;
uniform vec4 uBatchPsData[2];

out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec2 p = vTexCoord * 2.0 - 1.0;
    float shape = 0.0;
    if (uBatchPsData[1].y > 0.5) {
        float xMask = clamp(1.0 - abs(p.x), 0.0, 1.0);
        float yMask = clamp(1.0 - p.y * p.y, 0.0, 1.0);
        shape = xMask * yMask;
    } else {
        float r2 = dot(p, p);
        if (r2 >= 1.0) discard;
        float t = 1.0 - r2;
        shape = t * t;
    }

    float fade = 1.0;
    float sr = abs(vSoftRange);
    if (uBatchPsData[1].x > 0.5 && sr > 0.01) {
        vec2 suv = clamp(gl_FragCoord.xy * uBatchPsData[0].zw, vec2(0.001), vec2(0.999));
        float nearZ = max(uBatchPsData[0].x, 0.05);
        float farZ = max(uBatchPsData[0].y, nearZ + 1.0);
        float sceneZ = LinearizeDepth(texture(uSceneDepth, suv).r, nearZ, farZ);
        float partZ = LinearizeDepth(gl_FragCoord.z, nearZ, farZ);
        fade = clamp((sceneZ - partZ) / sr, 0.0, 1.0);
        fade = fade * fade * (3.0 - 2.0 * fade);
    }

    float outA = clamp(shape * fade * vColor.a, 0.0, 1.0);
    if (outA < 0.005) discard;
    fragColor = vec4(vColor.rgb, outA);
}
)";

GLenum MapDepthFunc(uint8_t compare) noexcept {
    switch (compare) {
        case 1u:                 return GL_LESS_VAL;
        case RHI_COMPARE_EQUAL:  return GL_EQUAL_VAL;
        case RHI_COMPARE_LEQUAL: return GL_LEQUAL_VAL;
        case RHI_COMPARE_GEQUAL: return GL_GEQUAL_VAL;
        case RHI_COMPARE_ALWAYS: return GL_ALWAYS_VAL;
        default:                 return GL_LEQUAL_VAL;
    }
}

void ApplyGLBlendAndDepthState(bool depthTest,
                               bool depthWrite,
                               uint8_t depthCompare,
                               BlendMode blendMode,
                               bool backfaceCull,
                               bool frontfaceCull = false) noexcept {
    const auto& gl = GetFunctions();
    if (depthTest) {
        gl.Enable(GL_DEPTH_TEST_VAL);
        gl.DepthFunc(MapDepthFunc(depthCompare));
    } else {
        gl.Disable(GL_DEPTH_TEST_VAL);
    }
    gl.DepthMask(depthWrite ? GL_TRUE_VAL : GL_FALSE_VAL);

    if (frontfaceCull) {
        gl.Enable(GL_CULL_FACE_VAL);
        gl.CullFace(GL_FRONT_VAL);
        gl.FrontFace(GL_CCW_VAL);
    } else if (backfaceCull) {
        gl.Enable(GL_CULL_FACE_VAL);
        gl.CullFace(GL_BACK_VAL);
        gl.FrontFace(GL_CCW_VAL);
    } else {
        gl.Disable(GL_CULL_FACE_VAL);
    }

    if (blendMode == BlendMode::AlphaBlend) {
        gl.Enable(GL_BLEND_VAL);
        gl.BlendFunc(GL_SRC_ALPHA_VAL, GL_ONE_MINUS_SRC_ALPHA_VAL);
    } else if (blendMode == BlendMode::Additive) {
        gl.Enable(GL_BLEND_VAL);
        gl.BlendFunc(GL_SRC_ALPHA_VAL, GL_ONE_VAL);
    } else {
        gl.Disable(GL_BLEND_VAL);
    }
}

void BindTexture2DWithSampler(const GX2Texture* tex,
                              GLuint unit,
                              TextureFilterMode filterMode,
                              TextureWrapMode wrapMode,
                              TextureMipFilterMode mipMode) noexcept {
    const auto& gl = GetFunctions();
    gl.ActiveTexture(GL_TEXTURE0_VAL + unit);
    const GLuint texId = (tex && tex->glTextureId != 0u) ? tex->glTextureId : g_state.whiteFallbackTex;
    gl.BindTexture(GL_TEXTURE_2D_VAL, texId);

    if (tex && tex->glTextureId != 0u) {
        const bool isPoint = (filterMode == TextureFilterMode::Point);
        const bool hasMips = (tex->mipLevels > 1u) && (mipMode != TextureMipFilterMode::None);

        GLint minFilter = static_cast<GLint>(isPoint ? GL_NEAREST_VAL : GL_LINEAR_VAL);
        if (hasMips) {
            if (isPoint) {
                minFilter = static_cast<GLint>(GL_NEAREST_MIPMAP_NEAREST_VAL);
            } else {
                minFilter = static_cast<GLint>(
                    (mipMode == TextureMipFilterMode::Point) ? GL_NEAREST_MIPMAP_LINEAR_VAL
                                                             : GL_LINEAR_MIPMAP_LINEAR_VAL);
            }
        }
        const GLint magFilter = static_cast<GLint>(isPoint ? GL_NEAREST_VAL : GL_LINEAR_VAL);

        GLint wrap = static_cast<GLint>(GL_REPEAT_VAL);
        if (tex->isCubeAtlas || wrapMode == TextureWrapMode::Clamp) {
            wrap = static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL);
        } else if (wrapMode == TextureWrapMode::Mirror) {
            wrap = static_cast<GLint>(GL_MIRRORED_REPEAT_VAL);
        }

        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, minFilter);
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, magFilter);
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_S_VAL, wrap);
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_T_VAL, wrap);

        if (g_state.supportsAnisotropy && gl.TexParameterfv) {
            float desiredAniso = 1.0f;
            switch (filterMode) {
                case TextureFilterMode::Aniso2x:  desiredAniso = 2.0f; break;
                case TextureFilterMode::Aniso4x:  desiredAniso = 4.0f; break;
                case TextureFilterMode::Aniso8x:  desiredAniso = 8.0f; break;
                case TextureFilterMode::Aniso16x: desiredAniso = 16.0f; break;
                default:                          desiredAniso = 1.0f; break;
            }
            const float tierCap = static_cast<float>(std::clamp(g_state.tierMaxAnisotropy, 1u, 16u));
            const GLfloat effectiveAniso = std::clamp(desiredAniso, 1.0f, std::min(tierCap, g_state.hardwareMaxAnisotropy));
            gl.TexParameterfv(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAX_ANISOTROPY_EXT_VAL, &effectiveAniso);
        }
    }
    if (unit != 0u) {
        gl.ActiveTexture(GL_TEXTURE0_VAL);
    }
}

void BindStaticVertexAttributes(GLuint vboId, GLsizei stride) noexcept {
    const auto& gl = GetFunctions();
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vboId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.EnableVertexAttribArray(1u);
    gl.VertexAttribPointer(1u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, normal)));
    gl.EnableVertexAttribArray(2u);
    gl.VertexAttribPointer(2u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, texCoord)));
    gl.EnableVertexAttribArray(3u);
    gl.VertexAttribPointer(3u, 4, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, color)));
}

void UploadLightUniformsMesh(const LightBlockUBO& lights,
                             GLint dirLoc, GLint dirColLoc,
                             GLint ptCntLoc, GLint ptPosLoc, GLint ptColLoc,
                             GLint spPosLoc, GLint spDirLoc, GLint spColLoc, GLint spIntLoc,
                             GLint exPosLoc, GLint exDirLoc, GLint exColLoc, GLint exIntLoc,
                             uint32_t maxPointLights = 8u) noexcept {
    const auto& gl = GetFunctions();
    if (dirLoc >= 0)    gl.Uniform4fv(dirLoc, 1, lights.dirLightDir);
    if (dirColLoc >= 0) gl.Uniform4fv(dirColLoc, 1, lights.dirLightColor);
    const uint32_t cap = std::min<uint32_t>(maxPointLights, 8u);
    const GLint ptCount = static_cast<GLint>(std::min<uint32_t>(lights.activePointLights, cap));
    if (ptCntLoc >= 0)  gl.Uniform1i(ptCntLoc, ptCount);
    if (ptCount > 0) {
        if (ptPosLoc >= 0) gl.Uniform4fv(ptPosLoc, ptCount, &lights.pointLightPosRadius[0][0]);
        if (ptColLoc >= 0) gl.Uniform4fv(ptColLoc, ptCount, &lights.pointLightColorIntensity[0][0]);
    }
    if (spPosLoc >= 0) gl.Uniform4fv(spPosLoc, 1, lights.spotLightPosRange);
    if (spDirLoc >= 0) gl.Uniform4fv(spDirLoc, 1, lights.spotLightDirInner);
    if (spColLoc >= 0) gl.Uniform4fv(spColLoc, 1, lights.spotLightColorOuter);
    if (spIntLoc >= 0) gl.Uniform1f(spIntLoc, lights.spotLightIntensity);
    if (exPosLoc >= 0) gl.Uniform4fv(exPosLoc, 2, &lights.extraSpotPosRange[0][0]);
    if (exDirLoc >= 0) gl.Uniform4fv(exDirLoc, 2, &lights.extraSpotDirInner[0][0]);
    if (exColLoc >= 0) gl.Uniform4fv(exColLoc, 2, &lights.extraSpotColorOuter[0][0]);
    if (exIntLoc >= 0) gl.Uniform2f(exIntLoc, lights.extraSpotIntensity[0], lights.extraSpotIntensity[1]);
}

void DrawMeshInternal(const GX2RBuffer& vbo,
                      const GX2RBuffer& ibo,
                      uint32_t indexCount,
                      uint32_t vertexStride,
                      const Matrix4x4& modelMatrix,
                      const Matrix4x4& vpMatrix,
                      const Matrix4x4& shadowLightVP,
                      uint32_t shadowMode,
                      float shadowBias,
                      float shadowTexelSize,
                      float shadowMinLit,
                      float shaderTime,
                      const Point3D& camPos,
                      const GX2Texture* diffuseTex,
                      const GX2Texture* envCubeMap,
                      const MaterialPropertyBlock& mat,
                      uint32_t shadingMode,
                      bool use32BitIndices,
                      uint8_t depthCompare,
                      TextureFilterMode filterMode,
                      TextureWrapMode wrapMode,
                      TextureMipFilterMode mipMode,
                      uint32_t& drawCalls,
                      uint32_t& triangles,
                      const LightBlockUBO* overrideLights = nullptr,
                      uint32_t maxPointLights = 8u,
                      const SHProbeUniformBlock* shProbe = nullptr,
                      const GX2Texture* brdfLutTex = nullptr,
                      const Matrix4x4* shadowLightVP1 = nullptr,
                      bool csmEnabled = false,
                      float csmSplitDist = 25.0f,
                      float csmTexelSizeX = 1.0f / 1024.0f,
                      float csmTexelSizeY = 1.0f / 512.0f,
                      bool linearHdr = false,
                      float globalWetness = 0.0f) noexcept {
    if (!IsLoaded() || g_state.meshProgram == 0u || vbo.glBufferId == 0u || ibo.glBufferId == 0u ||
        indexCount == 0u || vertexStride < sizeof(MeshVertex)) {
        return;
    }

    const auto& gl = GetFunctions();
    gl.UseProgram(g_state.meshProgram);

    gl.UniformMatrix4fv(g_state.mModel, 1, GL_FALSE_VAL, modelMatrix.m);
    gl.UniformMatrix4fv(g_state.mViewProj, 1, GL_FALSE_VAL, vpMatrix.m);
    gl.UniformMatrix4fv(g_state.mLightVP, 1, GL_FALSE_VAL, shadowLightVP.m);
    if (g_state.mLightVP1 >= 0) {
        gl.UniformMatrix4fv(g_state.mLightVP1, 1, GL_FALSE_VAL, shadowLightVP1 ? shadowLightVP1->m : shadowLightVP.m);
    }
    gl.Uniform3f(g_state.mCamPos, camPos.x, camPos.y, camPos.z);

    gl.Uniform4fv(g_state.mAlbedoTint, 1, mat.ubo.albedoTint);
    const bool hasDiffuse = (diffuseTex != nullptr) && (diffuseTex->glTextureId != 0u);
    const bool hasEnv = (envCubeMap != nullptr) && (envCubeMap->glTextureId != 0u);
    const bool shadowActive = (shadowMode > 0u) && ShadowMapRendererGX2::Instance().IsReady() && (shadingMode <= 3u);

    gl.Uniform1i(g_state.mHasDiffuse, hasDiffuse ? 1 : 0);
    gl.Uniform1i(g_state.mDiffuseTex, 0);
    gl.Uniform1i(g_state.mHasEnv, hasEnv ? 1 : 0);
    gl.Uniform1i(g_state.mEnvTex, 1);
    gl.Uniform1i(g_state.mShadowTex, 2);
    if (g_state.mBrdfLut >= 0) gl.Uniform1i(g_state.mBrdfLut, 3);

    gl.Uniform1f(g_state.mUvTiling, (mat.ubo.pbrParams[2] > 0.001f) ? mat.ubo.pbrParams[2] : 1.0f);
    gl.Uniform1f(g_state.mAlphaCutout, (mat.blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f);
    gl.Uniform1f(g_state.mCustomParam, mat.ubo.pbrParams[3]);
    gl.Uniform1f(g_state.mShaderTime, shaderTime);
    gl.Uniform4fv(g_state.mMatParams, 1, mat.ubo.materialParams);
    gl.Uniform4f(g_state.mShadowParams,
                 shadowActive ? static_cast<float>(shadowMode) : 0.0f,
                 shadowBias, shadowTexelSize, shadowMinLit);
    if (g_state.mCsmParams >= 0) {
        gl.Uniform4f(g_state.mCsmParams,
                     (shadowActive && csmEnabled) ? 1.0f : 0.0f,
                     csmSplitDist * csmSplitDist,
                     csmTexelSizeX,
                     csmTexelSizeY);
    }
    gl.Uniform1f(g_state.mRoughness, mat.ubo.pbrParams[0]);
    gl.Uniform1f(g_state.mMetallic, mat.ubo.pbrParams[1]);
    gl.Uniform4fv(g_state.mEmissive, 1, mat.ubo.emissive);
    gl.Uniform1i(g_state.mShadingMode, static_cast<GLint>(shadingMode));
    if (g_state.mShData >= 0) {
        if (shProbe) {
            gl.Uniform4fv(g_state.mShData, 7, reinterpret_cast<const float*>(shProbe));
        } else {
            const float zeroSh[28]{};
            gl.Uniform4fv(g_state.mShData, 7, zeroSh);
        }
    }

    const LightBlockUBO& activeLights = overrideLights ? *overrideLights : MaterialRegistry::Instance().GetActiveLightBlock();
    if (g_state.mMaterialDomain >= 0) {
        gl.Uniform1i(g_state.mMaterialDomain, static_cast<GLint>(SelectSpecializedPBRDomain(mat.domain, shadingMode)));
    }
    if (g_state.mAdvPbrParams >= 0)    gl.Uniform4fv(g_state.mAdvPbrParams, 1, mat.ubo.advancedPbrParams);
    if (g_state.mPomSssParams >= 0)    gl.Uniform4fv(g_state.mPomSssParams, 1, mat.ubo.pomSssParams);
    if (g_state.mAreaLightPosRad >= 0) gl.Uniform4fv(g_state.mAreaLightPosRad, 1, activeLights.areaLightPosRadius);
    if (g_state.mAreaLightColInt >= 0) gl.Uniform4fv(g_state.mAreaLightColInt, 1, activeLights.areaLightColorIntensity);
    if (g_state.mLinearHdr >= 0)       gl.Uniform1f(g_state.mLinearHdr, linearHdr ? 1.0f : 0.0f);
    if (g_state.mGlobalWetness >= 0)   gl.Uniform1f(g_state.mGlobalWetness, globalWetness);

    UploadLightUniformsMesh(activeLights,
                            g_state.mDirLightDir, g_state.mDirLightColor,
                            g_state.mPointCount, g_state.mPointPosRad, g_state.mPointColInt,
                            g_state.mSpotPosRange, g_state.mSpotDirInner, g_state.mSpotColOuter, g_state.mSpotInt,
                            g_state.mExtraSpotPosRange, g_state.mExtraSpotDirInner, g_state.mExtraSpotColOuter, g_state.mExtraSpotInt,
                            maxPointLights);

    BindTexture2DWithSampler(hasDiffuse ? diffuseTex : nullptr, 0u, filterMode, wrapMode, mipMode);
    BindTexture2DWithSampler(hasEnv ? envCubeMap : nullptr, 1u,
                             TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    if (shadowActive) {
        ShadowMapRendererGX2::Instance().BindShadowMapRaw(2u, 2u);
    } else {
        BindTexture2DWithSampler(nullptr, 2u, TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    }
    BindTexture2DWithSampler(brdfLutTex, 3u, TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);

    const bool effectiveCull = (shadingMode == 6u) ? false : mat.backfaceCull;
    ApplyGLBlendAndDepthState(mat.depthTest, mat.depthWrite, depthCompare, mat.blendMode, effectiveCull);

    gl.BindVertexArray(g_state.staticVao);
    BindStaticVertexAttributes(vbo.glBufferId, static_cast<GLsizei>(vertexStride));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(indexCount),
                    use32BitIndices ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    drawCalls += 1u;
    triangles += indexCount / 3u;
}

} // namespace

ForwardRendererGX2& ForwardRendererGX2::Instance() noexcept {
    static ForwardRendererGX2 s_instance;
    return s_instance;
}

bool ForwardRendererGX2::Initialize() {
    if (m_initialized) return true;
    if (!IsLoaded() && !LoadFunctions()) {
        return false;
    }

    const auto& gl = GetFunctions();
    g_state.meshProgram  = LinkProgram(kMeshVS, kMeshFS);
    g_state.instProgram  = LinkProgram(kInstVS, kMeshFS);
    g_state.skelProgram  = LinkProgram(kSkinnedVS, kSkinnedFS);
    g_state.skyProgram      = LinkProgram(kSkyVS, kSkyFS);
    g_state.depthProgram    = LinkProgram(kDepthVS, kDepthFS);
    g_state.lightmapProgram = LinkProgram(kLightmapVS, kLightmapFS);
    g_state.atmoSkyProgram  = LinkProgram(kAtmoSkyVS, kAtmoSkyFS);
    g_state.softPartProgram = LinkProgram(kSoftParticleVS, kSoftParticleFS);
    g_state.softPartBatchProgram = LinkProgram(kSoftPartBatchVS, kSoftPartBatchFS);
    g_state.morphProgram    = LinkProgram(kMorphPBRVS, kMorphPBRFS);
    g_state.decalProgram    = LinkProgram(kDecalVS, kDecalFS);
    g_state.clusteredProgram = LinkProgram(kClusteredVS, kClusteredFS);

    if (g_state.meshProgram == 0u || g_state.instProgram == 0u ||
        g_state.skelProgram == 0u || g_state.skyProgram == 0u ||
        g_state.depthProgram == 0u || g_state.lightmapProgram == 0u ||
        g_state.atmoSkyProgram == 0u || g_state.softPartProgram == 0u ||
        g_state.morphProgram == 0u || g_state.decalProgram == 0u ||
        g_state.clusteredProgram == 0u) {
        Shutdown();
        return false;
    }

    const GLuint mp = g_state.meshProgram;
    g_state.mModel         = gl.GetUniformLocation(mp, "uModel");
    g_state.mViewProj      = gl.GetUniformLocation(mp, "uViewProj");
    g_state.mLightVP       = gl.GetUniformLocation(mp, "uLightVP");
    g_state.mLightVP1      = gl.GetUniformLocation(mp, "uLightVP1");
    g_state.mCamPos        = gl.GetUniformLocation(mp, "uCamPos");
    g_state.mAlbedoTint    = gl.GetUniformLocation(mp, "uAlbedoTint");
    g_state.mHasDiffuse    = gl.GetUniformLocation(mp, "uHasDiffuseTex");
    g_state.mDiffuseTex    = gl.GetUniformLocation(mp, "uDiffuseTex");
    g_state.mHasEnv        = gl.GetUniformLocation(mp, "uHasEnvTex");
    g_state.mEnvTex        = gl.GetUniformLocation(mp, "uEnvTex");
    g_state.mShadowTex     = gl.GetUniformLocation(mp, "uShadowMap");
    g_state.mBrdfLut       = gl.GetUniformLocation(mp, "uBrdfLUT");
    g_state.mUvTiling      = gl.GetUniformLocation(mp, "uUvTiling");
    g_state.mAlphaCutout   = gl.GetUniformLocation(mp, "uAlphaCutout");
    g_state.mCustomParam   = gl.GetUniformLocation(mp, "uCustomParam");
    g_state.mShaderTime    = gl.GetUniformLocation(mp, "uShaderTime");
    g_state.mMatParams     = gl.GetUniformLocation(mp, "uMatParams");
    g_state.mShadowParams  = gl.GetUniformLocation(mp, "uShadowParams");
    g_state.mCsmParams     = gl.GetUniformLocation(mp, "uCsmParams");
    g_state.mRoughness     = gl.GetUniformLocation(mp, "uRoughness");
    g_state.mMetallic      = gl.GetUniformLocation(mp, "uMetallic");
    g_state.mEmissive      = gl.GetUniformLocation(mp, "uEmissive");
    g_state.mShadingMode   = gl.GetUniformLocation(mp, "uShadingMode");
    g_state.mDirLightDir   = gl.GetUniformLocation(mp, "uDirLightDir");
    g_state.mDirLightColor = gl.GetUniformLocation(mp, "uDirLightColor");
    g_state.mPointCount    = gl.GetUniformLocation(mp, "uPointLightCount");
    g_state.mPointPosRad   = gl.GetUniformLocation(mp, "uPointLightPosRadius");
    g_state.mPointColInt   = gl.GetUniformLocation(mp, "uPointLightColorIntensity");
    g_state.mSpotPosRange  = gl.GetUniformLocation(mp, "uSpotPosRange");
    g_state.mSpotDirInner  = gl.GetUniformLocation(mp, "uSpotDirInner");
    g_state.mSpotColOuter  = gl.GetUniformLocation(mp, "uSpotColorOuter");
    g_state.mSpotInt       = gl.GetUniformLocation(mp, "uSpotIntensity");
    g_state.mExtraSpotPosRange = gl.GetUniformLocation(mp, "uExtraSpotPosRange");
    g_state.mExtraSpotDirInner = gl.GetUniformLocation(mp, "uExtraSpotDirInner");
    g_state.mExtraSpotColOuter = gl.GetUniformLocation(mp, "uExtraSpotColorOuter");
    g_state.mExtraSpotInt      = gl.GetUniformLocation(mp, "uExtraSpotIntensity");
    g_state.mShData        = gl.GetUniformLocation(mp, "uShData");
    g_state.mMaterialDomain = gl.GetUniformLocation(mp, "uMaterialDomain");
    g_state.mAdvPbrParams  = gl.GetUniformLocation(mp, "uAdvPbrParams");
    g_state.mPomSssParams  = gl.GetUniformLocation(mp, "uPomSssParams");
    g_state.mAreaLightPosRad = gl.GetUniformLocation(mp, "uAreaLightPosRad");
    g_state.mAreaLightColInt = gl.GetUniformLocation(mp, "uAreaLightColInt");
    g_state.mLinearHdr       = gl.GetUniformLocation(mp, "uLinearHdr");
    g_state.mGlobalWetness   = gl.GetUniformLocation(mp, "uGlobalWetness");

    const GLuint ip = g_state.instProgram;
    g_state.iViewProj      = gl.GetUniformLocation(ip, "uViewProj");
    g_state.iLightVP       = gl.GetUniformLocation(ip, "uLightVP");
    g_state.iLightVP1      = gl.GetUniformLocation(ip, "uLightVP1");
    g_state.iCamPos        = gl.GetUniformLocation(ip, "uCamPos");
    g_state.iAlbedoTint    = gl.GetUniformLocation(ip, "uAlbedoTint");
    g_state.iHasDiffuse    = gl.GetUniformLocation(ip, "uHasDiffuseTex");
    g_state.iDiffuseTex    = gl.GetUniformLocation(ip, "uDiffuseTex");
    g_state.iHasEnv        = gl.GetUniformLocation(ip, "uHasEnvTex");
    g_state.iEnvTex        = gl.GetUniformLocation(ip, "uEnvTex");
    g_state.iShadowTex     = gl.GetUniformLocation(ip, "uShadowMap");
    g_state.iBrdfLut       = gl.GetUniformLocation(ip, "uBrdfLUT");
    g_state.iUvTiling      = gl.GetUniformLocation(ip, "uUvTiling");
    g_state.iAlphaCutout   = gl.GetUniformLocation(ip, "uAlphaCutout");
    g_state.iCustomParam   = gl.GetUniformLocation(ip, "uCustomParam");
    g_state.iShaderTime    = gl.GetUniformLocation(ip, "uShaderTime");
    g_state.iMatParams     = gl.GetUniformLocation(ip, "uMatParams");
    g_state.iShadowParams  = gl.GetUniformLocation(ip, "uShadowParams");
    g_state.iCsmParams     = gl.GetUniformLocation(ip, "uCsmParams");
    g_state.iRoughness     = gl.GetUniformLocation(ip, "uRoughness");
    g_state.iMetallic      = gl.GetUniformLocation(ip, "uMetallic");
    g_state.iEmissive      = gl.GetUniformLocation(ip, "uEmissive");
    g_state.iShadingMode   = gl.GetUniformLocation(ip, "uShadingMode");
    g_state.iDirLightDir   = gl.GetUniformLocation(ip, "uDirLightDir");
    g_state.iDirLightColor = gl.GetUniformLocation(ip, "uDirLightColor");
    g_state.iPointCount    = gl.GetUniformLocation(ip, "uPointLightCount");
    g_state.iPointPosRad   = gl.GetUniformLocation(ip, "uPointLightPosRadius");
    g_state.iPointColInt   = gl.GetUniformLocation(ip, "uPointLightColorIntensity");
    g_state.iSpotPosRange  = gl.GetUniformLocation(ip, "uSpotPosRange");
    g_state.iSpotDirInner  = gl.GetUniformLocation(ip, "uSpotDirInner");
    g_state.iSpotColOuter  = gl.GetUniformLocation(ip, "uSpotColorOuter");
    g_state.iSpotInt       = gl.GetUniformLocation(ip, "uSpotIntensity");
    g_state.iExtraSpotPosRange = gl.GetUniformLocation(ip, "uExtraSpotPosRange");
    g_state.iExtraSpotDirInner = gl.GetUniformLocation(ip, "uExtraSpotDirInner");
    g_state.iExtraSpotColOuter = gl.GetUniformLocation(ip, "uExtraSpotColorOuter");
    g_state.iExtraSpotInt      = gl.GetUniformLocation(ip, "uExtraSpotIntensity");
    g_state.iShData        = gl.GetUniformLocation(ip, "uShData");
    g_state.iMaterialDomain = gl.GetUniformLocation(ip, "uMaterialDomain");
    g_state.iAdvPbrParams  = gl.GetUniformLocation(ip, "uAdvPbrParams");
    g_state.iPomSssParams  = gl.GetUniformLocation(ip, "uPomSssParams");
    g_state.iAreaLightPosRad = gl.GetUniformLocation(ip, "uAreaLightPosRad");
    g_state.iAreaLightColInt = gl.GetUniformLocation(ip, "uAreaLightColInt");
    g_state.iLinearHdr       = gl.GetUniformLocation(ip, "uLinearHdr");
    g_state.iGlobalWetness   = gl.GetUniformLocation(ip, "uGlobalWetness");

    const GLuint sp = g_state.skelProgram;
    g_state.sModel         = gl.GetUniformLocation(sp, "uModel");
    g_state.sViewProj      = gl.GetUniformLocation(sp, "uViewProj");
    g_state.sCamPos        = gl.GetUniformLocation(sp, "uCamPos");
    g_state.sBones         = gl.GetUniformLocation(sp, "uBones");
    g_state.sBoneCount     = gl.GetUniformLocation(sp, "uBoneCount");
    g_state.sHasDiffuse    = gl.GetUniformLocation(sp, "uHasDiffuseTex");
    g_state.sDiffuseTex    = gl.GetUniformLocation(sp, "uDiffuseTex");
    g_state.sClayMode      = gl.GetUniformLocation(sp, "uClayMode");
    g_state.sReflection    = gl.GetUniformLocation(sp, "uReflection");
    g_state.sDirLightDir   = gl.GetUniformLocation(sp, "uDirLightDir");
    g_state.sDirLightColor = gl.GetUniformLocation(sp, "uDirLightColor");

    const GLuint kp = g_state.skyProgram;
    g_state.kSkyVP         = gl.GetUniformLocation(kp, "uSkyViewProj");
    g_state.kSkyTex        = gl.GetUniformLocation(kp, "uSkyTex");
    g_state.kIsCubeAtlas   = gl.GetUniformLocation(kp, "uIsCubeAtlas");

    g_state.dModel         = gl.GetUniformLocation(g_state.depthProgram, "uModel");
    g_state.dViewProj      = gl.GetUniformLocation(g_state.depthProgram, "uViewProj");

    const GLuint lmp = g_state.lightmapProgram;
    g_state.lmModel         = gl.GetUniformLocation(lmp, "uModel");
    g_state.lmViewProj      = gl.GetUniformLocation(lmp, "uViewProj");
    g_state.lmCamPos        = gl.GetUniformLocation(lmp, "uCamPos");
    g_state.lmAlbedoTint    = gl.GetUniformLocation(lmp, "uAlbedoTint");
    g_state.lmHasDiffuse    = gl.GetUniformLocation(lmp, "uHasDiffuseTex");
    g_state.lmDiffuseTex    = gl.GetUniformLocation(lmp, "uDiffuseTex");
    g_state.lmHasEnv        = gl.GetUniformLocation(lmp, "uHasEnvTex");
    g_state.lmEnvTex        = gl.GetUniformLocation(lmp, "uEnvTex");
    g_state.lmBrdfLut       = gl.GetUniformLocation(lmp, "uBrdfLUT");
    g_state.lmLightmapTex   = gl.GetUniformLocation(lmp, "uLightmapTex");
    g_state.lmUvTiling      = gl.GetUniformLocation(lmp, "uUvTiling");
    g_state.lmAlphaCutout   = gl.GetUniformLocation(lmp, "uAlphaCutout");
    g_state.lmMatParams     = gl.GetUniformLocation(lmp, "uMatParams");
    g_state.lmRoughness     = gl.GetUniformLocation(lmp, "uRoughness");
    g_state.lmMetallic      = gl.GetUniformLocation(lmp, "uMetallic");
    g_state.lmEmissive      = gl.GetUniformLocation(lmp, "uEmissive");
    g_state.lmDirLightDir   = gl.GetUniformLocation(lmp, "uDirLightDir");
    g_state.lmDirLightColor = gl.GetUniformLocation(lmp, "uDirLightColor");

    g_state.aSkyVP          = gl.GetUniformLocation(g_state.atmoSkyProgram, "uVP");
    g_state.aAtmoData       = gl.GetUniformLocation(g_state.atmoSkyProgram, "uAtmoData");

    g_state.spMVP           = gl.GetUniformLocation(g_state.softPartProgram, "uMVP");
    g_state.spTex           = gl.GetUniformLocation(g_state.softPartProgram, "uTexture");
    g_state.spDepthTex      = gl.GetUniformLocation(g_state.softPartProgram, "uSceneDepth");
    g_state.spData          = gl.GetUniformLocation(g_state.softPartProgram, "uSoftData");

    if (g_state.softPartBatchProgram != 0u) {
        g_state.spbVsData   = gl.GetUniformLocation(g_state.softPartBatchProgram, "uBatchVsData");
        g_state.spbPsData   = gl.GetUniformLocation(g_state.softPartBatchProgram, "uBatchPsData");
        g_state.spbDepthTex = gl.GetUniformLocation(g_state.softPartBatchProgram, "uSceneDepth");
    }

    g_state.mpVsData        = gl.GetUniformLocation(g_state.morphProgram, "uMorphVsData");
    g_state.mpPsData        = gl.GetUniformLocation(g_state.morphProgram, "uMorphPsData");
    g_state.mpTex           = gl.GetUniformLocation(g_state.morphProgram, "uTexture");

    g_state.dcVsData        = gl.GetUniformLocation(g_state.decalProgram, "uDecalVsData");
    g_state.dcPsData        = gl.GetUniformLocation(g_state.decalProgram, "uDecalPsData");
    g_state.dcTex           = gl.GetUniformLocation(g_state.decalProgram, "uTexture");
    g_state.dcDepthTex      = gl.GetUniformLocation(g_state.decalProgram, "uSceneDepth");

    g_state.clVsData        = gl.GetUniformLocation(g_state.clusteredProgram, "uClusterVsData");
    g_state.clPsData        = gl.GetUniformLocation(g_state.clusteredProgram, "uClusterPsData");
    g_state.clTex           = gl.GetUniformLocation(g_state.clusteredProgram, "uTexture");
    g_state.clGridTex       = gl.GetUniformLocation(g_state.clusteredProgram, "uClusterGrid");
    g_state.clLightTex      = gl.GetUniformLocation(g_state.clusteredProgram, "uLightData");

    gl.GenVertexArrays(1, &g_state.staticVao);
    gl.GenVertexArrays(1, &g_state.instVao);
    gl.GenVertexArrays(1, &g_state.skinnedVao);
    gl.GenVertexArrays(1, &g_state.skyVao);
    gl.GenVertexArrays(1, &g_state.depthVao);
    gl.GenVertexArrays(1, &g_state.lightmapVao);
    gl.GenVertexArrays(1, &g_state.atmoSkyVao);
    gl.GenVertexArrays(1, &g_state.softPartVao);
    gl.GenVertexArrays(1, &g_state.softPartBatchVao);
    gl.GenVertexArrays(1, &g_state.morphVao);
    gl.GenVertexArrays(1, &g_state.decalVao);
    gl.GenVertexArrays(1, &g_state.clusteredVao);
    gl.GenBuffers(1, &g_state.instanceVbo);
    gl.GenBuffers(1, &g_state.softPartBatchVbo);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, g_state.softPartBatchVbo);
    gl.BufferData(GL_ARRAY_BUFFER_VAL,
                  static_cast<GLsizeiptr>(MAX_PARTICLE_BATCH * sizeof(Graphics::SoftParticleInstance)),
                  nullptr,
                  GL_DYNAMIC_DRAW_VAL);

    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, g_state.instanceVbo);
    gl.BufferData(GL_ARRAY_BUFFER_VAL,
                  static_cast<GLsizeiptr>(MAX_INSTANCES_PER_DRAW * sizeof(Matrix4x4)),
                  nullptr,
                  GL_DYNAMIC_DRAW_VAL);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, 0u);

    static constexpr uint8_t kWhite[4] = {255u, 255u, 255u, 255u};
    gl.GenTextures(1, &g_state.whiteFallbackTex);
    gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.whiteFallbackTex);
    if (gl.PixelStorei) gl.PixelStorei(GL_UNPACK_ALIGNMENT_VAL, 1);
    gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_RGBA8_VAL),
                  1, 1, 0, GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, kWhite);
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);

    gl.GenTextures(1, &g_state.clusterGridTex);
    gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterGridTex);
    if (gl.PixelStorei) gl.PixelStorei(GL_UNPACK_ALIGNMENT_VAL, 1);
    gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_RGBA8_VAL),
                  ClusteredLightCuller::GRID_TEX_WIDTH, ClusteredLightCuller::GRID_TEX_HEIGHT,
                  0, GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, nullptr);
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_S_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_T_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));

    gl.GenTextures(1, &g_state.clusterLightTex);
    gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterLightTex);
    gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_RGBA8_VAL),
                  ClusteredLightCuller::LIGHT_TEX_WIDTH, ClusteredLightCuller::LIGHT_TEX_HEIGHT,
                  0, GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, nullptr);
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_S_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));
    gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_T_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    g_state.uploadedClusterGen = 0u;
    g_state.uploadedClusterPtr = nullptr;

    g_state.supportsAnisotropy = false;
    g_state.hardwareMaxAnisotropy = 1.0f;
    if (gl.GetFloatv && gl.TexParameterfv) {
        if (gl.GetError) {
            while (gl.GetError() != 0u) {}
        }
        GLfloat maxAniso = 1.0f;
        gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT_VAL, &maxAniso);
        const GLenum err = gl.GetError ? gl.GetError() : 0u;
        if (err == 0u && maxAniso >= 1.0f && maxAniso <= 64.0f) {
            g_state.supportsAnisotropy = true;
            g_state.hardwareMaxAnisotropy = maxAniso;
        }
    }

    ApplyTierBudget(EngineConfig::Instance().graphics.GetActiveTierProfile());
    ApplyTextureFilterMode(EngineConfig::Instance().graphics.textureFilter);
    m_brdfLutCreated = Graphics::TextureLoaderGX2::CreateProceduralBRDFLUT(m_brdfLutTex, 64u, 64u, "Forward_BRDFLUT");
    m_initialized = true;
    return true;
}

void ForwardRendererGX2::Shutdown() {
    if (m_brdfLutCreated) {
        Graphics::TextureLoaderGX2::DestroyTexture(m_brdfLutTex);
        m_brdfLutCreated = false;
    }
    if (IsLoaded()) {
        const auto& gl = GetFunctions();
        if (gl.DeleteTextures && g_state.softDepthTex != 0u) {
            gl.DeleteTextures(1, &g_state.softDepthTex);
        }
        if (gl.DeleteFramebuffers && g_state.softDepthFbo != 0u) {
            gl.DeleteFramebuffers(1, &g_state.softDepthFbo);
        }
        if (gl.DeleteTextures && g_state.whiteFallbackTex != 0u) {
            gl.DeleteTextures(1, &g_state.whiteFallbackTex);
        }
        if (gl.DeleteTextures && g_state.clusterGridTex != 0u) {
            gl.DeleteTextures(1, &g_state.clusterGridTex);
        }
        if (gl.DeleteTextures && g_state.clusterLightTex != 0u) {
            gl.DeleteTextures(1, &g_state.clusterLightTex);
        }
        if (gl.DeleteBuffers && g_state.instanceVbo != 0u) {
            gl.DeleteBuffers(1, &g_state.instanceVbo);
        }
        if (gl.DeleteBuffers && g_state.softPartBatchVbo != 0u) {
            gl.DeleteBuffers(1, &g_state.softPartBatchVbo);
        }
        if (gl.DeleteVertexArrays) {
            if (g_state.staticVao != 0u)  gl.DeleteVertexArrays(1, &g_state.staticVao);
            if (g_state.instVao != 0u)    gl.DeleteVertexArrays(1, &g_state.instVao);
            if (g_state.skinnedVao != 0u) gl.DeleteVertexArrays(1, &g_state.skinnedVao);
            if (g_state.skyVao != 0u)      gl.DeleteVertexArrays(1, &g_state.skyVao);
            if (g_state.depthVao != 0u)    gl.DeleteVertexArrays(1, &g_state.depthVao);
            if (g_state.lightmapVao != 0u) gl.DeleteVertexArrays(1, &g_state.lightmapVao);
            if (g_state.atmoSkyVao != 0u)  gl.DeleteVertexArrays(1, &g_state.atmoSkyVao);
            if (g_state.softPartVao != 0u) gl.DeleteVertexArrays(1, &g_state.softPartVao);
            if (g_state.softPartBatchVao != 0u) gl.DeleteVertexArrays(1, &g_state.softPartBatchVao);
            if (g_state.morphVao != 0u)     gl.DeleteVertexArrays(1, &g_state.morphVao);
            if (g_state.decalVao != 0u)     gl.DeleteVertexArrays(1, &g_state.decalVao);
            if (g_state.clusteredVao != 0u) gl.DeleteVertexArrays(1, &g_state.clusteredVao);
        }
        if (gl.DeleteProgram) {
            if (g_state.meshProgram != 0u)     gl.DeleteProgram(g_state.meshProgram);
            if (g_state.instProgram != 0u)     gl.DeleteProgram(g_state.instProgram);
            if (g_state.skelProgram != 0u)     gl.DeleteProgram(g_state.skelProgram);
            if (g_state.skyProgram != 0u)      gl.DeleteProgram(g_state.skyProgram);
            if (g_state.depthProgram != 0u)    gl.DeleteProgram(g_state.depthProgram);
            if (g_state.lightmapProgram != 0u) gl.DeleteProgram(g_state.lightmapProgram);
            if (g_state.atmoSkyProgram != 0u)  gl.DeleteProgram(g_state.atmoSkyProgram);
            if (g_state.softPartProgram != 0u) gl.DeleteProgram(g_state.softPartProgram);
            if (g_state.softPartBatchProgram != 0u) gl.DeleteProgram(g_state.softPartBatchProgram);
            if (g_state.morphProgram != 0u)    gl.DeleteProgram(g_state.morphProgram);
            if (g_state.decalProgram != 0u)    gl.DeleteProgram(g_state.decalProgram);
            if (g_state.clusteredProgram != 0u) gl.DeleteProgram(g_state.clusteredProgram);
        }
    }
    g_state = GLRendererState{};
    m_activeClusteredCuller = nullptr;
    m_renderQueue.Clear();
    m_initialized = false;
}

void ForwardRendererGX2::BeginFrame(const Point3D& camPos, const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) {
    m_camPos = camPos;
    m_viewMatrix = viewMatrix;
    m_projMatrix = projMatrix;
    m_vpMatrix = projMatrix * viewMatrix;
    m_activeFrustum.ExtractFromViewProj(m_vpMatrix);
    m_frustumCulledCount = 0u;
    m_autoBatchedDraws = 0u;
    m_depthPrePassEnabled = false;
    m_drawCallsCount = 0u;
    m_trianglesCount = 0u;
    m_instancedDrawCalls = 0u;
    m_instancedCount = 0u;
    m_shadowMode = 0u;
    m_csmEnabled = false;
    m_activeClusteredCuller = nullptr;
    ClearActiveSHProbe();
    g_state.inDepthPrePass = false;
    m_renderQueue.Clear();

    if (!m_initialized) {
        (void)Initialize();
    }
    if (IsLoaded()) {
        const auto& gl = GetFunctions();
        gl.ColorMask(GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL);
        gl.Enable(GL_DEPTH_TEST_VAL);
        gl.DepthMask(GL_TRUE_VAL);
        gl.DepthFunc(GL_LEQUAL_VAL);
        gl.Disable(GL_BLEND_VAL);
    }
}

void ForwardRendererGX2::SubmitStaticMeshPBR(const StaticMesh& mesh,
                                             const Matrix4x4& modelMatrix,
                                             const MaterialPropertyBlock& material,
                                             uint32_t shadingMode) {
    if (!m_initialized || !mesh.IsLoaded()) {
        return;
    }
    if (m_frustumCullingEnabled && shadingMode != 6u &&
        !IsMeshVisibleInFrustum(mesh, modelMatrix, m_activeFrustum)) {
        ++m_frustumCulledCount;
        return;
    }
    if (!m_renderQueue.Submit(mesh, modelMatrix, material, shadingMode, m_camPos)) {
        FlushRenderQueue();
        (void)m_renderQueue.Submit(mesh, modelMatrix, material, shadingMode, m_camPos);
    }
}

void ForwardRendererGX2::FlushRenderQueue() {
    if (m_renderQueue.GetCount() == 0u) {
        return;
    }
    NELEO_PROFILE_SCOPE(ProfileZone::QueueFlush);
    m_renderQueue.Sort();
    const uint32_t count = m_renderQueue.GetCount();

    uint32_t prePassedOpaques = 0u;
    if (m_depthPrePassEnabled && g_state.depthProgram != 0u) {
        uint32_t opaqueCount = 0u;
        while (opaqueCount < count) {
            const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(opaqueCount);
            const bool isCutout = (cmd.material.blendMode == BlendMode::AlphaCutout) ||
                                  (cmd.shadingMode == 7u && cmd.material.materialParams[0] > 0.5f);
            if (cmd.material.blendMode != BlendMode::Opaque || isCutout || !cmd.material.depthWrite || !cmd.material.depthTest) {
                break;
            }
            ++opaqueCount;
        }
        if (opaqueCount >= 2u) {
            NELEO_PROFILE_SCOPE(ProfileZone::DepthPrePass);
            BeginDepthPrePass();
            for (uint32_t i = 0u; i < opaqueCount; ++i) {
                const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(i);
                if (cmd.mesh != nullptr && cmd.mesh->GetVBO() && cmd.mesh->GetIBO()) {
                    const bool use32 = (cmd.mesh->GetHeader().indexFormat == 1u);
                    RenderDepthPrePassBuffers(*const_cast<GX2RBuffer*>(cmd.mesh->GetVBO()),
                                              *const_cast<GX2RBuffer*>(cmd.mesh->GetIBO()),
                                              cmd.mesh->GetIndexCount(),
                                              cmd.mesh->GetHeader().vertexStride,
                                              cmd.modelMatrix,
                                              use32);
                }
            }
            EndDepthPrePass();
            prePassedOpaques = opaqueCount;
        }
    }

    const LightBlockUBO& activeLights = MaterialRegistry::Instance().GetActiveLightBlock();
    const bool canAutoBatch = m_autoBatchingEnabled && (m_shadowMode == 0u) &&
                              (activeLights.activePointLights == 0u) &&
                              (activeLights.spotLightIntensity <= 0.01f) &&
                              (activeLights.extraSpotIntensity[0] <= 0.01f) &&
                              (activeLights.extraSpotIntensity[1] <= 0.01f) &&
                              (activeLights.areaLightColorIntensity[3] <= 0.01f);
    constexpr uint32_t kAutoBatchMinRun = 4u;
    constexpr uint32_t kAutoBatchMaxRun = 64u;
    Matrix4x4 batchMatrices[kAutoBatchMaxRun];

    MaterialPropertyBlock matBlock{};
    for (uint32_t i = 0u; i < count; ) {
        const RenderCommandPBR& cmd = m_renderQueue.GetSortedCommand(i);
        if (cmd.mesh == nullptr) {
            ++i;
            continue;
        }
        cmd.material.ToBlock(matBlock);
        if (i < prePassedOpaques) {
            matBlock.depthWrite = false;
        }

        const ProfileZone itemZone = (cmd.shadingMode >= 4u && cmd.shadingMode <= 6u)
            ? ProfileZone::SkyboxWater
            : ProfileZone::OpaquePBR;
        NELEO_PROFILE_SCOPE(itemZone);

        if (canAutoBatch) {
            const uint32_t maxRun = (i < prePassedOpaques)
                ? std::min(kAutoBatchMaxRun, prePassedOpaques - i)
                : kAutoBatchMaxRun;
            const uint32_t runLen = m_renderQueue.FindAutoBatchRun(i, batchMatrices, maxRun);
            if (runLen >= kAutoBatchMinRun) {
                RenderStaticMeshInstanced(*cmd.mesh,
                                          batchMatrices,
                                          runLen,
                                          static_cast<GX2Texture*>(matBlock.diffuseTexture),
                                          static_cast<GX2Texture*>(matBlock.envCubeMap),
                                          &matBlock,
                                          true);
                m_autoBatchedDraws += runLen;
                i += runLen;
                continue;
            }
        }

        RenderStaticMeshPBR(*cmd.mesh, cmd.modelMatrix, matBlock, cmd.shadingMode);
        ++i;
    }
    m_renderQueue.Clear();
}

void ForwardRendererGX2::EndFrame() {
    FlushRenderQueue();
    if (!IsLoaded()) return;
    const auto& gl = GetFunctions();
    gl.ActiveTexture(GL_TEXTURE0_VAL + 4u);
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL_TEXTURE3_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL_TEXTURE2_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL_TEXTURE1_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    gl.ActiveTexture(GL_TEXTURE0_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);
    gl.BindVertexArray(0u);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, 0u);
    gl.UseProgram(0u);
    gl.ColorMask(GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL);
    gl.DepthMask(GL_TRUE_VAL);
    gl.DepthFunc(GL_LESS_VAL);
    gl.Disable(GL_SCISSOR_TEST_VAL);
    gl.Disable(GL_CULL_FACE_VAL);
    gl.Disable(GL_BLEND_VAL);
}

void ForwardRendererGX2::RenderSkydome(StaticMesh& skydomeMesh, GX2Texture* skyTexture) {
    if (!m_initialized || !IsLoaded() || !skydomeMesh.IsLoaded() || !skyTexture ||
        !skydomeMesh.GetVBO() || !skydomeMesh.GetIBO() || skydomeMesh.GetIndexCount() == 0u) {
        return;
    }
    NELEO_PROFILE_SCOPE(ProfileZone::SkyboxWater);

    const GX2RBuffer& vbo = *skydomeMesh.GetVBO();
    const GX2RBuffer& ibo = *skydomeMesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u || g_state.skyProgram == 0u) {
        return;
    }

    const auto& gl = GetFunctions();
    Matrix4x4 skyView = m_viewMatrix;
    skyView.m[12] = 0.0f;
    skyView.m[13] = 0.0f;
    skyView.m[14] = 0.0f;
    const Matrix4x4 skyVP = m_projMatrix * skyView;

    gl.UseProgram(g_state.skyProgram);
    gl.UniformMatrix4fv(g_state.kSkyVP, 1, GL_FALSE_VAL, skyVP.m);
    gl.Uniform1i(g_state.kSkyTex, 0);
    gl.Uniform1i(g_state.kIsCubeAtlas, skyTexture->isCubeAtlas ? 1 : 0);

    BindTexture2DWithSampler(skyTexture, 0u, TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false);

    gl.BindVertexArray(g_state.skyVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    const GLsizei stride = static_cast<GLsizei>(skydomeMesh.GetHeader().vertexStride);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.EnableVertexAttribArray(2u);
    gl.VertexAttribPointer(2u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, texCoord)));

    const bool isU32 = (skydomeMesh.GetHeader().indexFormat == 1u);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(skydomeMesh.GetIndexCount()),
                    isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += skydomeMesh.GetIndexCount() / 3u;
}

bool ForwardRendererGX2::IsAtmosphericSkyReady() const noexcept {
    return m_initialized && (g_state.atmoSkyProgram != 0u) && (g_state.atmoSkyVao != 0u);
}

bool ForwardRendererGX2::IsSoftParticleReady() const noexcept {
    return m_initialized && (g_state.softPartProgram != 0u) && (g_state.softPartVao != 0u);
}

bool ForwardRendererGX2::IsMorphTargetReady() const noexcept {
    return m_initialized && (g_state.morphProgram != 0u) && (g_state.morphVao != 0u);
}

void ForwardRendererGX2::RenderMorphTargetMesh(const MorphTargetMesh& mesh,
                                               const Matrix4x4& modelMatrix,
                                               const MaterialPropertyBlock& material) {
    const StaticMesh& base = mesh.GetBaseMesh();
    if (!m_initialized || !IsLoaded() || !mesh.IsLoaded() ||
        !base.GetVBO() || !base.GetIBO() || !mesh.GetDeltaVBO() ||
        base.GetIndexCount() == 0u || g_state.morphProgram == 0u || g_state.morphVao == 0u) {
        return;
    }

    const GX2RBuffer& baseVbo = *base.GetVBO();
    const GX2RBuffer& deltaVbo = *mesh.GetDeltaVBO();
    const GX2RBuffer& ibo = *base.GetIBO();
    if (baseVbo.glBufferId == 0u || deltaVbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    const auto& gl = GetFunctions();
    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    float vsUniforms[36]{};
    std::memcpy(&vsUniforms[0], mvp.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[32], mesh.GetWeights(), 4u * sizeof(float));

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const GX2Texture* tex = static_cast<const GX2Texture*>(material.diffuseTexture);
    const bool hasTex = (tex != nullptr) && (tex->glTextureId != 0u);
    const float psData[24] = {
        m_camPos.x, m_camPos.y, m_camPos.z, std::clamp(material.ubo.pbrParams[0], 0.06f, 1.0f),
        lights.dirLightDir[0], lights.dirLightDir[1], lights.dirLightDir[2], std::clamp(material.ubo.pbrParams[1], 0.0f, 1.0f),
        lights.dirLightColor[0], lights.dirLightColor[1], lights.dirLightColor[2], lights.dirLightColor[3],
        material.ubo.albedoTint[0], material.ubo.albedoTint[1], material.ubo.albedoTint[2], hasTex ? 1.0f : 0.0f,
        std::max(material.ubo.materialParams[3], 0.25f), std::max(material.ubo.pbrParams[2], 1.0f), 0.0f, 0.0f,
        material.ubo.emissive[0], material.ubo.emissive[1], material.ubo.emissive[2], 0.0f
    };

    gl.UseProgram(g_state.morphProgram);
    if (g_state.mpVsData >= 0) gl.Uniform4fv(g_state.mpVsData, 9, vsUniforms);
    if (g_state.mpPsData >= 0) gl.Uniform4fv(g_state.mpPsData, 6, psData);
    if (g_state.mpTex >= 0) gl.Uniform1i(g_state.mpTex, 0);

    BindTexture2DWithSampler(hasTex ? tex : nullptr, 0u, m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode);
    ApplyGLBlendAndDepthState(material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL, material.blendMode, material.backfaceCull);

    gl.BindVertexArray(g_state.morphVao);
    BindStaticVertexAttributes(baseVbo.glBufferId, static_cast<GLsizei>(base.GetHeader().vertexStride));

    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, deltaVbo.glBufferId);
    const GLsizei deltaStride = static_cast<GLsizei>(sizeof(MorphDeltaVertex));
    for (uint32_t t = 0u; t < MAX_MORPH_TARGETS; ++t) {
        gl.EnableVertexAttribArray(4u + t);
        gl.VertexAttribPointer(4u + t, 3, GL_FLOAT_VAL, GL_FALSE_VAL, deltaStride,
                               reinterpret_cast<const void*>(offsetof(MorphDeltaVertex, deltaPos) + t * 3u * sizeof(float)));
        gl.EnableVertexAttribArray(8u + t);
        gl.VertexAttribPointer(8u + t, 3, GL_FLOAT_VAL, GL_FALSE_VAL, deltaStride,
                               reinterpret_cast<const void*>(offsetof(MorphDeltaVertex, deltaNormal) + t * 3u * sizeof(float)));
    }

    const bool isU32 = (base.GetHeader().indexFormat == 1u);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(base.GetIndexCount()),
                    isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += base.GetIndexCount() / 3u;
}

bool ForwardRendererGX2::IsDecalShaderReady() const noexcept {
    return m_initialized && (g_state.decalProgram != 0u) && (g_state.decalVao != 0u);
}

void ForwardRendererGX2::RenderProjectedDecal(const StaticMesh& unitCubeMesh,
                                              const ProjectedDecal& decal,
                                              GX2Texture* sceneDepthTex,
                                              uint32_t viewportWidth,
                                              uint32_t viewportHeight) {
    if (!m_initialized || !IsLoaded() || !decal.active || !unitCubeMesh.IsLoaded() ||
        !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() || unitCubeMesh.GetIndexCount() == 0u ||
        !sceneDepthTex || sceneDepthTex->glTextureId == 0u ||
        g_state.decalProgram == 0u || g_state.decalVao == 0u) {
        return;
    }

    const GX2RBuffer& vbo = *unitCubeMesh.GetVBO();
    const GX2RBuffer& ibo = *unitCubeMesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    Matrix4x4 invVP{};
    if (!DecalSystem::InvertMatrix4x4(m_vpMatrix, invVP)) {
        return;
    }

    float alpha = std::clamp(decal.tint[3], 0.0f, 1.0f);
    if (decal.maxLifetime > 0.0f) {
        const float rem = decal.maxLifetime - decal.lifetime;
        if (rem <= 0.0f) return;
        if (rem < decal.fadeOutDuration) {
            alpha *= std::clamp(rem / std::max(decal.fadeOutDuration, 0.05f), 0.0f, 1.0f);
        }
    }

    GX2Texture* safeDepth = PrepareSoftParticleDepth(sceneDepthTex, viewportWidth, viewportHeight);
    if (!safeDepth || safeDepth->glTextureId == 0u) return;

    const auto& gl = GetFunctions();
    const Matrix4x4 mvp = m_vpMatrix * decal.modelMatrix;
    const Matrix4x4 invVPToLocal = decal.invModelMatrix * invVP;
    const float invW = 1.0f / static_cast<float>(std::max(1u, viewportWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, viewportHeight));
    const bool hasTex = (decal.texture != nullptr) && (decal.texture->glTextureId != 0u);

    float psData[28]{};
    std::memcpy(&psData[0], invVPToLocal.m, 16u * sizeof(float));
    psData[16] = decal.tint[0];
    psData[17] = decal.tint[1];
    psData[18] = decal.tint[2];
    psData[19] = alpha;
    psData[20] = invW;
    psData[21] = invH;
    psData[22] = 2.0f;  // ndcYScale en GL (origen bottom-left)
    psData[23] = -1.0f; // ndcYBias en GL
    psData[24] = hasTex ? 1.0f : 0.0f;
    psData[25] = 0.15f;
    psData[26] = 0.0f;
    psData[27] = 0.0f;

    gl.UseProgram(g_state.decalProgram);
    if (g_state.dcVsData >= 0) gl.Uniform4fv(g_state.dcVsData, 4, mvp.m);
    if (g_state.dcPsData >= 0) gl.Uniform4fv(g_state.dcPsData, 7, psData);
    if (g_state.dcTex >= 0) gl.Uniform1i(g_state.dcTex, 0);
    if (g_state.dcDepthTex >= 0) gl.Uniform1i(g_state.dcDepthTex, 1);

    BindTexture2DWithSampler(hasTex ? decal.texture : nullptr, 0u,
                             TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    BindTexture2DWithSampler(safeDepth, 1u,
                             TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    // Front-Face Culling + GL_GEQUAL: evita doble sombreado y doble alpha-blending en caras traseras
    ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_GEQUAL, BlendMode::AlphaBlend, false, true);

    gl.BindVertexArray(g_state.decalVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL,
                           static_cast<GLsizei>(unitCubeMesh.GetHeader().vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));

    const bool isU32 = (unitCubeMesh.GetHeader().indexFormat == 1u);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(unitCubeMesh.GetIndexCount()),
                    isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += unitCubeMesh.GetIndexCount() / 3u;
}

void ForwardRendererGX2::RenderDecalSystem(const StaticMesh& unitCubeMesh,
                                           const DecalSystem& decals,
                                           GX2Texture* sceneDepthTex,
                                           uint32_t viewportWidth,
                                           uint32_t viewportHeight) {
    if (!m_initialized || !IsLoaded() || decals.GetActiveCount() == 0u || !unitCubeMesh.IsLoaded() ||
        !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() || unitCubeMesh.GetIndexCount() == 0u ||
        !sceneDepthTex || sceneDepthTex->glTextureId == 0u ||
        g_state.decalProgram == 0u || g_state.decalVao == 0u) {
        return;
    }

    const GX2RBuffer& vbo = *unitCubeMesh.GetVBO();
    const GX2RBuffer& ibo = *unitCubeMesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    Matrix4x4 invVP{};
    if (!DecalSystem::InvertMatrix4x4(m_vpMatrix, invVP)) {
        return;
    }

    GX2Texture* safeDepth = PrepareSoftParticleDepth(sceneDepthTex, viewportWidth, viewportHeight);
    if (!safeDepth || safeDepth->glTextureId == 0u) return;

    const auto& gl = GetFunctions();
    gl.UseProgram(g_state.decalProgram);
    if (g_state.dcTex >= 0) gl.Uniform1i(g_state.dcTex, 0);
    if (g_state.dcDepthTex >= 0) gl.Uniform1i(g_state.dcDepthTex, 1);

    BindTexture2DWithSampler(safeDepth, 1u,
                             TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_GEQUAL, BlendMode::AlphaBlend, false, true);

    gl.BindVertexArray(g_state.decalVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL,
                           static_cast<GLsizei>(unitCubeMesh.GetHeader().vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);

    const bool isU32 = (unitCubeMesh.GetHeader().indexFormat == 1u);
    const GLenum idxType = isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL;
    const GLsizei idxCount = static_cast<GLsizei>(unitCubeMesh.GetIndexCount());
    const float invW = 1.0f / static_cast<float>(std::max(1u, viewportWidth));
    const float invH = 1.0f / static_cast<float>(std::max(1u, viewportHeight));

    const ProjectedDecal* pool = decals.GetPool();
    for (uint32_t i = 0u; i < DecalSystem::GetCapacity(); ++i) {
        const ProjectedDecal& d = pool[i];
        if (!d.active) continue;
        const float effAlpha = decals.ComputeEffectiveAlpha(i);
        if (effAlpha <= 0.001f) continue;

        const Matrix4x4 mvp = m_vpMatrix * d.modelMatrix;
        const Matrix4x4 invVPToLocal = d.invModelMatrix * invVP;
        const bool hasTex = (d.texture != nullptr) && (d.texture->glTextureId != 0u);

        float psData[28]{};
        std::memcpy(&psData[0], invVPToLocal.m, 16u * sizeof(float));
        psData[16] = d.tint[0];
        psData[17] = d.tint[1];
        psData[18] = d.tint[2];
        psData[19] = effAlpha;
        psData[20] = invW;
        psData[21] = invH;
        psData[22] = 2.0f;
        psData[23] = -1.0f;
        psData[24] = hasTex ? 1.0f : 0.0f;
        psData[25] = 0.15f;
        psData[26] = 0.0f;
        psData[27] = 0.0f;

        if (g_state.dcVsData >= 0) gl.Uniform4fv(g_state.dcVsData, 4, mvp.m);
        if (g_state.dcPsData >= 0) gl.Uniform4fv(g_state.dcPsData, 7, psData);
        BindTexture2DWithSampler(hasTex ? d.texture : nullptr, 0u,
                                 TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);

        gl.DrawElements(GL_TRIANGLES_VAL, idxCount, idxType, nullptr);
        m_drawCallsCount += 1u;
        m_trianglesCount += unitCubeMesh.GetIndexCount() / 3u;
    }
}

void ForwardRendererGX2::RenderAtmosphericSky(StaticMesh& skydomeMesh, const AtmosphericSkyParams& params) {
    if (!m_initialized || !IsLoaded() || !skydomeMesh.IsLoaded() ||
        !skydomeMesh.GetVBO() || !skydomeMesh.GetIBO() || skydomeMesh.GetIndexCount() == 0u ||
        g_state.atmoSkyProgram == 0u || g_state.atmoSkyVao == 0u) {
        return;
    }
    NELEO_PROFILE_SCOPE(ProfileZone::SkyboxWater);

    const GX2RBuffer& vbo = *skydomeMesh.GetVBO();
    const GX2RBuffer& ibo = *skydomeMesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    const auto& gl = GetFunctions();
    Matrix4x4 skyView = m_viewMatrix;
    skyView.m[12] = 0.0f;
    skyView.m[13] = 0.0f;
    skyView.m[14] = 0.0f;
    const Matrix4x4 skyVP = m_projMatrix * skyView;

    const Point3D sunDir = params.sunDir.Normalized();
    const float atmoData[8] = {
        sunDir.x, sunDir.y, sunDir.z, std::clamp(params.turbidity, 1.0f, 8.0f),
        std::max(0.0f, params.rayleighStrength), std::max(0.0f, params.mieStrength),
        std::max(0.0f, params.sunIntensity), std::max(0.1f, params.exposure)
    };

    gl.UseProgram(g_state.atmoSkyProgram);
    if (g_state.aSkyVP >= 0) gl.UniformMatrix4fv(g_state.aSkyVP, 1, GL_FALSE_VAL, skyVP.m);
    if (g_state.aAtmoData >= 0) gl.Uniform4fv(g_state.aAtmoData, 2, atmoData);

    ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false);

    gl.BindVertexArray(g_state.atmoSkyVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    const GLsizei stride = static_cast<GLsizei>(skydomeMesh.GetHeader().vertexStride);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));

    const bool isU32 = (skydomeMesh.GetHeader().indexFormat == 1u);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(skydomeMesh.GetIndexCount()),
                    isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += skydomeMesh.GetIndexCount() / 3u;
}

GX2Texture* ForwardRendererGX2::PrepareSoftParticleDepth(GX2Texture* sceneDepthTex,
                                                         uint32_t width,
                                                         uint32_t height) {
    if (!m_initialized || !IsLoaded() || !sceneDepthTex || sceneDepthTex->glTextureId == 0u ||
        width == 0u || height == 0u) {
        return sceneDepthTex;
    }
    const auto& gl = GetFunctions();
    if (!gl.GenFramebuffers || !gl.BindFramebuffer || !gl.FramebufferTexture2D || !gl.BlitFramebuffer ||
        !gl.GenTextures || !gl.GetIntegerv) {
        return sceneDepthTex;
    }

    GLint savedDrawFbo = 0;
    gl.GetIntegerv(0x8CA6u /*GL_DRAW_FRAMEBUFFER_BINDING*/, &savedDrawFbo);
    if (savedDrawFbo == 0) {
        return sceneDepthTex;
    }

    if (g_state.softDepthFbo == 0u) {
        gl.GenFramebuffers(1, &g_state.softDepthFbo);
    }
    if (g_state.softDepthTex == 0u) {
        gl.GenTextures(1, &g_state.softDepthTex);
    }
    if (g_state.softDepthFbo == 0u || g_state.softDepthTex == 0u) {
        return sceneDepthTex;
    }

    if (g_state.softDepthW != width || g_state.softDepthH != height) {
        gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.softDepthTex);
        gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_DEPTH_COMPONENT32F_VAL),
                      static_cast<GLsizei>(width), static_cast<GLsizei>(height),
                      0, GL_DEPTH_COMPONENT_VAL, GL_FLOAT_VAL, nullptr);
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MIN_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_MAG_FILTER_VAL, static_cast<GLint>(GL_NEAREST_VAL));
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_S_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));
        gl.TexParameteri(GL_TEXTURE_2D_VAL, GL_TEXTURE_WRAP_T_VAL, static_cast<GLint>(GL_CLAMP_TO_EDGE_VAL));
        gl.BindTexture(GL_TEXTURE_2D_VAL, 0u);

        gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, g_state.softDepthFbo);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER_VAL, GL_DEPTH_ATTACHMENT_VAL, GL_TEXTURE_2D_VAL, g_state.softDepthTex, 0);
        gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, static_cast<GLuint>(savedDrawFbo));

        g_state.softDepthW = width;
        g_state.softDepthH = height;
    }

    gl.Disable(GL_SCISSOR_TEST_VAL);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER_VAL, static_cast<GLuint>(savedDrawFbo));
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER_VAL, g_state.softDepthFbo);
    gl.BlitFramebuffer(0, 0, static_cast<GLint>(width), static_cast<GLint>(height),
                       0, 0, static_cast<GLint>(width), static_cast<GLint>(height),
                       GL_DEPTH_BUFFER_BIT_VAL, GL_NEAREST_VAL);
    gl.BindFramebuffer(GL_FRAMEBUFFER_VAL, static_cast<GLuint>(savedDrawFbo));

    g_state.softDepthWrapper = *sceneDepthTex;
    g_state.softDepthWrapper.glTextureId = g_state.softDepthTex;
    return &g_state.softDepthWrapper;
}

void ForwardRendererGX2::RenderSoftParticleQuad(const StaticMesh& quadMesh,
                                                const Matrix4x4& modelMatrix,
                                                const SoftParticleRenderParams& params,
                                                GX2Texture* sceneDepthTex,
                                                GX2Texture* spriteTex) {
    if (!m_initialized || !IsLoaded() || !quadMesh.IsLoaded() ||
        !quadMesh.GetVBO() || !quadMesh.GetIBO() || quadMesh.GetIndexCount() == 0u ||
        g_state.softPartProgram == 0u || g_state.softPartVao == 0u) {
        return;
    }

    const GX2RBuffer& vbo = *quadMesh.GetVBO();
    const GX2RBuffer& ibo = *quadMesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    const auto& gl = GetFunctions();
    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    const float safeNear = std::max(0.05f, params.nearPlane);
    const float safeFar  = std::max(safeNear + 1.0f, params.farPlane);
    const float invW     = 1.0f / static_cast<float>(std::max(1u, params.viewportWidth));
    const float invH     = 1.0f / static_cast<float>(std::max(1u, params.viewportHeight));
    const bool softOn    = params.useSoftFade && (sceneDepthTex != nullptr) && (sceneDepthTex->glTextureId != 0u);
    const bool hasSprite = (spriteTex != nullptr) && (spriteTex->glTextureId != 0u);

    const float psData[12] = {
        params.tint.x, params.tint.y, params.tint.z, std::clamp(params.alpha, 0.0f, 1.0f),
        safeNear, safeFar, std::max(0.05f, params.softRange), invW,
        invH, softOn ? 1.0f : 0.0f, params.isSmoke ? 1.0f : 0.0f, hasSprite ? 1.0f : 0.0f
    };

    gl.UseProgram(g_state.softPartProgram);
    if (g_state.spMVP >= 0) gl.UniformMatrix4fv(g_state.spMVP, 1, GL_FALSE_VAL, mvp.m);
    if (g_state.spData >= 0) gl.Uniform4fv(g_state.spData, 3, psData);
    if (g_state.spTex >= 0) gl.Uniform1i(g_state.spTex, 0);
    if (g_state.spDepthTex >= 0) gl.Uniform1i(g_state.spDepthTex, 1);

    BindTexture2DWithSampler(hasSprite ? spriteTex : nullptr, 0u,
                             TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    BindTexture2DWithSampler(softOn ? sceneDepthTex : nullptr, 1u,
                             TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);

    const BlendMode bmode = params.additiveBlend ? BlendMode::Additive : BlendMode::AlphaBlend;
    ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_LEQUAL, bmode, false);

    gl.BindVertexArray(g_state.softPartVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    const GLsizei stride = static_cast<GLsizei>(quadMesh.GetHeader().vertexStride);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.EnableVertexAttribArray(2u);
    gl.VertexAttribPointer(2u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                           reinterpret_cast<const void*>(offsetof(MeshVertex, texCoord)));

    const bool isU32 = (quadMesh.GetHeader().indexFormat == 1u);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(quadMesh.GetIndexCount()),
                    isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += quadMesh.GetIndexCount() / 3u;
}

void ForwardRendererGX2::RenderStaticMesh(const StaticMesh& mesh,
                                          const Matrix4x4& modelMatrix,
                                          GX2Texture* diffuseTexture,
                                          GX2Texture* envCubeMap,
                                          float reflectionIntensity,
                                          bool normalMapEnabled,
                                          float bumpScale,
                                          float ambientIntensity) {
    if (!m_initialized || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;

    MaterialPropertyBlock mat{};
    mat.diffuseTexture = diffuseTexture;
    mat.envCubeMap = envCubeMap;
    mat.ubo.materialParams[0] = reflectionIntensity;
    mat.ubo.materialParams[1] = normalMapEnabled ? 1.0f : 0.0f;
    mat.ubo.materialParams[2] = bumpScale;
    mat.ubo.materialParams[3] = ambientIntensity;
    mat.backfaceCull = false;

    DrawMeshInternal(*mesh.GetVBO(), *mesh.GetIBO(), mesh.GetIndexCount(), mesh.GetHeader().vertexStride,
                     modelMatrix, m_vpMatrix, m_shadowLightVP, m_shadowMode,
                     m_shadowDepthBias, m_shadowTexelSize, m_shadowMinLit, m_shaderTime,
                     m_camPos, diffuseTexture, envCubeMap, mat, 1u,
                     mesh.GetHeader().indexFormat == 1u, RHI_COMPARE_LEQUAL,
                     m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode,
                     m_drawCallsCount, m_trianglesCount, nullptr, 8u, nullptr,
                     m_brdfLutCreated ? &m_brdfLutTex : nullptr);
}

void ForwardRendererGX2::RenderStaticMeshWithMaterial(const StaticMesh& mesh,
                                                      const Matrix4x4& modelMatrix,
                                                      const MaterialPropertyBlock& material) {
    if (!m_initialized || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;
    DrawMeshInternal(*mesh.GetVBO(), *mesh.GetIBO(), mesh.GetIndexCount(), mesh.GetHeader().vertexStride,
                     modelMatrix, m_vpMatrix, m_shadowLightVP, m_shadowMode,
                     m_shadowDepthBias, m_shadowTexelSize, m_shadowMinLit, m_shaderTime,
                     m_camPos,
                     static_cast<const GX2Texture*>(material.diffuseTexture),
                     static_cast<const GX2Texture*>(material.envCubeMap),
                     material, 1u, mesh.GetHeader().indexFormat == 1u, RHI_COMPARE_LEQUAL,
                     m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode,
                     m_drawCallsCount, m_trianglesCount, nullptr, 8u, nullptr,
                     m_brdfLutCreated ? &m_brdfLutTex : nullptr);
}

void ForwardRendererGX2::RenderStaticMeshPBR(const StaticMesh& mesh,
                                             const Matrix4x4& modelMatrix,
                                             const MaterialPropertyBlock& material,
                                             uint32_t shadingMode) {
    if (!m_initialized || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO()) return;

    if (SelectSpecializedPBRDomain(material.domain, shadingMode) == MaterialDomain::BakedLightmap &&
        g_state.lightmapProgram != 0u && g_state.lightmapVao != 0u && IsLoaded()) {
        const auto& gl = GetFunctions();
        const LightBlockUBO& activeLights = MaterialRegistry::Instance().GetActiveLightBlock();
        const GX2Texture* diffuseTex = static_cast<const GX2Texture*>(material.diffuseTexture);
        const GX2Texture* envCubeMap = static_cast<const GX2Texture*>(material.envCubeMap);
        const GX2Texture* lightmapTex = static_cast<const GX2Texture*>(material.lightmapTexture);
        const bool hasDiffuse = (diffuseTex != nullptr) && (diffuseTex->glTextureId != 0u);
        const bool hasEnv = (envCubeMap != nullptr) && (envCubeMap->glTextureId != 0u);

        gl.UseProgram(g_state.lightmapProgram);
        gl.UniformMatrix4fv(g_state.lmModel, 1, GL_FALSE_VAL, modelMatrix.m);
        gl.UniformMatrix4fv(g_state.lmViewProj, 1, GL_FALSE_VAL, m_vpMatrix.m);
        gl.Uniform3f(g_state.lmCamPos, m_camPos.x, m_camPos.y, m_camPos.z);
        gl.Uniform4fv(g_state.lmAlbedoTint, 1, material.ubo.albedoTint);
        gl.Uniform1i(g_state.lmHasDiffuse, hasDiffuse ? 1 : 0);
        gl.Uniform1i(g_state.lmDiffuseTex, 0);
        gl.Uniform1i(g_state.lmHasEnv, hasEnv ? 1 : 0);
        gl.Uniform1i(g_state.lmEnvTex, 1);
        if (g_state.lmBrdfLut >= 0) gl.Uniform1i(g_state.lmBrdfLut, 3);
        if (g_state.lmLightmapTex >= 0) gl.Uniform1i(g_state.lmLightmapTex, 4);
        gl.Uniform1f(g_state.lmUvTiling, (material.ubo.pbrParams[2] > 0.001f) ? material.ubo.pbrParams[2] : 1.0f);
        gl.Uniform1f(g_state.lmAlphaCutout, (material.blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f);
        gl.Uniform4fv(g_state.lmMatParams, 1, material.ubo.materialParams);
        gl.Uniform1f(g_state.lmRoughness, material.ubo.pbrParams[0]);
        gl.Uniform1f(g_state.lmMetallic, material.ubo.pbrParams[1]);
        gl.Uniform4fv(g_state.lmEmissive, 1, material.ubo.emissive);
        gl.Uniform4fv(g_state.lmDirLightDir, 1, activeLights.dirLightDir);
        gl.Uniform4fv(g_state.lmDirLightColor, 1, activeLights.dirLightColor);

        BindTexture2DWithSampler(hasDiffuse ? diffuseTex : nullptr, 0u,
                                 m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode);
        BindTexture2DWithSampler(hasEnv ? envCubeMap : nullptr, 1u,
                                 TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
        BindTexture2DWithSampler(m_brdfLutCreated ? &m_brdfLutTex : nullptr, 3u,
                                 TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
        BindTexture2DWithSampler(lightmapTex, 4u,
                                 TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);

        ApplyGLBlendAndDepthState(material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL,
                                  material.blendMode, material.backfaceCull);

        gl.BindVertexArray(g_state.lightmapVao);
        BindStaticVertexAttributes(mesh.GetVBO()->glBufferId, static_cast<GLsizei>(mesh.GetHeader().vertexStride));
        gl.EnableVertexAttribArray(4u);
        if (mesh.HasLightmapUV2() && mesh.GetUV2VBO() && mesh.GetUV2VBO()->glBufferId != 0u) {
            gl.BindBuffer(GL_ARRAY_BUFFER_VAL, mesh.GetUV2VBO()->glBufferId);
            gl.VertexAttribPointer(4u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, 2 * static_cast<GLsizei>(sizeof(float)), nullptr);
        } else {
            gl.BindBuffer(GL_ARRAY_BUFFER_VAL, mesh.GetVBO()->glBufferId);
            gl.VertexAttribPointer(4u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, static_cast<GLsizei>(mesh.GetHeader().vertexStride),
                                   reinterpret_cast<const void*>(offsetof(MeshVertex, texCoord)));
        }
        gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, mesh.GetIBO()->glBufferId);
        gl.DrawElements(GL_TRIANGLES_VAL,
                        static_cast<GLsizei>(mesh.GetIndexCount()),
                        (mesh.GetHeader().indexFormat == 1u) ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                        nullptr);
        m_drawCallsCount += 1u;
        m_trianglesCount += mesh.GetIndexCount() / 3u;
        return;
    }

    const uint32_t maxPts = std::min<uint32_t>(8u, m_tierMaxPointLights);

    const LightBlockUBO& activeLights = MaterialRegistry::Instance().GetActiveLightBlock();
    LightBlockUBO culledLights{};
    const LightBlockUBO* lightsPtr = &activeLights;
    if (shadingMode <= 1u && activeLights.activePointLights > 0u) {
        uint32_t culledIdx[8]{};
        const uint32_t culledCount = CullPointLightsForMesh(mesh, modelMatrix, activeLights, culledIdx, maxPts);
        if (culledCount < activeLights.activePointLights || culledCount > maxPts) {
            culledLights = activeLights;
            culledLights.activePointLights = std::min(culledCount, maxPts);
            for (uint32_t i = 0u; i < culledLights.activePointLights; ++i) {
                const uint32_t src = culledIdx[i];
                std::memcpy(culledLights.pointLightPosRadius[i], activeLights.pointLightPosRadius[src], 4u * sizeof(float));
                std::memcpy(culledLights.pointLightColorIntensity[i], activeLights.pointLightColorIntensity[src], 4u * sizeof(float));
            }
            lightsPtr = &culledLights;
        }
    }

    DrawMeshInternal(*mesh.GetVBO(), *mesh.GetIBO(), mesh.GetIndexCount(), mesh.GetHeader().vertexStride,
                     modelMatrix, m_vpMatrix, m_shadowLightVP, m_shadowMode,
                     m_shadowDepthBias, m_shadowTexelSize, m_shadowMinLit, m_shaderTime,
                     m_camPos,
                     static_cast<const GX2Texture*>(material.diffuseTexture),
                     static_cast<const GX2Texture*>(material.envCubeMap),
                     material, shadingMode, mesh.GetHeader().indexFormat == 1u, RHI_COMPARE_LEQUAL,
                     m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode,
                     m_drawCallsCount, m_trianglesCount, lightsPtr, maxPts, &m_activeShProbe,
                     m_brdfLutCreated ? &m_brdfLutTex : nullptr,
                     &m_shadowLightVP1, m_csmEnabled, m_csmSplitDist, m_csmTexelSizeX, m_csmTexelSizeY,
                     m_linearHdrOutput, m_globalWetness);
}

void ForwardRendererGX2::SetDirectionalShadowState(const Matrix4x4& lightVP,
                                                   uint32_t shadowMode,
                                                   float depthBias,
                                                   float texelSize,
                                                   float minLitFactor) noexcept {
    m_shadowLightVP = lightVP;
    m_shadowLightVP1 = lightVP;
    m_shadowMode = shadowMode;
    m_csmEnabled = false;
    m_shadowDepthBias = depthBias;
    m_shadowTexelSize = (texelSize > 0.0f) ? texelSize : (1.0f / 1024.0f);
    m_csmTexelSizeX = m_shadowTexelSize;
    m_csmTexelSizeY = m_shadowTexelSize;
    m_shadowMinLit = minLitFactor;
}

void ForwardRendererGX2::SetDirectionalCSMState(const Matrix4x4& lightVP0,
                                                const Matrix4x4& lightVP1,
                                                float splitDist,
                                                uint32_t shadowMode,
                                                float depthBias,
                                                float texelSizeX,
                                                float texelSizeY,
                                                float minLitFactor) noexcept {
    m_shadowLightVP = lightVP0;
    m_shadowLightVP1 = lightVP1;
    m_csmSplitDist = (splitDist > 0.1f) ? splitDist : 25.0f;
    m_shadowMode = shadowMode;
    m_csmEnabled = true;
    m_shadowDepthBias = depthBias;
    m_csmTexelSizeX = (texelSizeX > 0.0f) ? texelSizeX : (1.0f / 1024.0f);
    m_csmTexelSizeY = (texelSizeY > 0.0f) ? texelSizeY : (1.0f / 512.0f);
    m_shadowTexelSize = m_csmTexelSizeY;
    m_shadowMinLit = minLitFactor;
}

void ForwardRendererGX2::SetActiveSHProbe(const SHProbeUniformBlock& block) noexcept {
    m_activeShProbe = block;
}

void ForwardRendererGX2::ClearActiveSHProbe() noexcept {
    std::memset(&m_activeShProbe, 0, sizeof(m_activeShProbe));
}

void ForwardRendererGX2::RenderMeshBuffers(GX2RBuffer& vbo,
                                           GX2RBuffer& ibo,
                                           uint32_t indexCount,
                                           uint32_t vertexStride,
                                           const Matrix4x4& modelMatrix,
                                           GX2Texture* diffuseTexture,
                                           GX2Texture* envCubeMap,
                                           float reflectionIntensity,
                                           bool normalMapEnabled,
                                           float bumpScale,
                                           float ambientIntensity,
                                           bool use32BitIndices,
                                           BlendMode blendMode,
                                           bool depthTest,
                                           bool depthWrite,
                                           uint8_t depthCompare) {
    if (!m_initialized) return;

    MaterialPropertyBlock mat{};
    mat.diffuseTexture = diffuseTexture;
    mat.envCubeMap = envCubeMap;
    mat.blendMode = blendMode;
    mat.depthTest = depthTest;
    mat.depthWrite = depthWrite;
    mat.backfaceCull = false;
    mat.ubo.materialParams[0] = reflectionIntensity;
    mat.ubo.materialParams[1] = normalMapEnabled ? 1.0f : 0.0f;
    mat.ubo.materialParams[2] = bumpScale;
    mat.ubo.materialParams[3] = ambientIntensity;

    DrawMeshInternal(vbo, ibo, indexCount, vertexStride, modelMatrix, m_vpMatrix,
                     m_shadowLightVP, m_shadowMode, m_shadowDepthBias, m_shadowTexelSize, m_shadowMinLit, m_shaderTime,
                     m_camPos, diffuseTexture, envCubeMap, mat, 1u, use32BitIndices, depthCompare,
                     m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode,
                     m_drawCallsCount, m_trianglesCount, nullptr, 8u, nullptr,
                     m_brdfLutCreated ? &m_brdfLutTex : nullptr);
}

void ForwardRendererGX2::RenderStaticMeshInstanced(const StaticMesh& mesh,
                                                   const Matrix4x4* modelMatrices,
                                                   uint32_t instanceCount,
                                                   GX2Texture* diffuseTexture,
                                                   GX2Texture* envCubeMap,
                                                   const MaterialPropertyBlock* material,
                                                   bool usePbrShading) {
    if (!m_initialized || !IsLoaded() || !mesh.IsLoaded() || !modelMatrices || instanceCount == 0u ||
        !mesh.GetVBO() || !mesh.GetIBO() || g_state.instProgram == 0u) {
        return;
    }

    const GX2RBuffer& vbo = *mesh.GetVBO();
    const GX2RBuffer& ibo = *mesh.GetIBO();
    if (vbo.glBufferId == 0u || ibo.glBufferId == 0u) return;

    const auto& gl = GetFunctions();
    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();

    gl.UseProgram(g_state.instProgram);
    gl.UniformMatrix4fv(g_state.iViewProj, 1, GL_FALSE_VAL, m_vpMatrix.m);
    gl.UniformMatrix4fv(g_state.iLightVP, 1, GL_FALSE_VAL, m_shadowLightVP.m);
    if (g_state.iLightVP1 >= 0) gl.UniformMatrix4fv(g_state.iLightVP1, 1, GL_FALSE_VAL, m_shadowLightVP1.m);
    const bool instShadowActive = (m_shadowMode > 0u) && ShadowMapRendererGX2::Instance().IsReady();
    if (g_state.iCsmParams >= 0) {
        gl.Uniform4f(g_state.iCsmParams,
                     (instShadowActive && m_csmEnabled) ? 1.0f : 0.0f,
                     m_csmSplitDist * m_csmSplitDist,
                     m_csmTexelSizeX,
                     m_csmTexelSizeY);
    }
    gl.Uniform3f(g_state.iCamPos, m_camPos.x, m_camPos.y, m_camPos.z);

    const float fallbackTint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float defaultMat[4] = {0.0f, 1.0f, 2.0f, 0.38f};
    const bool hasDiffuse = (diffuseTexture != nullptr) && (diffuseTexture->glTextureId != 0u);
    const bool hasEnv = (envCubeMap != nullptr) && (envCubeMap->glTextureId != 0u);

    gl.Uniform4fv(g_state.iAlbedoTint, 1, material ? material->ubo.albedoTint : fallbackTint);
    gl.Uniform1i(g_state.iHasDiffuse, hasDiffuse ? 1 : 0);
    gl.Uniform1i(g_state.iDiffuseTex, 0);
    gl.Uniform1i(g_state.iHasEnv, hasEnv ? 1 : 0);
    gl.Uniform1i(g_state.iEnvTex, 1);
    gl.Uniform1i(g_state.iShadowTex, 2);
    if (g_state.iBrdfLut >= 0) gl.Uniform1i(g_state.iBrdfLut, 3);
    gl.Uniform1f(g_state.iUvTiling, (material && material->ubo.pbrParams[2] > 0.001f) ? material->ubo.pbrParams[2] : 1.0f);
    gl.Uniform1f(g_state.iAlphaCutout, (material && material->blendMode == BlendMode::AlphaCutout) ? 1.0f : 0.0f);
    gl.Uniform1f(g_state.iCustomParam, material ? material->ubo.pbrParams[3] : 0.0f);
    gl.Uniform1f(g_state.iShaderTime, m_shaderTime);
    gl.Uniform4fv(g_state.iMatParams, 1, material ? material->ubo.materialParams : defaultMat);
    gl.Uniform4f(g_state.iShadowParams,
                 instShadowActive ? static_cast<float>(m_shadowMode) : 0.0f,
                 m_shadowDepthBias, m_shadowTexelSize, m_shadowMinLit);
    if (g_state.iLinearHdr >= 0) gl.Uniform1f(g_state.iLinearHdr, m_linearHdrOutput ? 1.0f : 0.0f);
    if (g_state.iGlobalWetness >= 0) gl.Uniform1f(g_state.iGlobalWetness, m_globalWetness);
    gl.Uniform1f(g_state.iRoughness, material ? material->ubo.pbrParams[0] : 0.5f);
    gl.Uniform1f(g_state.iMetallic, material ? material->ubo.pbrParams[1] : 0.0f);
    static constexpr float kZeroEmissive[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    static constexpr float kDefaultAdvPbr[4] = {0.0f, 0.12f, 0.0f, 0.0f};
    static constexpr float kDefaultPomSss[4] = {0.04f, 6.0f, 0.95f, 0.28f};
    gl.Uniform4fv(g_state.iEmissive, 1, material ? material->ubo.emissive : kZeroEmissive);
    gl.Uniform1i(g_state.iShadingMode, usePbrShading ? 0 : 1);
    if (g_state.iShData >= 0) {
        if (usePbrShading) {
            gl.Uniform4fv(g_state.iShData, 7, reinterpret_cast<const float*>(&m_activeShProbe));
        } else {
            const float zeroSh[28]{};
            gl.Uniform4fv(g_state.iShData, 7, zeroSh);
        }
    }

    if (g_state.iMaterialDomain >= 0) gl.Uniform1i(g_state.iMaterialDomain, 0);
    if (g_state.iAdvPbrParams >= 0) {
        gl.Uniform4fv(g_state.iAdvPbrParams, 1, material ? material->ubo.advancedPbrParams : kDefaultAdvPbr);
    }
    if (g_state.iPomSssParams >= 0) {
        gl.Uniform4fv(g_state.iPomSssParams, 1, material ? material->ubo.pomSssParams : kDefaultPomSss);
    }
    if (g_state.iAreaLightPosRad >= 0) gl.Uniform4fv(g_state.iAreaLightPosRad, 1, lights.areaLightPosRadius);
    if (g_state.iAreaLightColInt >= 0) gl.Uniform4fv(g_state.iAreaLightColInt, 1, lights.areaLightColorIntensity);

    UploadLightUniformsMesh(lights,
                            g_state.iDirLightDir, g_state.iDirLightColor,
                            g_state.iPointCount, g_state.iPointPosRad, g_state.iPointColInt,
                            g_state.iSpotPosRange, g_state.iSpotDirInner, g_state.iSpotColOuter, g_state.iSpotInt,
                            g_state.iExtraSpotPosRange, g_state.iExtraSpotDirInner, g_state.iExtraSpotColOuter, g_state.iExtraSpotInt,
                            m_tierMaxPointLights);

    BindTexture2DWithSampler(hasDiffuse ? diffuseTexture : nullptr, 0u,
                             m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode);
    BindTexture2DWithSampler(hasEnv ? envCubeMap : nullptr, 1u,
                             TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    if (instShadowActive) {
        ShadowMapRendererGX2::Instance().BindShadowMapRaw(2u, 2u);
    } else {
        BindTexture2DWithSampler(nullptr, 2u, TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);
    }
    BindTexture2DWithSampler(m_brdfLutCreated ? &m_brdfLutTex : nullptr, 3u,
                             TextureFilterMode::Bilinear, TextureWrapMode::Clamp, TextureMipFilterMode::None);

    ApplyGLBlendAndDepthState(
        material ? material->depthTest : true,
        material ? material->depthWrite : true,
        RHI_COMPARE_LEQUAL,
        material ? material->blendMode : BlendMode::Opaque,
        material ? material->backfaceCull : false);

    gl.BindVertexArray(g_state.instVao);
    BindStaticVertexAttributes(vbo.glBufferId, static_cast<GLsizei>(mesh.GetHeader().vertexStride));

    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, g_state.instanceVbo);
    for (uint32_t col = 0u; col < 4u; ++col) {
        const GLuint loc = 4u + col;
        gl.EnableVertexAttribArray(loc);
        gl.VertexAttribPointer(loc, 4, GL_FLOAT_VAL, GL_FALSE_VAL,
                               static_cast<GLsizei>(sizeof(Matrix4x4)),
                               reinterpret_cast<const void*>(static_cast<uintptr_t>(col * 16u)));
        gl.VertexAttribDivisor(loc, 1u);
    }

    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    const GLenum idxEnum = (mesh.GetHeader().indexFormat == 1u) ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL;

    uint32_t offset = 0u;
    while (offset < instanceCount) {
        const uint32_t batch = std::min(instanceCount - offset, MAX_INSTANCES_PER_DRAW);
        gl.BufferSubData(GL_ARRAY_BUFFER_VAL, 0,
                         static_cast<GLsizeiptr>(batch * sizeof(Matrix4x4)),
                         modelMatrices + offset);
        gl.DrawElementsInstanced(GL_TRIANGLES_VAL,
                                 static_cast<GLsizei>(mesh.GetIndexCount()),
                                 idxEnum,
                                 nullptr,
                                 static_cast<GLsizei>(batch));
        m_drawCallsCount += 1u;
        m_instancedDrawCalls += 1u;
        m_instancedCount += batch;
        m_trianglesCount += (mesh.GetIndexCount() / 3u) * batch;
        offset += batch;
    }
}

void ForwardRendererGX2::RenderSkinnedMesh(const StaticMesh& skinnedMesh,
                                           const Matrix4x4& modelMatrix,
                                           const Matrix4x4* boneMatrices,
                                           uint32_t boneCount,
                                           GX2Texture* diffuseTexture,
                                           GX2Texture* envCubeMap,
                                           float reflectionIntensity,
                                           bool clayMode) {
    if (!skinnedMesh.IsLoaded() || !skinnedMesh.GetVBO() || !skinnedMesh.GetIBO()) return;
    RenderSkinnedMesh(*const_cast<GX2RBuffer*>(skinnedMesh.GetVBO()),
                      *const_cast<GX2RBuffer*>(skinnedMesh.GetIBO()),
                      skinnedMesh.GetIndexCount(),
                      skinnedMesh.GetHeader().vertexStride,
                      modelMatrix,
                      boneMatrices,
                      boneCount,
                      diffuseTexture,
                      envCubeMap,
                      reflectionIntensity,
                      clayMode,
                      skinnedMesh.GetHeader().indexFormat == 1u);
}

void ForwardRendererGX2::RenderSkinnedMesh(GX2RBuffer& vbo,
                                           GX2RBuffer& ibo,
                                           uint32_t indexCount,
                                           uint32_t vertexStride,
                                           const Matrix4x4& modelMatrix,
                                           const Matrix4x4* boneMatrices,
                                           uint32_t boneCount,
                                           GX2Texture* diffuseTexture,
                                           GX2Texture* envCubeMap,
                                           float reflectionIntensity,
                                           bool clayMode,
                                           bool use32BitIndices) {
    (void)envCubeMap;
    if (!m_initialized || !IsLoaded() || g_state.skelProgram == 0u ||
        vbo.glBufferId == 0u || ibo.glBufferId == 0u || indexCount == 0u ||
        vertexStride < SKINNED_VERTEX_STRIDE || !boneMatrices || boneCount == 0u) {
        return;
    }

    const auto& gl = GetFunctions();
    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();

    gl.UseProgram(g_state.skelProgram);
    gl.UniformMatrix4fv(g_state.sModel, 1, GL_FALSE_VAL, modelMatrix.m);
    gl.UniformMatrix4fv(g_state.sViewProj, 1, GL_FALSE_VAL, m_vpMatrix.m);
    gl.Uniform3f(g_state.sCamPos, m_camPos.x, m_camPos.y, m_camPos.z);

    const uint32_t safeBones = std::min<uint32_t>(boneCount, 64u);
    gl.Uniform1i(g_state.sBoneCount, static_cast<GLint>(safeBones));
    gl.UniformMatrix4fv(g_state.sBones, static_cast<GLsizei>(safeBones), GL_FALSE_VAL, boneMatrices[0].m);

    const bool hasDiffuse = (diffuseTexture != nullptr) && (diffuseTexture->glTextureId != 0u);
    gl.Uniform1i(g_state.sHasDiffuse, hasDiffuse ? 1 : 0);
    gl.Uniform1i(g_state.sDiffuseTex, 0);
    gl.Uniform1f(g_state.sClayMode, clayMode ? 1.0f : 0.0f);
    gl.Uniform1f(g_state.sReflection, reflectionIntensity);
    gl.Uniform4fv(g_state.sDirLightDir, 1, lights.dirLightDir);
    gl.Uniform4fv(g_state.sDirLightColor, 1, lights.dirLightColor);

    BindTexture2DWithSampler(hasDiffuse ? diffuseTexture : nullptr, 0u,
                             m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode);
    ApplyGLBlendAndDepthState(true, true, RHI_COMPARE_LEQUAL, BlendMode::Opaque, false);

    gl.BindVertexArray(g_state.skinnedVao);
    BindStaticVertexAttributes(vbo.glBufferId, static_cast<GLsizei>(vertexStride));
    gl.EnableVertexAttribArray(4u);
    gl.VertexAttribIPointer(4u, 4, GL_UNSIGNED_BYTE_VAL, static_cast<GLsizei>(vertexStride),
                            reinterpret_cast<const void*>(offsetof(SkinnedMeshVertex, boneIndices)));
    gl.EnableVertexAttribArray(5u);
    gl.VertexAttribPointer(5u, 4, GL_FLOAT_VAL, GL_FALSE_VAL, static_cast<GLsizei>(vertexStride),
                           reinterpret_cast<const void*>(offsetof(SkinnedMeshVertex, boneWeights)));

    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(indexCount),
                    use32BitIndices ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += indexCount / 3u;
}

void ForwardRendererGX2::RenderSkinnedMeshInstanced(const StaticMesh& skinnedMesh,
                                                    const Matrix4x4* modelMatrices,
                                                    const Matrix4x4* const* bonePalettes,
                                                    uint32_t boneCount,
                                                    uint32_t instanceCount,
                                                    GX2Texture* diffuseTexture,
                                                    GX2Texture* envCubeMap,
                                                    float reflectionIntensity,
                                                    bool clayMode) {
    if (!modelMatrices || !bonePalettes) return;
    for (uint32_t i = 0u; i < instanceCount; ++i) {
        if (!bonePalettes[i]) continue;
        RenderSkinnedMesh(skinnedMesh, modelMatrices[i], bonePalettes[i], boneCount,
                          diffuseTexture, envCubeMap, reflectionIntensity, clayMode);
    }
}

void ForwardRendererGX2::BeginDepthPrePass() {
    if (!m_initialized || !IsLoaded() || g_state.depthProgram == 0u) return;
    g_state.inDepthPrePass = true;
    const auto& gl = GetFunctions();
    gl.ColorMask(GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL);
    gl.Enable(GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL_TRUE_VAL);
    gl.DepthFunc(GL_LEQUAL_VAL);
    gl.Disable(GL_CULL_FACE_VAL);
    gl.Disable(GL_BLEND_VAL);
}

void ForwardRendererGX2::RenderDepthPrePassBuffers(GX2RBuffer& vbo,
                                                   GX2RBuffer& ibo,
                                                   uint32_t indexCount,
                                                   uint32_t vertexStride,
                                                   const Matrix4x4& modelMatrix,
                                                   bool use32BitIndices) {
    if (!g_state.inDepthPrePass || !IsLoaded() || g_state.depthProgram == 0u ||
        vbo.glBufferId == 0u || ibo.glBufferId == 0u || indexCount == 0u) {
        return;
    }

    const auto& gl = GetFunctions();
    gl.UseProgram(g_state.depthProgram);
    if (g_state.dModel >= 0)    gl.UniformMatrix4fv(g_state.dModel, 1, GL_FALSE_VAL, modelMatrix.m);
    if (g_state.dViewProj >= 0) gl.UniformMatrix4fv(g_state.dViewProj, 1, GL_FALSE_VAL, m_vpMatrix.m);

    gl.BindVertexArray(g_state.depthVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, vbo.glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, static_cast<GLsizei>(vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, ibo.glBufferId);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(indexCount),
                    use32BitIndices ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += indexCount / 3u;
}

void ForwardRendererGX2::EndDepthPrePass() {
    if (!g_state.inDepthPrePass || !IsLoaded()) return;
    g_state.inDepthPrePass = false;
    GetFunctions().ColorMask(GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL);
}

void ForwardRendererGX2::SetTextureFilterMode(TextureFilterMode mode) {
    m_activeFilterMode = mode;
    m_activeMipFilterMode = (mode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
}

void ForwardRendererGX2::SetTextureWrapMode(TextureWrapMode mode) {
    m_activeWrapMode = mode;
}

void ForwardRendererGX2::SetTextureMipFilter(TextureMipFilterMode mode) {
    m_activeMipFilterMode = mode;
}

void ForwardRendererGX2::ResetMeshSamplerDefaults() {
    m_activeWrapMode = TextureWrapMode::Wrap;
    m_activeFilterMode = EngineConfig::Instance().graphics.textureFilter;
    m_activeMipFilterMode = (m_activeFilterMode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
}

void ForwardRendererGX2::ApplyTierBudget(const TierBudgetProfile& profile) noexcept {
    m_activeQualityTier = profile.tier;
    m_tierMaxAnisotropy = std::clamp(profile.maxAnisotropy, 1u, 16u);
    m_tierMaxPointLights = std::clamp(profile.maxActivePointLights, 1u, LightBlockUBO::MAX_POINT_LIGHTS);
    g_state.tierMaxAnisotropy = m_tierMaxAnisotropy;
}

void ForwardRendererGX2::ApplyTextureFilterMode(TextureFilterMode mode) {
    m_activeFilterMode = mode;
    m_activeMipFilterMode = (mode == TextureFilterMode::Point)
        ? TextureMipFilterMode::Point
        : TextureMipFilterMode::Linear;
}

void ForwardRendererGX2::ApplyMeshSamplerState() {
}

bool ForwardRendererGX2::IsClusteredPBRReady() const noexcept {
    return m_initialized && (g_state.clusteredProgram != 0u) && (g_state.clusteredVao != 0u) &&
           (g_state.clusterGridTex != 0u) && (g_state.clusterLightTex != 0u);
}

void ForwardRendererGX2::RenderStaticMeshClustered(const StaticMesh& mesh,
                                                   const Matrix4x4& modelMatrix,
                                                   const MaterialPropertyBlock& material) {
    if (!m_initialized || !IsLoaded() || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() ||
        mesh.GetIndexCount() == 0u) {
        return;
    }
    if (!IsClusteredPBRReady() || !m_activeClusteredCuller) {
        RenderStaticMeshPBR(mesh, modelMatrix, material, 0u);
        return;
    }

    const auto& gl = GetFunctions();
    if (g_state.uploadedClusterPtr != m_activeClusteredCuller ||
        g_state.uploadedClusterGen != m_activeClusteredCuller->GetFrameGeneration()) {
        gl.ActiveTexture(GL_TEXTURE1_VAL);
        gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterGridTex);
        if (gl.PixelStorei) gl.PixelStorei(GL_UNPACK_ALIGNMENT_VAL, 1);
        if (gl.TexSubImage2D) {
            gl.TexSubImage2D(GL_TEXTURE_2D_VAL, 0, 0, 0,
                             ClusteredLightCuller::GRID_TEX_WIDTH, ClusteredLightCuller::GRID_TEX_HEIGHT,
                             GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, m_activeClusteredCuller->GetClusterGridTexels());
        } else {
            gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_RGBA8_VAL),
                          ClusteredLightCuller::GRID_TEX_WIDTH, ClusteredLightCuller::GRID_TEX_HEIGHT,
                          0, GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, m_activeClusteredCuller->GetClusterGridTexels());
        }

        gl.ActiveTexture(GL_TEXTURE2_VAL);
        gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterLightTex);
        if (gl.TexSubImage2D) {
            gl.TexSubImage2D(GL_TEXTURE_2D_VAL, 0, 0, 0,
                             ClusteredLightCuller::LIGHT_TEX_WIDTH, ClusteredLightCuller::LIGHT_TEX_HEIGHT,
                             GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, m_activeClusteredCuller->GetPackedLightDataTexels());
        } else {
            gl.TexImage2D(GL_TEXTURE_2D_VAL, 0, static_cast<GLint>(GL_RGBA8_VAL),
                          ClusteredLightCuller::LIGHT_TEX_WIDTH, ClusteredLightCuller::LIGHT_TEX_HEIGHT,
                          0, GL_RGBA_VAL, GL_UNSIGNED_BYTE_VAL, m_activeClusteredCuller->GetPackedLightDataTexels());
        }
        gl.ActiveTexture(GL_TEXTURE0_VAL);
        g_state.uploadedClusterPtr = m_activeClusteredCuller;
        g_state.uploadedClusterGen = m_activeClusteredCuller->GetFrameGeneration();
    }

    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    float vsUniforms[48]{};
    std::memcpy(&vsUniforms[0], mvp.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[16], modelMatrix.m, 16u * sizeof(float));
    std::memcpy(&vsUniforms[32], m_viewMatrix.m, 16u * sizeof(float));

    const LightBlockUBO& lights = MaterialRegistry::Instance().GetActiveLightBlock();
    const float nearZ = std::max(m_activeClusteredCuller->GetNearPlane(), 0.05f);
    const float farZ = std::max(m_activeClusteredCuller->GetFarPlane(), nearZ + 0.5f);
    const float logScale = static_cast<float>(ClusteredLightCuller::CLUSTER_Z) / std::log2(farZ / nearZ);

    const float* bMin = m_activeClusteredCuller->GetLightBoundsMin();
    const float* bExt = m_activeClusteredCuller->GetLightBoundsExtent();
    const float psData[32]{
        m_camPos.x, m_camPos.y, m_camPos.z, 1.0f / nearZ,
        lights.dirLightDir[0], lights.dirLightDir[1], lights.dirLightDir[2], logScale,
        lights.dirLightColor[0], lights.dirLightColor[1], lights.dirLightColor[2],
            m_activeClusteredCuller->IsHeatmapMode() ? 1.0f : 0.0f,
        material.ubo.albedoTint[0], material.ubo.albedoTint[1], material.ubo.albedoTint[2], material.ubo.albedoTint[3],
        std::clamp(material.ubo.pbrParams[0], 0.06f, 0.99f),
            std::clamp(material.ubo.pbrParams[1], 0.0f, 1.0f),
            std::max(material.ubo.pbrParams[2], 1.0f),
            std::max(material.ubo.materialParams[3], 0.22f),
        material.ubo.emissive[0], material.ubo.emissive[1], material.ubo.emissive[2],
            ((material.ubo.pbrParams[3] > -0.5f) ? 1.0f : 0.0f) + (m_linearHdrOutput ? 2.0f : 0.0f),
        bMin[0], bMin[1], bMin[2], m_activeClusteredCuller->GetMaxLightRadius(),
        bExt[0], bExt[1], bExt[2], m_activeClusteredCuller->GetMaxLightIntensity()
    };

    gl.UseProgram(g_state.clusteredProgram);
    if (g_state.clVsData >= 0) gl.Uniform4fv(g_state.clVsData, 12, vsUniforms);
    if (g_state.clPsData >= 0) gl.Uniform4fv(g_state.clPsData, 8, psData);
    if (g_state.clTex >= 0)      gl.Uniform1i(g_state.clTex, 0);
    if (g_state.clGridTex >= 0)  gl.Uniform1i(g_state.clGridTex, 1);
    if (g_state.clLightTex >= 0) gl.Uniform1i(g_state.clLightTex, 2);

    const GX2Texture* tex = static_cast<const GX2Texture*>(material.diffuseTexture);
    BindTexture2DWithSampler(tex, 0u, m_activeFilterMode, m_activeWrapMode, m_activeMipFilterMode);
    gl.ActiveTexture(GL_TEXTURE1_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterGridTex);
    gl.ActiveTexture(GL_TEXTURE2_VAL);
    gl.BindTexture(GL_TEXTURE_2D_VAL, g_state.clusterLightTex);
    gl.ActiveTexture(GL_TEXTURE0_VAL);

    ApplyGLBlendAndDepthState(material.depthTest, material.depthWrite, RHI_COMPARE_LEQUAL,
                              material.blendMode, material.backfaceCull);

    gl.BindVertexArray(g_state.clusteredVao);
    BindStaticVertexAttributes(mesh.GetVBO()->glBufferId, static_cast<GLsizei>(mesh.GetHeader().vertexStride));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, mesh.GetIBO()->glBufferId);
    const bool use32 = (mesh.GetHeader().indexFormat == 1u);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(mesh.GetIndexCount()),
                    use32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    m_drawCallsCount += 1u;
    m_trianglesCount += mesh.GetIndexCount() / 3u;
}

void ForwardRendererGX2::RenderOcclusionProxyBox(const StaticMesh& unitCubeMesh, const Matrix4x4& modelMatrix) {
    if (!m_initialized || !IsLoaded() || g_state.depthProgram == 0u || !unitCubeMesh.IsLoaded() ||
        !unitCubeMesh.GetVBO() || !unitCubeMesh.GetIBO() || unitCubeMesh.GetIndexCount() == 0u) {
        return;
    }
    const auto& gl = GetFunctions();
    gl.ColorMask(GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL, GL_FALSE_VAL);
    gl.Enable(GL_DEPTH_TEST_VAL);
    gl.DepthMask(GL_FALSE_VAL);
    gl.DepthFunc(GL_LEQUAL_VAL);
    gl.Disable(GL_CULL_FACE_VAL);
    gl.Disable(GL_BLEND_VAL);
    if (gl.PolygonOffset) {
        gl.Enable(GL_POLYGON_OFFSET_FILL_VAL);
        gl.PolygonOffset(-1.0f, -1.0f);
    }

    gl.UseProgram(g_state.depthProgram);
    if (g_state.dModel >= 0)    gl.UniformMatrix4fv(g_state.dModel, 1, GL_FALSE_VAL, modelMatrix.m);
    if (g_state.dViewProj >= 0) gl.UniformMatrix4fv(g_state.dViewProj, 1, GL_FALSE_VAL, m_vpMatrix.m);

    gl.BindVertexArray(g_state.depthVao);
    gl.BindBuffer(GL_ARRAY_BUFFER_VAL, unitCubeMesh.GetVBO()->glBufferId);
    gl.EnableVertexAttribArray(0u);
    gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL,
                           static_cast<GLsizei>(unitCubeMesh.GetHeader().vertexStride),
                           reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, unitCubeMesh.GetIBO()->glBufferId);
    const bool use32 = (unitCubeMesh.GetHeader().indexFormat == 1u);
    gl.DrawElements(GL_TRIANGLES_VAL,
                    static_cast<GLsizei>(unitCubeMesh.GetIndexCount()),
                    use32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                    nullptr);

    if (gl.PolygonOffset) {
        gl.PolygonOffset(0.0f, 0.0f);
        gl.Disable(GL_POLYGON_OFFSET_FILL_VAL);
    }
    gl.Enable(GL_CULL_FACE_VAL);
    gl.DepthMask(GL_TRUE_VAL);
    gl.ColorMask(GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL, GL_TRUE_VAL);
}

void ForwardRendererGX2::RenderSoftParticleBatch(const StaticMesh& quadMesh,
                                                 const Graphics::SoftParticleInstance* instances,
                                                 uint32_t instanceCount,
                                                 GX2Texture* sceneDepthTex,
                                                 BlendMode blendMode,
                                                 float nearPlane,
                                                 float farPlane) {
    if (!m_initialized || !IsLoaded() || !instances || instanceCount == 0u ||
        !quadMesh.IsLoaded() || !quadMesh.GetVBO() || !quadMesh.GetIBO() || quadMesh.GetIndexCount() == 0u) {
        return;
    }

    const uint32_t clamped = std::min(instanceCount, MAX_PARTICLE_BATCH);
    if (g_state.softPartBatchProgram != 0u && g_state.softPartBatchVao != 0u && g_state.softPartBatchVbo != 0u) {
        const auto& gl = GetFunctions();
        gl.UseProgram(g_state.softPartBatchProgram);

        const bool hasStreak = (instances[0].stretchSoft[0] * instances[0].stretchSoft[0] +
                                instances[0].stretchSoft[1] * instances[0].stretchSoft[1] +
                                instances[0].stretchSoft[2] * instances[0].stretchSoft[2]) > 1e-4f;
        float vsData[24]{};
        std::memcpy(&vsData[0], m_vpMatrix.m, 16u * sizeof(float));
        vsData[16] = m_viewMatrix.m[0]; vsData[17] = m_viewMatrix.m[4]; vsData[18] = m_viewMatrix.m[8];  vsData[19] = 0.0f;
        vsData[20] = m_viewMatrix.m[1]; vsData[21] = m_viewMatrix.m[5]; vsData[22] = m_viewMatrix.m[9];  vsData[23] = 0.0f;
        if (g_state.spbVsData >= 0) gl.Uniform4fv(g_state.spbVsData, 6, vsData);

        const float safeNear = std::max(0.05f, nearPlane);
        const float safeFar  = std::max(safeNear + 1.0f, farPlane);
        const float psData[8] = {
            safeNear, safeFar, 1.0f / 1280.0f, 1.0f / 720.0f,
            (sceneDepthTex != nullptr && sceneDepthTex->glTextureId != 0u) ? 1.0f : 0.0f,
            hasStreak ? 1.0f : 0.0f, 0.0f, 0.0f
        };
        if (g_state.spbPsData >= 0) gl.Uniform4fv(g_state.spbPsData, 2, psData);
        if (g_state.spbDepthTex >= 0) gl.Uniform1i(g_state.spbDepthTex, 0);

        BindTexture2DWithSampler((sceneDepthTex && sceneDepthTex->glTextureId != 0u) ? sceneDepthTex : nullptr, 0u,
                                 TextureFilterMode::Point, TextureWrapMode::Clamp, TextureMipFilterMode::None);
        ApplyGLBlendAndDepthState(true, false, RHI_COMPARE_LEQUAL, blendMode, false);

        gl.BindVertexArray(g_state.softPartBatchVao);
        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, quadMesh.GetVBO()->glBufferId);
        const GLsizei stride = static_cast<GLsizei>(quadMesh.GetHeader().vertexStride);
        gl.EnableVertexAttribArray(0u);
        gl.VertexAttribPointer(0u, 3, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                               reinterpret_cast<const void*>(offsetof(MeshVertex, pos)));
        gl.EnableVertexAttribArray(2u);
        gl.VertexAttribPointer(2u, 2, GL_FLOAT_VAL, GL_FALSE_VAL, stride,
                               reinterpret_cast<const void*>(offsetof(MeshVertex, texCoord)));

        gl.BindBuffer(GL_ARRAY_BUFFER_VAL, g_state.softPartBatchVbo);
        gl.BufferSubData(GL_ARRAY_BUFFER_VAL, 0,
                         static_cast<GLsizeiptr>(clamped * sizeof(Graphics::SoftParticleInstance)),
                         instances);
        const GLsizei instStride = static_cast<GLsizei>(sizeof(Graphics::SoftParticleInstance));
        for (uint32_t a = 0u; a < 3u; ++a) {
            const GLuint loc = 4u + a;
            gl.EnableVertexAttribArray(loc);
            gl.VertexAttribPointer(loc, 4, GL_FLOAT_VAL, GL_FALSE_VAL, instStride,
                                   reinterpret_cast<const void*>(static_cast<uintptr_t>(a * 16u)));
            gl.VertexAttribDivisor(loc, 1u);
        }

        const bool isU32 = (quadMesh.GetHeader().indexFormat == 1u);
        gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER_VAL, quadMesh.GetIBO()->glBufferId);
        gl.DrawElementsInstanced(GL_TRIANGLES_VAL,
                                 static_cast<GLsizei>(quadMesh.GetIndexCount()),
                                 isU32 ? GL_UNSIGNED_INT_VAL : GL_UNSIGNED_SHORT_VAL,
                                 nullptr,
                                 static_cast<GLsizei>(clamped));

        m_drawCallsCount += 1u;
        m_instancedDrawCalls += 1u;
        m_instancedCount += clamped;
        m_trianglesCount += (quadMesh.GetIndexCount() / 3u) * clamped;
        return;
    }

    // Fallback seguro si el shader instanciado no está disponible
    const Point3D camRight{m_viewMatrix.m[0], m_viewMatrix.m[4], m_viewMatrix.m[8]};
    const Point3D camUp{m_viewMatrix.m[1], m_viewMatrix.m[5], m_viewMatrix.m[9]};
    const Point3D camFwd{-m_viewMatrix.m[2], -m_viewMatrix.m[6], -m_viewMatrix.m[10]};
    const bool additive = (blendMode == BlendMode::Additive);

    for (uint32_t i = 0u; i < clamped; ++i) {
        const auto& inst = instances[i];
        const Point3D pos{inst.posRadius[0], inst.posRadius[1], inst.posRadius[2]};
        const float rad = std::max(0.01f, inst.posRadius[3]);
        const Point3D stretch{inst.stretchSoft[0], inst.stretchSoft[1], inst.stretchSoft[2]};
        const float stLenSq = stretch.x * stretch.x + stretch.y * stretch.y + stretch.z * stretch.z;

        Point3D rVec = camRight * rad;
        Point3D uVec = camUp * rad;
        if (stLenSq > 1e-4f) {
            Point3D side = Point3D::Cross(stretch, camFwd);
            const float sLenSq = side.x * side.x + side.y * side.y + side.z * side.z;
            if (sLenSq > 1e-5f) {
                rVec = side * (rad / std::sqrt(sLenSq));
                uVec = stretch * 0.5f;
            }
        }

        Matrix4x4 m = Matrix4x4::Identity();
        m.m[0] = rVec.x; m.m[1] = rVec.y; m.m[2]  = rVec.z;
        m.m[4] = uVec.x; m.m[5] = uVec.y; m.m[6]  = uVec.z;
        m.m[8] = -camFwd.x * rad; m.m[9] = -camFwd.y * rad; m.m[10] = -camFwd.z * rad;
        m.m[12] = pos.x; m.m[13] = pos.y; m.m[14] = pos.z;

        SoftParticleRenderParams sp{};
        sp.tint = Point3D{inst.colorAlpha[0], inst.colorAlpha[1], inst.colorAlpha[2]};
        sp.alpha = inst.colorAlpha[3];
        sp.nearPlane = nearPlane;
        sp.farPlane = farPlane;
        sp.softRange = std::fabs(inst.stretchSoft[3]);
        sp.additiveBlend = additive;
        sp.isSmoke = (inst.stretchSoft[3] >= 0.0f && !additive);
        sp.useSoftFade = (sceneDepthTex != nullptr && std::fabs(inst.stretchSoft[3]) > 0.01f);
        RenderSoftParticleQuad(quadMesh, m, sp, sceneDepthTex, nullptr);
    }
}

} // namespace Neleo
