#version 330 core

layout(location = 0) in vec3 aPos;

uniform vec4 uPickVsData[4];

void main() {
    gl_Position = uPickVsData[0] * aPos.x +
                  uPickVsData[1] * aPos.y +
                  uPickVsData[2] * aPos.z +
                  uPickVsData[3];
}
