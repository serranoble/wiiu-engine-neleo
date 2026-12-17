#version 330 core

in vec2 vWorldPos;
in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform vec4 uAmbientColor;
uniform vec4 uLightPosRadius[8];
uniform vec4 uLightColorInt[8];

out vec4 FragColor;

void main() {
    vec4 baseCol = texture(uAlbedoTex, vTexCoord) * vColor;
    if (baseCol.a < 0.004) {
        discard;
    }

    vec3 N = normalize(texture(uNormalTex, vTexCoord).xyz * 2.0 - 1.0);
    vec3 accum = uAmbientColor.rgb;
    int count = int(uAmbientColor.a + 0.5);

    for (int i = 0; i < 8; ++i) {
        if (i >= count) {
            break;
        }
        vec4 lp = uLightPosRadius[i];
        vec3 delta = vec3(lp.xy - vWorldPos, lp.z);
        float distSq = dot(delta, delta);
        float att = clamp(1.0 - distSq * lp.w, 0.0, 1.0);
        att = att * att;
        vec3 L = normalize(delta);
        float ndotl = max(dot(N, L), 0.0);
        accum += uLightColorInt[i].rgb * (ndotl * att);
    }

    FragColor = vec4(baseCol.rgb * accum, baseCol.a);
}
