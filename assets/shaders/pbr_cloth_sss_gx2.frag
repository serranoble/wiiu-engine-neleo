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

vec3 EvalClothSSSLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedoLin, vec3 diffBase,
                       vec3 F0, float NdotV, float a, float sheenInt, float sssInt, vec3 sssTint) {
    float rawNdotL = dot(N, L);
    float NdotL = max(rawNdotL, 0.0);

    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotH = max(dot(N, H), 0.0);
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float specBase = (a2 / (PI * max(denom * denom, 0.00001))) * 0.25 * NdotL;

    // Cloth Sheen retroreflectivo estilo Charlie sin pow() costoso (RTR4 Cap. 9.10)
    float sin2 = max(1.0 - NdotH * NdotH, 0.001);
    float sheenD = sin2 * sin2 * (0.45 * sheenInt);
    vec3 sheenTint = mix(vec3(0.85, 0.88, 0.96), albedoLin, 0.35);

    // Subsurface Scattering: Wrap Diffuse + Back-Translucency (RTR4 Cap. 9.9)
    float wrap = 0.45 * sssInt;
    float wrapNdotL = clamp((rawNdotL + wrap) / ((1.0 + wrap) * (1.0 + wrap)), 0.0, 1.0);
    vec3 backH = L + N * 0.45;
    backH = backH * inversesqrt(max(dot(backH, backH), 1e-6));
    float backDot = clamp(dot(V, -backH), 0.0, 1.0);
    float backTrans = (backDot * backDot * backDot) * (0.55 * sssInt);

    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 diff = diffBase * (vec3(1.0) - F) * NdotL;
    vec3 sssContrib = albedoLin * sssTint * (wrapNdotL * 0.38 * sssInt + backTrans);
    vec3 specContrib = F * specBase + sheenTint * (sheenD * NdotL);
    return (diff + sssContrib + specContrib) * radiance;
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

    float roughness = clamp(uPsData[4].x, 0.08, 1.0);
    float metallic = clamp(uPsData[4].y, 0.0, 1.0);
    float sheenInt = clamp(uPsData[5].z, 0.0, 1.5);
    float sssInt = clamp(uPsData[5].w, 0.0, 1.5);
    vec3 sssTint = vec3(uPsData[6].z, uPsData[6].w, (uPsData[9].w > 0.001) ? uPsData[9].w : 0.16);
    float a = roughness * roughness;

    vec3 F0 = mix(vec3(0.04), albedoLin, metallic);
    float NdotV = max(dot(N, V), 0.001);
    vec3 diffBase = albedoLin * ((1.0 - metallic) * (1.0 / PI));

    vec3 Lo = EvalClothSSSLight(N, V, dirL, uPsData[2].rgb * 1.25, albedoLin, diffBase,
                                F0, NdotV, a, sheenInt, sssInt, sssTint);

    float areaRadius = uPsData[7].w;
    float areaInt = uPsData[8].w;
    if (areaInt > 0.01 && areaRadius > 0.001) {
        vec3 Lvec = uPsData[7].xyz - vWorldPos;
        float distSq = dot(Lvec, Lvec);
        vec3 R = reflect(-V, N);
        vec3 centerToRay = dot(Lvec, R) * R - Lvec;
        vec3 closestPt = Lvec + centerToRay * clamp(areaRadius * inversesqrt(max(dot(centerToRay, centerToRay), 1e-6)), 0.0, 1.0);
        vec3 L_area = closestPt * inversesqrt(max(dot(closestPt, closestPt), 1e-6));
        float aPrime = clamp(a + areaRadius * 0.5 * inversesqrt(max(distSq, 1e-4)), 0.0064, 1.0);
        float atten = areaInt / (1.0 + 0.08 * distSq);
        Lo += EvalClothSSSLight(N, V, L_area, uPsData[8].rgb * atten, albedoLin, diffBase,
                                F0, NdotV, aPrime, sheenInt, sssInt, sssTint);
    }

    float ambScale = max(uPsData[2].w, 0.08);
    float iblStrength = uPsData[3].w;
    vec3 baseHemi = mix(vec3(0.52, 0.56, 0.64), vec3(0.95, 0.98, 1.05), N.y * 0.5 + 0.5);
    vec3 ambient = baseHemi * albedoLin * ambScale;
    vec3 envRefl = vec3(0.0);
    if (iblStrength > 0.01) {
        vec3 R = reflect(-V, N);
        vec3 envSpec = clamp(SampleCubeAtlas(R), 0.0, 1.0);
        envSpec *= envSpec;
        vec3 envIrr = baseHemi * baseHemi * 0.65;
        vec2 brdf = texture(uBrdfLUT, vec2(NdotV, roughness)).rg;
        vec3 F_ibl = FresnelSchlick(NdotV, F0);
        vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metallic);
        float fGraz = clamp(1.0 - NdotV, 0.0, 1.0);
        float fGraz2 = fGraz * fGraz;
        float sheenRim = (fGraz2 * fGraz2 * fGraz) * sheenInt * 0.35;
        ambient = kD_ibl * envIrr * albedoLin * (0.48 * iblStrength) + ambient * (1.0 - 0.5 * iblStrength);
        envRefl = mix(envSpec, envIrr, a) * (F0 * brdf.x + vec3(brdf.y)) * (iblStrength * 1.15) +
                  envIrr * (sheenRim * iblStrength);
    }

    vec3 color = ToneMapACES((ambient + envRefl + Lo + uPsData[9].rgb) * 1.18);
    fragColor = vec4(sqrt(color), 1.0);
}
