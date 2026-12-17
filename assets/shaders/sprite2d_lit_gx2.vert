#version 330 core

layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;

uniform mat4 uViewProj;

out vec2 vWorldPos;
out vec2 vTexCoord;
out vec4 vColor;

void main() {
    vWorldPos = aPos;
    vTexCoord = aTexCoord;
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 0.0, 1.0);
}
