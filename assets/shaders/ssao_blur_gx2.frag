#version 330 core

in vec2 vUV;

uniform sampler2D uSsaoTex;

// [0] = (dirTexelX, dirTexelY, depthSigma, 0.0)
uniform vec4 uBlurData[1];

out vec4 fragColor;

void main() {
    vec4 center = texture(uSsaoTex, vUV);
    float cAO = center.r;
    float cZ  = center.g;
    if (cZ >= 0.998) {
        fragColor = center;
        return;
    }

    vec2 stepUV = uBlurData[0].xy;
    float invSigma = max(uBlurData[0].z, 12.0);
    float accumAO = cAO * 0.28;
    float accumW  = 0.28;

    const float kWeights[4] = float[4](0.12, 0.24, 0.24, 0.12);
    const float kOffsets[4] = float[4](-2.0, -1.0, 1.0, 2.0);

    for (int i = 0; i < 4; ++i) {
        vec2 suv = clamp(vUV + stepUV * kOffsets[i], vec2(0.001), vec2(0.999));
        vec4 s = texture(uSsaoTex, suv);
        float dz = abs(s.g - cZ) * invSigma;
        float w = kWeights[i] * exp(-dz * dz);
        accumAO += s.r * w;
        accumW  += w;
    }

    fragColor = vec4(accumAO / max(accumW, 0.0001), cZ, 0.0, 1.0);
}
