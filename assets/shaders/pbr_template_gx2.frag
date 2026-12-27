#version 330 core

// ============================================================================
// [OPT-457] Fuente Canonica PBR Parametrizada (Compile-Time Permutations)
// Macros inyectadas por tools/CookShaders.py:
//   USE_MULTILIGHT : 0 (solo direccional, uPsData[6]) | 1 (4 puntuales + spot)
//   USE_NORMAL_MAP : 0 (malla lisa, 0 dFdx/dFdy)      | 1 (bump TBN analitico)
//   USE_SHADOWS    : 0 (sin shadow map)               | 1 (PCF + uShadowMap)
// ============================================================================

#ifndef USE_MULTILIGHT
#define USE_MULTILIGHT 0
#endif
#ifndef USE_NORMAL_MAP
#define USE_NORMAL_MAP 0
#endif
#ifndef USE_SHADOWS
#define USE_SHADOWS 0
#endif

// Sin layout(location=...) para coincidir con pbr_mesh_gx2.vert (#version 330 core)
// y garantizar enlace por nombre en CafeGLSL (SPI_PS_INPUT_CNTL).
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;
in vec4 vLightSpacePos;
#if USE_SHADOWS
in vec4 vLightSpacePos1;
#endif
in vec3 vLocalPos;

out vec4 fragColor;

uniform sampler2D uTexture;
uniform sampler2D uSkybox;
uniform sampler2D uBrdfLUT;
#if USE_SHADOWS
uniform sampler2D uShadowMap;
#if USE_MULTILIGHT
uniform vec4 uPsData[34];
#define SHADOW_DATA_IDX 24
#define CSM_DATA_IDX 25
#define SH_DATA_IDX 26
#define EMISSIVE_HDR_IDX 33
#else
uniform vec4 uPsData[16];
#define SHADOW_DATA_IDX 6
#define CSM_DATA_IDX 7
#define SH_DATA_IDX 8
#define EMISSIVE_HDR_IDX 15
#endif
#elif USE_MULTILIGHT
uniform vec4 uPsData[32];
#define SH_DATA_IDX 24
#define EMISSIVE_HDR_IDX 31
#else
uniform vec4 uPsData[14];
#define SH_DATA_IDX 6
#define EMISSIVE_HDR_IDX 13
#endif

vec3 EvalSHIrradianceL2(vec3 N) {
    vec4 n1 = vec4(N, 1.0);
    vec4 vB = N.xyzz * N.yzzx;
    vec3 x1 = vec3(
        dot(uPsData[SH_DATA_IDX + 0], n1),
        dot(uPsData[SH_DATA_IDX + 1], n1),
        dot(uPsData[SH_DATA_IDX + 2], n1)
    );
    vec3 x2 = vec3(
        dot(uPsData[SH_DATA_IDX + 3], vB),
        dot(uPsData[SH_DATA_IDX + 4], vB),
        dot(uPsData[SH_DATA_IDX + 5], vB)
    );
    float vC = N.x * N.x - N.y * N.y;
    return max(x1 + x2 + uPsData[SH_DATA_IDX + 6].rgb * vC, vec3(0.0));
}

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

vec3 EvalPBRLightFast(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 diffBase, vec3 F0,
                      float specScale, float a2m1, float k, float inv1mK) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);

    vec3 hv = V + L;
    vec3 H = hv * inversesqrt(max(dot(hv, hv), 1e-6));
    float NdotH = max(dot(N, H), 0.0);
    float denom = NdotH * NdotH * a2m1 + 1.0;
    // [OPT-468] 1 sola division RCP en unidad trascendental T de AMD Latte (fusiona GGX + Smith)
    float specScalar = (specScale * NdotL) / max((denom * denom) * (NdotL * inv1mK + k), 0.00001);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 spec = F * specScalar;
    vec3 diff = diffBase * (vec3(1.0) - F) * NdotL;
    return (diff + spec) * radiance;
}

vec3 EvalBlinnPhongLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float shininess, vec3 specColor) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);

    vec3 H = normalize(V + L);
    float spec = pow(max(dot(N, H), 0.0), shininess);
    return (albedo * NdotL + specColor * spec) * radiance;
}

#if USE_SHADOWS
float ComputeDirectionalShadow(vec4 lightSpacePos0, vec4 lightSpacePos1, vec3 N, vec3 L, out float outCascadeIdx) {
    outCascadeIdx = 0.0;
    float shadowMode = uPsData[SHADOW_DATA_IDX].x;
    if (shadowMode < 0.5) return 1.0;

    float csmEnabled = uPsData[CSM_DATA_IDX].x;
    vec4 activeLSP = lightSpacePos0;
    if (csmEnabled > 0.5) {
        vec3 camDiff = uPsData[0].xyz - vWorldPos;
        if (dot(camDiff, camDiff) > uPsData[CSM_DATA_IDX].y) {
            activeLSP = lightSpacePos1;
            outCascadeIdx = 1.0;
        }
    }

    vec3 projCoords = activeLSP.xyz / max(activeLSP.w, 0.0001);
    vec2 localUV = vec2(projCoords.x * 0.5 + 0.5, 0.5 - projCoords.y * 0.5);
    float currentDepth = projCoords.z * 0.5 + 0.5;

    if (localUV.x <= 0.002 || localUV.x >= 0.998 ||
        localUV.y <= 0.002 || localUV.y >= 0.998 ||
        currentDepth >= 1.0 || currentDepth <= 0.0) {
        return 1.0;
    }

    vec2 shadowUV = localUV;
    float uvMinX = 0.001;
    float uvMaxX = 0.999;
    vec2 texelStep = vec2(max(uPsData[SHADOW_DATA_IDX].z, 1.0 / 2048.0));
    if (csmEnabled > 0.5) {
        uvMinX = outCascadeIdx * 0.5 + 0.001;
        uvMaxX = outCascadeIdx * 0.5 + 0.499;
        shadowUV.x = clamp(outCascadeIdx * 0.5 + localUV.x * 0.5, uvMinX, uvMaxX);
        texelStep = max(uPsData[CSM_DATA_IDX].zw, vec2(1.0 / 2048.0));
    }

    float baseBias = uPsData[SHADOW_DATA_IDX].y;
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    float bias = (baseBias > 0.00001) ? max(baseBias * (1.0 - NdotL) * 2.5, baseBias) : 0.0;
    if (outCascadeIdx > 0.5) {
        bias *= 1.35;
    }
    float minLit = uPsData[SHADOW_DATA_IDX].w;
    float cmpZ = currentDepth - bias;

    float lit = 1.0;
    if (shadowMode < 1.5) {
        float closestDepth = texture(uShadowMap, shadowUV).r;
        lit = (cmpZ <= closestDepth) ? 1.0 : 0.0;
    } else if (shadowMode < 2.5) {
        // [OPT-467] PCF 4-tap Rotated Grid
        vec2 o1 = vec2( 0.75,  0.35) * texelStep;
        vec2 o2 = vec2(-0.35,  0.75) * texelStep;
        float s0 = (cmpZ <= texture(uShadowMap, vec2(clamp(shadowUV.x + o1.x, uvMinX, uvMaxX), shadowUV.y + o1.y)).r) ? 1.0 : 0.0;
        float s1 = (cmpZ <= texture(uShadowMap, vec2(clamp(shadowUV.x - o1.x, uvMinX, uvMaxX), shadowUV.y - o1.y)).r) ? 1.0 : 0.0;
        float s2 = (cmpZ <= texture(uShadowMap, vec2(clamp(shadowUV.x + o2.x, uvMinX, uvMaxX), shadowUV.y + o2.y)).r) ? 1.0 : 0.0;
        float s3 = (cmpZ <= texture(uShadowMap, vec2(clamp(shadowUV.x - o2.x, uvMinX, uvMaxX), shadowUV.y - o2.y)).r) ? 1.0 : 0.0;
        lit = (s0 + s1 + s2 + s3) * 0.25;
    } else if (shadowMode < 4.5) {
        // [OPT-467] PCF 3x3 9-tap
        float sum = 0.0;
        vec2 step3 = texelStep * 1.4;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                vec2 uv = shadowUV + vec2(float(x), float(y)) * step3;
                uv.x = clamp(uv.x, uvMinX, uvMaxX);
                float d = texture(uShadowMap, uv).r;
                sum += (cmpZ <= d) ? 1.0 : 0.0;
            }
        }
        lit = sum * (1.0 / 9.0);
    } else {
        // [RTR4 Cap. 7.5-7.6] PCF Poisson Disk 8-tap rotado con Interleaved Gradient Noise (IGN)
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
#endif

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uPsData[0].xyz - vWorldPos);
    vec3 dirL = normalize(uPsData[1].xyz);
    bool useBlinnPhong = (uPsData[0].w > 0.5);

    vec4 texColor = texture(uTexture, vTexCoord);
    if (uPsData[3].w > 0.5 && texColor.a < 0.5) {
        discard;
    }
    bool hasTex = dot(texColor.rgb, vec3(1.0)) >= 0.01;
    bool isTangentNormalMap = (uPsData[4].y > 1.5);
    vec3 vertRgb = (dot(vColor.rgb, vec3(1.0)) > 0.001) ? vColor.rgb : vec3(1.0);
    vec3 baseAlbedo = clamp(((hasTex && !isTangentNormalMap) ? texColor.rgb : vec3(1.0)) * vertRgb * uPsData[3].rgb, 0.0, 1.0);
    vec3 albedoLin = baseAlbedo * baseAlbedo;

#if USE_NORMAL_MAP
    float normalMapEnabled = uPsData[4].y;
    float bumpScale = uPsData[4].z;
    if (normalMapEnabled > 0.5 && hasTex && bumpScale > 0.01) {
        vec3 dPosX = dFdx(vWorldPos);
        vec3 dPosY = dFdy(vWorldPos);
        vec3 r1 = cross(dPosY, N);
        vec3 r2 = cross(N, dPosX);
        float det = dot(dPosX, r1);
        if (isTangentNormalMap) {
            if (abs(det) > 1e-6) {
                vec2 dUvX = dFdx(vTexCoord);
                vec2 dUvY = dFdy(vTexCoord);
                float detSign = (det >= 0.0) ? 1.0 : -1.0;
                vec3 T = (r1 * dUvX.x + r2 * dUvY.x) * detSign;
                vec3 B = (r1 * dUvX.y + r2 * dUvY.y) * detSign;
                float maxTB = max(dot(T, T), dot(B, B));
                if (maxTB > 1e-10) {
                    float invMax = inversesqrt(maxTB);
                    vec3 tn = texColor.xyz * 2.0 - 1.0;
                    tn.xy *= bumpScale;
                    vec3 pertN = T * (invMax * tn.x) + B * (invMax * tn.y) + N * max(tn.z, 0.05);
                    N = pertN * inversesqrt(max(dot(pertN, pertN), 1e-12));
                }
            }
        } else {
            // [OPT-467] Screen-Space Bump Mapping de 1 sola lectura de textura (Mikkelsen):
            // Elimina 2 texture fetches + dFdx/dFdy(UV) + mat3 TBN por pixel (-66% presion TMU en AMD Latte).
            float hC = dot(texColor.rgb, vec3(0.299, 0.587, 0.114));
            vec3 surfGrad = sign(det) * (dFdx(hC) * r1 + dFdy(hC) * r2);
            vec3 bumped = abs(det) * N - surfGrad * (bumpScale * 0.25);
            N = bumped * inversesqrt(max(dot(bumped, bumped), 1e-12));
        }
    }
#endif

#if USE_SHADOWS
    float cascadeIdx = 0.0;
    float shadowFactor = ComputeDirectionalShadow(vLightSpacePos, vLightSpacePos1, N, dirL, cascadeIdx);
    float sMode = uPsData[SHADOW_DATA_IDX].x;
    if (sMode > 3.5 && sMode < 4.5) {
        vec3 dbgCol = mix(vec3(0.08, 0.12, 0.28), vec3(0.95, 0.96, 0.98), shadowFactor);
        fragColor = vec4(dbgCol, 1.0);
        return;
    }
    if (sMode > 5.5) {
        vec3 cTint = (cascadeIdx < 0.5) ? vec3(0.25, 0.92, 0.42) : vec3(0.28, 0.62, 0.98);
        fragColor = vec4(cTint * mix(0.22, 1.0, shadowFactor), 1.0);
        return;
    }
    vec3 dirRad = uPsData[2].rgb * (1.25 * shadowFactor);
#else
    vec3 dirRad = uPsData[2].rgb * 1.25;
#endif

    float roughness = clamp(uPsData[5].x, 0.05, 1.0);
    float metallic = clamp(uPsData[5].y, 0.0, 1.0);
    float iblStrength = uPsData[4].x;
    float ambScale = max(uPsData[4].w, 0.08);
    vec3 baseHemi = mix(vec3(0.52, 0.56, 0.64), vec3(0.95, 0.98, 1.05), N.y * 0.5 + 0.5);
    float shW = clamp(uPsData[SH_DATA_IDX + 6].w, 0.0, 1.0);
    vec3 shIrr = (shW > 0.001) ? EvalSHIrradianceL2(N) : vec3(0.0);
    vec3 hemiColor = (shW > 0.001) ? mix(baseHemi, shIrr, shW) : baseHemi;

#if USE_MULTILIGHT
    int numPoints = int(uPsData[5].z + 0.5);
    float spotIntensity = uPsData[5].w;
#endif

    if (useBlinnPhong) {
        float shininess = mix(128.0, 8.0, roughness);
        vec3 specColor = mix(vec3(0.45), baseAlbedo, metallic);
        vec3 Lo = EvalBlinnPhongLight(N, V, dirL, dirRad, baseAlbedo, shininess, specColor);

#if USE_MULTILIGHT
        for (int i = 0; i < 4; ++i) {
            if (i >= numPoints) break;
            vec4 pPosRad = uPsData[6 + i];
            vec4 pColInt = uPsData[10 + i];
            vec3 toLight = pPosRad.xyz - vWorldPos;
            float distSq = dot(toLight, toLight);
            float radius = max(pPosRad.w, 0.1);
            if (distSq < radius * radius) {
                float invDist = inversesqrt(max(distSq, 1e-6));
                float dist = distSq * invDist;
                vec3 L = toLight * invDist;
                float falloff = clamp(1.0 - (dist / radius), 0.0, 1.0);
                float atten = (falloff * falloff) / (1.0 + 0.08 * distSq);
                Lo += EvalBlinnPhongLight(N, V, L, pColInt.rgb * (pColInt.w * atten), baseAlbedo, shininess, specColor);
            }
        }

        if (spotIntensity > 0.01) {
            vec3 toSpot = uPsData[14].xyz - vWorldPos;
            float distSq = dot(toSpot, toSpot);
            float spotRange = max(uPsData[14].w, 0.1);
            if (distSq < spotRange * spotRange) {
                float invDist = inversesqrt(max(distSq, 1e-6));
                vec3 L = toSpot * invDist;
                vec3 spotDir = normalize(uPsData[15].xyz);
                float coneT = clamp((dot(-L, spotDir) - uPsData[16].w) / max(uPsData[15].w - uPsData[16].w, 0.001), 0.0, 1.0);
                float falloff = clamp(1.0 - (distSq * invDist) / spotRange, 0.0, 1.0);
                Lo += EvalBlinnPhongLight(N, V, L, uPsData[16].rgb * (uPsData[23].x * (coneT * coneT * (3.0 - 2.0 * coneT)) * (falloff * falloff)),
                                          baseAlbedo, shininess, specColor);
            }
        }
#endif

        vec3 color = clamp(baseAlbedo * (hemiColor * ambScale) + Lo, 0.0, 1.0);
        fragColor = vec4(color, 1.0);
        return;
    }

    // Ruta PBR Cook-Torrance pre-factorizada para AMD Latte VLIW5 [OPT-468: 1 RCP/luz]
#if !USE_MULTILIGHT
    float gWet = clamp(uPsData[1].w, 0.0, 1.0);
    float puddleNoise = fract(vWorldPos.x * 0.037 + vWorldPos.z * 0.023);
    float puddleMask = gWet * step(0.75, N.y) * clamp(1.0 - abs(puddleNoise - 0.5) * 3.0, 0.0, 1.0);
    float wetMask = max(gWet * (1.0 - metallic) * clamp(roughness * 2.0 - 0.7, 0.0, 1.0), puddleMask);
    albedoLin *= 1.0 - 0.28 * wetMask;
    roughness = mix(roughness, mix(max(0.10, roughness * 0.30), 0.04, puddleMask), wetMask);
#else
    float wetMask = clamp(uPsData[1].w, 0.0, 1.0) * (1.0 - metallic) * smoothstep(0.35, 0.85, roughness);
    albedoLin *= mix(1.0, 0.72, wetMask);
    roughness = mix(roughness, max(0.10, roughness * 0.30), wetMask);
#endif
    vec3 F0 = mix(vec3(0.04), albedoLin, metallic);
    float NdotV = max(dot(N, V), 0.001);
#if USE_NORMAL_MAP
    // Geometric Specular AA (Kaplanyan/Toksvig ligero sobre normales perturbadas, RTR4 Cap. 9.13)
    vec3 dNdx = dFdx(N);
    vec3 dNdy = dFdy(N);
    float nVar = min(max(dot(dNdx, dNdx), dot(dNdy, dNdy)), 0.09);
    float effRoughness = clamp(roughness + nVar, 0.05, 1.0);
#else
    float effRoughness = roughness;
#endif
    float a = effRoughness * effRoughness;
    float a2 = a * a;
    float a2m1 = a2 - 1.0;
    float r1 = effRoughness + 1.0;
    float k = (r1 * r1) * 0.125;
    float inv1mK = 1.0 - k;
    float ggxV = NdotV / (NdotV * inv1mK + k);
    float specScale = (a2 * (0.25 / PI)) * (ggxV / NdotV);
    vec3 diffBase = albedoLin * ((1.0 - metallic) * (1.0 / PI));

    vec3 Lo = EvalPBRLightFast(N, V, dirL, dirRad, diffBase, F0, specScale, a2m1, k, inv1mK);

#if USE_MULTILIGHT
    for (int i = 0; i < 4; ++i) {
        if (i >= numPoints) break;
        vec4 pPosRad = uPsData[6 + i];
        vec4 pColInt = uPsData[10 + i];
        vec3 toLight = pPosRad.xyz - vWorldPos;
        float distSq = dot(toLight, toLight);
        float radius = max(pPosRad.w, 0.1);
        if (distSq < radius * radius) {
            float invDist = inversesqrt(max(distSq, 1e-6));
            float dist = distSq * invDist;
            vec3 L = toLight * invDist;
            float falloff = clamp(1.0 - (dist / radius), 0.0, 1.0);
            float atten = (falloff * falloff) / (1.0 + 0.08 * distSq);
            vec3 rad = pColInt.rgb * (pColInt.w * atten);
            Lo += EvalPBRLightFast(N, V, L, rad, diffBase, F0, specScale, a2m1, k, inv1mK);
        }
    }

    if (spotIntensity > 0.01) {
        for (int s = 0; s < 3; ++s) {
            float sInt = (s == 0) ? uPsData[23].x : ((s == 1) ? uPsData[23].y : uPsData[23].z);
            vec4 sPosRange = (s == 0) ? uPsData[14] : ((s == 1) ? uPsData[17] : uPsData[20]);
            vec4 sDirInner = (s == 0) ? uPsData[15] : ((s == 1) ? uPsData[18] : uPsData[21]);
            vec4 sColOuter = (s == 0) ? uPsData[16] : ((s == 1) ? uPsData[19] : uPsData[22]);
            vec3 toSpot = sPosRange.xyz - vWorldPos;
            float distSq = dot(toSpot, toSpot);
            float spotRange = max(sPosRange.w, 0.1);
            if (sInt > 0.01 && distSq < spotRange * spotRange) {
                float invDist = inversesqrt(max(distSq, 1e-6));
                vec3 L = toSpot * invDist;
                vec3 spotDir = sDirInner.xyz * inversesqrt(max(dot(sDirInner.xyz, sDirInner.xyz), 1e-6));
                float coneT = clamp((dot(-L, spotDir) - sColOuter.w) / max(sDirInner.w - sColOuter.w, 0.001), 0.0, 1.0);
                float falloff = clamp(1.0 - (distSq * invDist) / spotRange, 0.0, 1.0);
                Lo += EvalPBRLightFast(N, V, L, sColOuter.rgb * (sInt * (coneT * coneT * (3.0 - 2.0 * coneT)) * (falloff * falloff)),
                                       diffBase, F0, specScale, a2m1, k, inv1mK);
            }
        }
    }
#endif

    vec3 ambient = hemiColor * albedoLin * ambScale * (1.0 - 0.55 * metallic);
    vec3 envRefl = vec3(0.0);
    if (iblStrength > 0.01) {
        // Specular IBL Split-Sum (Karis BRDF LUT + irradiance hemisferica/SH)
        vec3 R = reflect(-V, N);
        vec3 envSpecS = clamp(SampleCubeAtlas(R), 0.0, 1.0);
        vec3 envSpec = envSpecS * envSpecS;
        vec3 envIrr  = baseHemi * baseHemi * 0.65;
        if (shW > 0.001) {
            envIrr = mix(envIrr, shIrr, shW);
        }
        vec2 brdf = texture(uBrdfLUT, vec2(NdotV, effRoughness)).rg;
        vec3 F_ibl = FresnelSchlick(NdotV, F0);
        vec3 kD_ibl = (vec3(1.0) - F_ibl) * (1.0 - metallic);
        vec3 specBlur = mix(envSpec, envIrr, a);
        ambient = kD_ibl * envIrr * albedoLin * (0.45 * iblStrength) + ambient * (1.0 - 0.5 * iblStrength);
        envRefl = specBlur * (F0 * brdf.x + vec3(brdf.y)) * (iblStrength * 1.15);
    }
    vec3 color = ambient + envRefl + Lo + uPsData[EMISSIVE_HDR_IDX].rgb;
    if (uPsData[EMISSIVE_HDR_IDX].w < 0.5) {
        color = ToneMapACES(color * 1.18);
        color = sqrt(color);
    }

    fragColor = vec4(max(color, vec3(0.0)), 1.0);
}
