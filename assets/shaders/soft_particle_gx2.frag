#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
in vec4 vColor;
in vec4 vLightSpacePos;
in vec3 vLocalPos;

uniform sampler2D uTexture;
uniform sampler2D uSceneDepth;

// [0] = (tintR, tintG, tintB, alpha)
// [1] = (nearPlane, farPlane, softRange, invViewportX)
// [2] = (invViewportY, useSoftFade, isSmoke, useTexture)
uniform vec4 uSoftData[3];

out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec2 centered = vTexCoord * 2.0 - vec2(1.0);
    float rSq = dot(centered, centered);
    if (rSq >= 1.0) {
        discard;
    }

    float radial = clamp(1.0 - rSq, 0.0, 1.0);
    radial *= radial;

    float texMask = 1.0;
    vec3 texRGB = vec3(1.0);
    if (uSoftData[2].w > 0.5) {
        vec4 s = texture(uTexture, vTexCoord);
        texRGB = s.rgb;
        texMask = s.a;
    }

    float softFade = 1.0;
    if (uSoftData[2].y > 0.5) {
        vec2 screenUV = gl_FragCoord.xy * vec2(uSoftData[1].w, uSoftData[2].x);
        float sceneRaw = texture(uSceneDepth, clamp(screenUV, vec2(0.001), vec2(0.999))).r;
        float nearZ = max(uSoftData[1].x, 0.05);
        float farZ  = max(uSoftData[1].y, nearZ + 1.0);
        float sceneZ = LinearizeDepth(sceneRaw, nearZ, farZ);
        float partZ  = LinearizeDepth(gl_FragCoord.z, nearZ, farZ);
        float softRange = max(uSoftData[1].z, 0.05);
        softFade = smoothstep(0.0, softRange, sceneZ - partZ);
    }

    float alpha = clamp(radial * texMask * uSoftData[0].a * softFade, 0.0, 1.0);
    vec3 col = uSoftData[0].rgb * texRGB;
    if (uSoftData[2].z < 0.5) {
        // Fuego emisivo HDR (núcleo más cálido/brillante)
        col *= (1.1 + 1.6 * radial);
    }
    fragColor = vec4(col, alpha);
}
