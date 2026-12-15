#version 330 core

uniform sampler2D uTexture;
uniform sampler2D uSceneDepth;

// [0..3] = columnas de (invDecalModel * invViewProj)
// [4]    = (tint.rgb, alpha)
// [5]    = (invViewportW, invViewportH, ndcYScale, ndcYBias)
// [6]    = (hasTexture, depthSoftness, 0.0, 0.0)
uniform vec4 uDecalPsData[7];

out vec4 fragColor;

void main() {
    vec2 screenUV = gl_FragCoord.xy * uDecalPsData[5].xy;
    float sceneDepthRaw = texture(uSceneDepth, clamp(screenUV, vec2(0.001), vec2(0.999))).r;
    if (sceneDepthRaw >= 0.9999) {
        discard;
    }

    float ndcX = screenUV.x * 2.0 - 1.0;
    float ndcY = screenUV.y * uDecalPsData[5].z + uDecalPsData[5].w;
    float ndcZ = sceneDepthRaw * 2.0 - 1.0;

    vec4 localH = uDecalPsData[0] * ndcX +
                  uDecalPsData[1] * ndcY +
                  uDecalPsData[2] * ndcZ +
                  uDecalPsData[3];
    if (abs(localH.w) < 1e-5) {
        discard;
    }

    vec3 localPos = localH.xyz / localH.w;
    if (abs(localPos.x) > 0.5 || abs(localPos.y) > 0.5 || abs(localPos.z) > 0.5) {
        discard;
    }

    vec2 uv = localPos.xz + vec2(0.5);
    float yFade = smoothstep(0.5, 0.35, abs(localPos.y));

    vec4 texCol = vec4(1.0);
    if (uDecalPsData[6].x > 0.5) {
        texCol = texture(uTexture, clamp(uv, vec2(0.0), vec2(1.0)));
    } else {
        vec2 p = localPos.xz * 2.0;
        float r2 = dot(p, p);
        if (r2 >= 1.0) {
            discard;
        }
        float ring = 1.0 - r2;
        texCol = vec4(vec3(0.85 + 0.15 * ring), smoothstep(0.0, 0.35, ring));
    }

    float outAlpha = texCol.a * uDecalPsData[4].a * yFade;
    if (outAlpha < 0.01) {
        discard;
    }
    fragColor = vec4(texCol.rgb * uDecalPsData[4].rgb, outAlpha);
}
