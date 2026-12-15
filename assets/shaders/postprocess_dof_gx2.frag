#version 330 core

in vec2 vUV;

uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;
uniform sampler2D uHalfDofTex;

// [0] = (passMode: 0=HalfResBokeh, 1=FullResComposite; focusDist, focusRange, maxBlurRadius)
// [1] = (texelX, texelY, nearPlane, farPlane)
uniform vec4 uDofData[2];

out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    float nearZ = max(uDofData[1].z, 0.05);
    float farZ  = max(uDofData[1].w, nearZ + 1.0);
    float depth = texture(uDepthTex, vUV).r;
    float linZ  = LinearizeDepth(depth, nearZ, farZ);

    float focusDist  = max(uDofData[0].y, 0.25);
    float focusRange = max(uDofData[0].z, 0.25);
    float maxRadius  = max(uDofData[0].w, 0.0);
    float coc = clamp(abs(linZ - focusDist) / focusRange, 0.0, 1.0);

    // Skybox ligeramente desenfocado según foco, sin saturar a 1.0
    if (depth >= 0.9995) {
        coc = min(clamp((farZ - focusDist) / focusRange, 0.0, 1.0), 0.65);
    }

    if (uDofData[0].x < 0.5) {
        // Pase 0 (Half-Res 640x384): muestreo disco hexagonal 6-tap desenrollado (sin arrays locales, <=14 GPRs)
        vec2 stepUV = uDofData[1].xy * (maxRadius * coc);
        vec3 acc = texture(uSceneHDR, vUV).rgb;
        float wSum = 1.0;

        vec2 suv = clamp(vUV + vec2(1.000, 0.000) * stepUV, vec2(0.002), vec2(0.998));
        float scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        float w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(0.500, 0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-0.500, 0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-1.000, 0.000) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(-0.500, -0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        suv = clamp(vUV + vec2(0.500, -0.866) * stepUV, vec2(0.002), vec2(0.998));
        scoc = clamp(abs(LinearizeDepth(texture(uDepthTex, suv).r, nearZ, farZ) - focusDist) / focusRange, 0.0, 1.0);
        w = 0.20 + 0.80 * scoc;
        acc += clamp(texture(uSceneHDR, suv).rgb, vec3(0.0), vec3(12.0)) * w; wSum += w;

        fragColor = vec4(acc / max(wSum, 0.0001), coc);
        return;
    }

    // Pase 1 (Full-Res): mezcla nítida entre escena HDR original y DoF half-res según CoC exacto (sin sangrado)
    vec3 sharpCol = texture(uSceneHDR, vUV).rgb;
    vec4 halfBlur = texture(uHalfDofTex, vUV);
    float blendCoc = clamp(coc, 0.0, 1.0);
    fragColor = vec4(mix(sharpCol, halfBlur.rgb, smoothstep(0.06, 0.90, blendCoc)), 1.0);
}
