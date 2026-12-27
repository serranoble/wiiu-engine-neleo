#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aInstCol0;
layout(location = 2) in vec4 aInstCol1;
layout(location = 3) in vec4 aInstCol2;
layout(location = 4) in vec4 aInstCol3;

uniform mat4 uLightVP;

void main() {
    mat4 instModel = mat4(aInstCol0, aInstCol1, aInstCol2, aInstCol3);
    gl_Position = uLightVP * (instModel * vec4(aPos, 1.0));
}
