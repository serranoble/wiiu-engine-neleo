#version 330 core

in vec2 vUV;

uniform sampler2D uDepthTex;

// [0] = (tanHalfFovX, tanHalfFovY, nearPlane, farPlane)
// [1] = (radius, bias, intensity, invWidth)
// [2] = (invHeight, power, 0.0, 0.0)
uniform vec4 uSsaoData[3];

out vec4 fragColor;

vec3 ReconstructViewPos(vec2 uv, float depth) {
    float ndcZ = depth * 2.0 - 1.0;
    float nearZ = uSsaoData[0].z;
    float farZ  = uSsaoData[0].w;
    float linZ  = (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
    vec2 ndcXY  = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    return vec3(ndcXY.x * uSsaoData[0].x * linZ,
                ndcXY.y * uSsaoData[0].y * linZ,
                -linZ);
}

vec2 ProjectViewToUV(vec3 posVS) {
    float invNegZ = 1.0 / max(-posVS.z, 0.001);
    vec2 ndcXY = vec2((posVS.x / max(uSsaoData[0].x, 0.001)) * invNegZ,
                      (posVS.y / max(uSsaoData[0].y, 0.001)) * invNegZ);
    return vec2(ndcXY.x * 0.5 + 0.5, 0.5 - ndcXY.y * 0.5);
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

    // 8 muestras hemisfericas distribuidas y rotadas por IGN (sin textura de ruido)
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
