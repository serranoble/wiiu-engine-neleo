#version 330 core

in vec2 vTexCoord;
in vec4 vColor;
in float vSoftRange;

uniform sampler2D uSceneDepth;
// [0] = (nearPlane, farPlane, invViewportW, invViewportH)
// [1] = (useSoftFade, isStreak, 0.0, 0.0)
uniform vec4 uBatchPsData[2];

out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec2 p = vTexCoord * 2.0 - 1.0;
    float shape = 0.0;
    if (uBatchPsData[1].y > 0.5) {
        // Estela de lluvia/spray alargada
        float xMask = clamp(1.0 - abs(p.x), 0.0, 1.0);
        float yMask = clamp(1.0 - p.y * p.y, 0.0, 1.0);
        shape = xMask * yMask;
    } else {
        float r2 = dot(p, p);
        if (r2 >= 1.0) discard;
        float t = 1.0 - r2;
        shape = t * t;
    }

    float fade = 1.0;
    float sr = abs(vSoftRange);
    if (uBatchPsData[1].x > 0.5 && sr > 0.01) {
        vec2 suv = clamp(gl_FragCoord.xy * uBatchPsData[0].zw, vec2(0.001), vec2(0.999));
        float nearZ = max(uBatchPsData[0].x, 0.05);
        float farZ = max(uBatchPsData[0].y, nearZ + 1.0);
        float sceneZ = LinearizeDepth(texture(uSceneDepth, suv).r, nearZ, farZ);
        float partZ = LinearizeDepth(gl_FragCoord.z, nearZ, farZ);
        fade = clamp((sceneZ - partZ) / sr, 0.0, 1.0);
        fade = fade * fade * (3.0 - 2.0 * fade);
    }

    float outA = clamp(shape * fade * vColor.a, 0.0, 1.0);
    if (outA < 0.005) discard;
    fragColor = vec4(vColor.rgb, outA);
}
