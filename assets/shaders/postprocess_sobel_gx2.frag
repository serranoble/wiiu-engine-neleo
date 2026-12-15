#version 330 core

in vec2 vUV;

uniform sampler2D uSceneHDR;
uniform sampler2D uDepthTex;

// [0] = (texelX, texelY, depthThresh, lumaThresh)
// [1] = (inkR, inkG, inkB, strength)
// [2] = (nearPlane, farPlane, 0.0, 0.0)
uniform vec4 uSobelData[3];

out vec4 fragColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    float ndcZ = d * 2.0 - 1.0;
    return (2.0 * nearZ * farZ) / max(farZ + nearZ - ndcZ * (farZ - nearZ), 0.0001);
}

void main() {
    vec3 baseCol = texture(uSceneHDR, vUV).rgb;
    float strength = clamp(uSobelData[1].w, 0.0, 1.0);
    vec2 t = uSobelData[0].xy;
    float nearZ = max(uSobelData[2].x, 0.05);
    float farZ  = max(uSobelData[2].y, nearZ + 1.0);

    float d11 = LinearizeDepth(texture(uDepthTex, vUV).r, nearZ, farZ);

    // Kernel Sobel 3x3 acumulado secuencialmente para minimizar GPRs en R700
    float gxD = 0.0;
    float gyD = 0.0;
    float z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= z; gyD -= z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( 0.0, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gyD -= 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, -t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD += z; gyD -= z;

    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, 0.0), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, 0.0), 0.002, 0.998)).r, nearZ, farZ);
    gxD += 2.0 * z;

    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2(-t.x, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD -= z; gyD += z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( 0.0, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gyD += 2.0 * z;
    z = LinearizeDepth(texture(uDepthTex, clamp(vUV + vec2( t.x, t.y), 0.002, 0.998)).r, nearZ, farZ);
    gxD += z; gyD += z;

    float gradDepth = sqrt(gxD * gxD + gyD * gyD) / max(d11, 0.35);

    vec3 lumaW = vec3(0.2126, 0.7152, 0.0722);
    float l10 = dot(texture(uSceneHDR, clamp(vUV + vec2( 0.0, -t.y), 0.002, 0.998)).rgb, lumaW);
    float l12 = dot(texture(uSceneHDR, clamp(vUV + vec2( 0.0,  t.y), 0.002, 0.998)).rgb, lumaW);
    float l01 = dot(texture(uSceneHDR, clamp(vUV + vec2(-t.x,  0.0), 0.002, 0.998)).rgb, lumaW);
    float l21 = dot(texture(uSceneHDR, clamp(vUV + vec2( t.x,  0.0), 0.002, 0.998)).rgb, lumaW);
    float gradLuma = abs(l21 - l01) + abs(l12 - l10);

    float depthEdge = smoothstep(uSobelData[0].z, uSobelData[0].z * 2.5, gradDepth);
    float lumaEdge  = smoothstep(uSobelData[0].w, uSobelData[0].w * 2.5, gradLuma) * 0.55;
    float edge = clamp(max(depthEdge, lumaEdge), 0.0, 1.0) * strength;

    fragColor = vec4(mix(baseCol, uSobelData[1].rgb, edge), 1.0);
}
