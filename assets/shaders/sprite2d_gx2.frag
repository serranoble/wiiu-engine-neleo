#version 330 core

in vec2 vTexCoord;
in vec4 vColor;

uniform sampler2D uSpriteTex;

out vec4 FragColor;

void main() {
    vec4 tex = texture(uSpriteTex, vTexCoord);
    vec4 outCol = tex * vColor;
    if (outCol.a < 0.004) {
        discard;
    }
    FragColor = outCol;
}
