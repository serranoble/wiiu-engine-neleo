#version 330 core

in vec2 vUV;

uniform sampler2D uLdrScene;
uniform sampler2D uColorLUT;

// [0] = (texelX, texelY, fxaaEnabled, lutStrength)
// [1] = (edgeThresholdMin, edgeThreshold, subpixQuality, 16.0)
uniform vec4 uFxaaData[2];

out vec4 fragColor;

float Luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 texel = uFxaaData[0].xy;
    vec3 rgbM = texture(uLdrScene, vUV).rgb;
    vec3 color = rgbM;

    if (uFxaaData[0].z > 0.5) {
        vec3 rgbNW = texture(uLdrScene, clamp(vUV + vec2(-texel.x, -texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbNE = texture(uLdrScene, clamp(vUV + vec2( texel.x, -texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbSW = texture(uLdrScene, clamp(vUV + vec2(-texel.x,  texel.y), vec2(0.0), vec2(1.0))).rgb;
        vec3 rgbSE = texture(uLdrScene, clamp(vUV + vec2( texel.x,  texel.y), vec2(0.0), vec2(1.0))).rgb;

        float lumaM  = Luma(rgbM);
        float lumaNW = Luma(rgbNW);
        float lumaNE = Luma(rgbNE);
        float lumaSW = Luma(rgbSW);
        float lumaSE = Luma(rgbSE);

        float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
        float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
        float lumaRange = lumaMax - lumaMin;

        float edgeMin = uFxaaData[1].x;
        float edgeThr = uFxaaData[1].y;
        if (lumaRange >= max(edgeMin, lumaMax * edgeThr)) {
            vec2 dir;
            dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
            dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

            float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 * (1.0 / 8.0)), 1.0 / 128.0);
            float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
            dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * texel;

            vec3 rgbA = 0.5 * (
                texture(uLdrScene, clamp(vUV + dir * (1.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb +
                texture(uLdrScene, clamp(vUV + dir * (2.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb);
            vec3 rgbB = rgbA * 0.5 + 0.25 * (
                texture(uLdrScene, clamp(vUV + dir * (-0.5), vec2(0.0), vec2(1.0))).rgb +
                texture(uLdrScene, clamp(vUV + dir * ( 0.5), vec2(0.0), vec2(1.0))).rgb);

            float lumaB = Luma(rgbB);
            float subpix = clamp(uFxaaData[1].z, 0.0, 1.0);
            vec3 fxaaColor = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
            color = mix(rgbM, fxaaColor, subpix);
        }
    }

    float lutStrength = clamp(uFxaaData[0].w, 0.0, 1.0);
    if (lutStrength > 0.001) {
        vec3 c = clamp(color, vec3(0.0), vec3(1.0));
        float blueSlice = c.b * 15.0;
        float s0 = floor(blueSlice);
        float s1 = min(s0 + 1.0, 15.0);
        float fracB = blueSlice - s0;
        float uBase = (c.r * 15.0 + 0.5) / 256.0;
        float vCoord = (c.g * 15.0 + 0.5) / 16.0;
        vec3 graded0 = texture(uColorLUT, vec2(uBase + s0 / 16.0, vCoord)).rgb;
        vec3 graded1 = texture(uColorLUT, vec2(uBase + s1 / 16.0, vCoord)).rgb;
        color = mix(color, mix(graded0, graded1, fracB), lutStrength);
    }

    fragColor = vec4(clamp(color, vec3(0.0), vec3(1.0)), 1.0);
}
