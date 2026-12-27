#version 330 core

in vec2 vUV;

uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;

// [0..3] = columnas 0..3 de uReprojMat (prevVP * invCurrVP)
// [4]    = (strength, maxVel, invW, invH)
// [5]    = (ndcYSign: -1.0 GX2, +1.0 GL; 0.0; 0.0; 0.0)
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

    // 5 taps simetricos estilo Kawase con rechazo de discontinuidades de profundidad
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
