#version 330 core

in vec2 vUV;

uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;

// [0..3] = invViewProj (columns 0..3)
// [4]    = (camPos.xyz, density)
// [5]    = (fogColor.rgb, startDist)
// [6]    = (fogSunColor.rgb, baseHeight)
// [7]    = (fogSunDir.xyz, heightFalloff)
// [8]    = (sunScatter, maxOpacity, ySign, 0.0)
uniform vec4 uFogData[9];

out vec4 fragColor;

void main() {
    vec3 sceneCol = texture(uSceneHDR, vUV).rgb;
    float depth = texture(uDepthTex, vUV).r;
    if (depth >= 0.9998) {
        fragColor = vec4(sceneCol, 1.0);
        return;
    }

    float ySign = uFogData[8].z;
    vec3 ndc = vec3(vUV.x * 2.0 - 1.0, (vUV.y * 2.0 - 1.0) * ySign, depth * 2.0 - 1.0);
    vec4 wp = uFogData[0] * ndc.x + uFogData[1] * ndc.y + uFogData[2] * ndc.z + uFogData[3];
    float invW = 1.0 / max(abs(wp.w), 1e-5);
    vec3 worldPos = wp.xyz * invW;

    vec3 toFrag = worldPos - uFogData[4].xyz;
    float distSq = dot(toFrag, toFrag);
    float invDist = inversesqrt(max(distSq, 1e-5));
    float dist = distSq * invDist;
    vec3 viewDir = toFrag * invDist;

    float fogDist = max(dist - uFogData[5].w, 0.0);
    float heightFactor = exp(-max(worldPos.y - uFogData[6].w, 0.0) * max(uFogData[7].w, 0.0));
    float fogAmt = (1.0 - exp(-fogDist * max(uFogData[4].w, 0.0))) * clamp(heightFactor, 0.05, 1.0);
    fogAmt = clamp(fogAmt, 0.0, clamp(uFogData[8].y, 0.0, 1.0));

    float sunDot = max(dot(viewDir, normalize(uFogData[7].xyz)), 0.0);
    float sun2 = sunDot * sunDot;
    float mie = sun2 * sun2;
    vec3 fogCol = mix(uFogData[5].rgb, uFogData[6].rgb, mie * clamp(uFogData[8].x, 0.0, 1.0));

    fragColor = vec4(mix(sceneCol, fogCol, fogAmt), 1.0);
}
