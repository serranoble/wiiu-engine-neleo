#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

uniform mat4 uVP;

out vec3 vWorldDir;

void main() {
    vWorldDir = aPos;
    vec4 pos = uVP * vec4(aPos, 1.0);
    gl_Position = pos.xyww;
}
