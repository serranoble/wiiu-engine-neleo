#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uTexture;

// [0] = (camPos.xyz, roughness)
// [1] = (dirLightDir.xyz, metallic)
// [2] = (dirLightColor.rgb, dirIntensity)
// [3] = (albedoTint.rgb, hasTexture)
// [4] = (ambientIntensity, uvTiling, 0.0, 0.0)
// [5] = (emissive.rgb, 0.0)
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
