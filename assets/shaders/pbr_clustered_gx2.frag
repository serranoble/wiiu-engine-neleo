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

// [0] = (camPos.xyz, invNear)
// [1] = (dirLightDir.xyz, logScale)
// [2] = (dirLightColor.rgb, heatmapMode)
// [3] = (albedoTint.rgba)
// [4] = (roughness, metallic, uvTiling, ambientIntensity)
// [5] = (emissive.rgb, clusteredEnabled)
// [6] = (lightBoundsMin.xyz, maxLightRadius)
// [7] = (lightBoundsExtent.xyz, maxLightIntensity)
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
