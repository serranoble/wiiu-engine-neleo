#version 330 core

in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uFontAtlas;

// [0] = (outlineWidth, softness, 0.0, 0.0)
// [1] = (outlineR, outlineG, outlineB, outlineA)
uniform vec4 uSdfParams[2];

out vec4 FragColor;

void main() {
    float dist = texture(uFontAtlas, vTexCoord).a;
    float softness = max(uSdfParams[0].y, 1.0);
    float fw = clamp(max(fwidth(dist), 0.018) * softness, 0.015, 0.22);

    float fillAlpha = smoothstep(0.5 - fw, 0.5 + fw, dist);
    float outW = clamp(uSdfParams[0].x, 0.0, 0.35);

    if (outW > 0.005 && uSdfParams[1].a > 0.005) {
        float edgeStart = max(0.5 - outW, 0.02);
        float outlineAlpha = smoothstep(edgeStart - fw, edgeStart + fw, dist);
        vec3 rgb = mix(uSdfParams[1].rgb, vColor.rgb, fillAlpha);
        float finalA = max(fillAlpha * vColor.a, outlineAlpha * uSdfParams[1].a);
        if (finalA < 0.004) discard;
        FragColor = vec4(rgb, finalA);
    } else {
        float finalA = fillAlpha * vColor.a;
        if (finalA < 0.004) discard;
        FragColor = vec4(vColor.rgb, finalA);
    }
}
