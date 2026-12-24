#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec2 vTexCoord2;
in vec4 vColor;

out vec4 fragColor;

uniform sampler2D uTexture;
uniform sampler2D uSkybox;
uniform sampler2D uBrdfLUT;
uniform sampler2D uLightmap;
uniform vec4 uPsData[10];

const float PI = 3.14159265359;

vec3 SampleCubeAtlas(vec3 dir) {
    vec3 a = abs(dir);
    float sc = 0.0;
    float tc = 0.0;
    float col = 0.0;
    float row = 0.0;

    if (a.x >= a.y && a.x >= a.z) {
        float invM = 1.0 / max(a.x, 0.00001);
        if (dir.x >= 0.0) { sc = -dir.z * invM; tc = -dir.y * invM; col = 0.0; row = 0.0; }
        else              { sc =  dir.z * invM; tc = -dir.y * invM; col = 1.0; row = 0.0; }
    } else if (a.y >= a.x && a.y >= a.z) {
        float invM = 1.0 / max(a.y, 0.00001);
        if (dir.y >= 0.0) { sc =  dir.x * invM; tc =  dir.z * invM; col = 2.0; row = 0.0; }
        else              { sc =  dir.x * invM; tc = -dir.z * invM; col = 0.0; row = 1.0; }
    } else {
        float invM = 1.0 / max(a.z, 0.00001);
        if (dir.z >= 0.0) { sc =  dir.x * invM; tc = -dir.y * invM; col = 1.0; row = 1.0; }
        else              { sc = -dir.x * invM; tc = -dir.y * invM; col = 2.0; row = 1.0; }
    }

    vec2 faceUV = clamp(vec2(sc, tc) * 0.5 + 0.5, 0.004, 0.996);
    vec2 atlasUV = (vec2(col, row) + faceUV) * vec2(1.0 / 3.0, 0.5);
    return texture(uSkybox, atlasUV).rgb;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    float f = clamp(1.0 - cosTheta, 0.0, 1.0);
    float f2 = f * f;
    return F0 + (1.0 - F0) * (f2 * f2 * f);
}

vec3 ToneMapACES(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uPsData[0].xyz - vWorldPos);
    vec3 dirL = normalize(uPsData[1].xyz);

    vec2 uv = vTexCoord * max(uPsData[4].w, 1.0);
    vec4 texSample = texture(uTexture, uv);
    if (uPsData[0].w > 0.5 && texSample.a < 0.5) {
        discard;
    }

    bool hasTex = dot(texSample.rgb, vec3(1.0)) >= 0.01;
    vec3 vertRgb = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(1.0);
    vec3 baseAlbedo = clamp((hasTex ? texSample.rgb : vec3(1.0)) * vertRgb * uPsData[3].rgb, 0.0, 1.0);
    vec3 albedoLin = baseAlbedo * baseAlbedo;

    vec3 lmSample = texture(uLightmap, vTexCoord2).rgb;
    vec3 lmLinear = lmSample * lmSample * max(uPsData[2].w * 2.4, 0.35);

    float roughness = clamp(uPsData[4].x, 0.05, 1.0);
    float metallic  = clamp(uPsData[4].y, 0.0, 1.0);
    float iblStrength = uPsData[3].w;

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
        Lo = (diff + F * specScalar) * (uPsData[2].rgb * 0.90);
    }

    vec3 indirect = albedoLin * lmLinear * (1.0 - 0.5 * metallic);
    vec3 envRefl = vec3(0.0);
    if (iblStrength > 0.01) {
        vec3 R = reflect(-V, N);
        vec3 envSpecS = clamp(SampleCubeAtlas(R), 0.0, 1.0);
        vec3 envSpec = envSpecS * envSpecS;
        vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
        envRefl = mix(envSpec, lmLinear * 0.5, roughness * roughness) *
                  (F0 * brdf.x + vec3(brdf.y)) * (iblStrength * 0.85);
    }

    vec3 color = indirect + envRefl + Lo + uPsData[9].rgb;
    color = ToneMapACES(color * 1.15);
    color = sqrt(color);
    fragColor = vec4(color, 1.0);
}
