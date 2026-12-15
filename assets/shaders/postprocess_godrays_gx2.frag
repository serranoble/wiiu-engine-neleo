#version 330 core

in vec2 vUV;

uniform sampler2D uDepthTex;

// [0] = (sunUV.x, sunUV.y, density, decay)
// [1] = (weight, exposure, sunVisible, 0.0)
uniform vec4 uGodRaysData[2];

out vec4 fragColor;

void main() {
    vec2 sunUV = uGodRaysData[0].xy;
    float density = clamp(uGodRaysData[0].z, 0.1, 1.25);
    float decay   = clamp(uGodRaysData[0].w, 0.70, 0.99);
    float weight  = uGodRaysData[1].x;
    float exposure = uGodRaysData[1].y * step(0.5, uGodRaysData[1].z);

    vec2 deltaUV = (vUV - sunUV) * (density * 0.125);
    vec2 aspect = vec2(1.7778, 1.0);
    float illumDecay = weight;
    float raySum = 0.0;

    // 8 pasos radiales con decaimiento multiplicativo (ocupación óptima R700 <= 12 GPRs)
    for (int i = 1; i <= 8; ++i) {
        vec2 suv = clamp(vUV - deltaUV * float(i), vec2(0.002), vec2(0.998));
        float skyMask = step(0.9985, texture(uDepthTex, suv).r);
        vec2 sToSun = (suv - sunUV) * aspect;
        float sunCore = exp2(-dot(sToSun, sToSun) * 42.0);
        raySum += skyMask * sunCore * illumDecay;
        illumDecay *= decay;
    }

    vec2 toSun = (vUV - sunUV) * aspect;
    float distAtten = exp2(-dot(toSun, toSun) * 5.5);
    float intensity = clamp(raySum * exposure * distAtten * 1.45, 0.0, 1.15);
    fragColor = vec4(vec3(1.00, 0.80, 0.48) * intensity, 1.0);
}
