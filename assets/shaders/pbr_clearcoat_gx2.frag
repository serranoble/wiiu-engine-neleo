#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;
in vec4 vLightSpacePos;
in vec3 vLocalPos;

out vec4 fragColor;

uniform sampler2D uTexture;
uniform sampler2D uSkybox;
uniform sampler2D uBrdfLUT;
uniform sampler2D uShadowMap;
uniform vec4 uPsData[12];

const float PI = 3.14159265359;

vec3 SampleCubeAtlas(vec3 dir) {
    vec3 a = abs(dir);
    float sc = 0.0;
    float tc = 0.0;
    float col = 0.0;
    float row = 0.0;

    if (a.x >= a.y && a.x >= a.z) {
        float invM = 1.0 / max(a.x, 0.00001);
        if (dir.x >= 0.0) {
            sc = -dir.z * invM; tc = -dir.y * invM; col = 0.0; row = 0.0;
        } else {
            sc =  dir.z * invM; tc = -dir.y * invM; col = 1.0; row = 0.0;
        }
    } else if (a.y >= a.x && a.y >= a.z) {
        float invM = 1.0 / max(a.y, 0.00001);
        if (dir.y >= 0.0) {
            sc =  dir.x * invM; tc =  dir.z * invM; col = 2.0; row = 0.0;
        } else {
            sc =  dir.x * invM; tc = -dir.z * invM; col = 0.0; row = 1.0;
        }
    } else {
        float invM = 1.0 / max(a.z, 0.00001);
        if (dir.z >= 0.0) {
            sc =  dir.x * invM; tc = -dir.y * invM; col = 1.0; row = 1.0;
        } else {
            sc = -dir.x * invM; tc = -dir.y * invM; col = 2.0; row = 1.0;
        }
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

vec3 EvalClearcoatLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 diffBase, vec3 F0,
                        float NdotV, float a, float roughness, float ccInt, float aCC) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);

    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float r1 = roughness + 1.0;
    float k = (r1 * r1) * 0.125;
    float inv1mK = 1.0 - k;
    float ggxV = NdotV / (NdotV * inv1mK + k);
    float specScale = (a2 * (0.25 / PI)) * (ggxV / max(NdotV, 0.001));
    float specScalar = (specScale * NdotL) / max((denom * denom) * (NdotL * inv1mK + k), 0.00001);

    vec3 F = FresnelSchlick(HdotV, F0);
    vec3 baseLayer = diffBase * (vec3(1.0) - F) * NdotL + F * specScalar;

    // Capa superior Clearcoat dieléctrica (RTR4 Cap. 9.12)
    float aCC2 = aCC * aCC;
    float denomCC = NdotH * NdotH * (aCC2 - 1.0) + 1.0;
    float D_cc = aCC2 / (PI * max(denomCC * denomCC, 0.00001));
    float Fc = FresnelSchlick(HdotV, vec3(0.04)).r * ccInt;
    float specCC = (D_cc * 0.25) * Fc * NdotL;

    return (baseLayer * (1.0 - Fc) + vec3(specCC)) * radiance;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uPsData[0].xyz - vWorldPos);
    vec3 dirL = normalize(uPsData[1].xyz);
    vec2 uv = vTexCoord * max(uPsData[4].w, 0.01);

    vec4 texColor = texture(uTexture, uv);
    if (uPsData[0].w > 0.5 && texColor.a < 0.5) {
        discard;
    }

    bool hasTex = dot(texColor.rgb, vec3(1.0)) >= 0.01;
    vec3 vertRgb = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(1.0);
    vec3 baseAlbedo = clamp((hasTex ? texColor.rgb : vec3(1.0)) * vertRgb * uPsData[3].rgb, 0.0, 1.0);
    vec3 albedoLin = baseAlbedo * baseAlbedo;

    float roughness = clamp(uPsData[4].x, 0.05, 1.0);
    float metallic = clamp(uPsData[4].y, 0.0, 1.0);
    float ccIntensity = clamp(uPsData[5].x, 0.0, 1.0);
    float ccRough = clamp(uPsData[5].y, 0.04, 1.0);
    float a = roughness * roughness;
    float aCC = ccRough * ccRough;

    float shadowFactor = 1.0;
    if (uPsData[10].x > 0.5) {
        vec3 sp = vLightSpacePos.xyz / max(vLightSpacePos.w, 0.0001);
        vec2 suv = vec2(sp.x * 0.5 + 0.5, 0.5 - sp.y * 0.5);
        float cz = sp.z * 0.5 + 0.5;
        if (suv.x > 0.002 && suv.x < 0.998 && suv.y > 0.002 && suv.y < 0.998 && cz > 0.0 && cz < 1.0) {
            float uvX = (uPsData[11].x > 0.5) ? (suv.x * 0.5) : suv.x;
            float bias = max(uPsData[10].y, 0.0012);
            float cmpZ = cz - bias;
            float d = texture(uShadowMap, vec2(uvX, suv.y)).r;
            shadowFactor = mix(uPsData[10].w, 1.0, (cmpZ <= d) ? 1.0 : 0.0);
        }
    }

    vec3 F0 = mix(vec3(0.04), albedoLin, metallic);
    float NdotV = max(dot(N, V), 0.001);
    vec3 diffBase = albedoLin * ((1.0 - metallic) * (1.0 / PI));

    vec3 Lo = EvalClearcoatLight(N, V, dirL, uPsData[2].rgb * (1.25 * shadowFactor), diffBase, F0,
                                 NdotV, a, roughness, ccIntensity, aCC);

    float areaRadius = uPsData[7].w;
    float areaInt = uPsData[8].w;
    if (areaInt > 0.01 && areaRadius > 0.001) {
        vec3 Lvec = uPsData[7].xyz - vWorldPos;
        float distSq = dot(Lvec, Lvec);
        vec3 R = reflect(-V, N);
        vec3 centerToRay = dot(Lvec, R) * R - Lvec;
        vec3 closestPt = Lvec + centerToRay * clamp(areaRadius * inversesqrt(max(dot(centerToRay, centerToRay), 1e-6)), 0.0, 1.0);
        vec3 L_area = closestPt * inversesqrt(max(dot(closestPt, closestPt), 1e-6));
        float aPrime = clamp(a + areaRadius * 0.5 * inversesqrt(max(distSq, 1e-4)), 0.0025, 1.0);
        float rPrime = clamp(sqrt(aPrime), 0.05, 1.0);
        float aCCPrime = clamp(aCC + areaRadius * 0.5 * inversesqrt(max(distSq, 1e-4)), 0.0016, 1.0);
        float atten = areaInt / (1.0 + 0.08 * distSq);
        Lo += EvalClearcoatLight(N, V, L_area, uPsData[8].rgb * atten, diffBase, F0,
                                 NdotV, aPrime, rPrime, ccIntensity, aCCPrime);
    }

    float ambScale = max(uPsData[2].w, 0.08);
    float iblStrength = uPsData[3].w;
    vec3 baseHemi = mix(vec3(0.52, 0.56, 0.64), vec3(0.95, 0.98, 1.05), N.y * 0.5 + 0.5);
    vec3 ambient = baseHemi * albedoLin * ambScale * (1.0 - 0.55 * metallic);
    vec3 envRefl = vec3(0.0);
    if (iblStrength > 0.01) {
        vec3 R = reflect(-V, N);
        vec3 envSpec = clamp(SampleCubeAtlas(R), 0.0, 1.0);
        envSpec *= envSpec;
        vec3 envIrr = baseHemi * baseHemi * 0.65;
        vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
        vec3 F_ibl = FresnelSchlick(NdotV, F0);
        vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metallic);
        vec3 specBlur = mix(envSpec, envIrr, a);
        float FcIbl = FresnelSchlick(NdotV, vec3(0.04)).r * ccIntensity;
        ambient = (kD_ibl * envIrr * albedoLin * (0.45 * iblStrength) + ambient * (1.0 - 0.5 * iblStrength)) * (1.0 - FcIbl);
        envRefl = specBlur * (F0 * brdf.x + vec3(brdf.y)) * (iblStrength * 1.15 * (1.0 - FcIbl)) +
                  mix(envSpec, envIrr, aCC) * (FcIbl * iblStrength * 1.25);
    }

    vec3 color = ambient + envRefl + Lo + uPsData[9].rgb;
    if (uPsData[9].w < 0.5) {
        color = ToneMapACES(color * 1.18);
        color = sqrt(color);
    }
    fragColor = vec4(max(color, vec3(0.0)), 1.0);
}
