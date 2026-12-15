#version 330 core

layout(location = 0) in vec3 aPos;

// [0..3] = columnas uMVP (vpMatrix * decalModelMatrix)
uniform vec4 uDecalVsData[4];

void main() {
    gl_Position = uDecalVsData[0] * aPos.x +
                  uDecalVsData[1] * aPos.y +
                  uDecalVsData[2] * aPos.z +
                  uDecalVsData[3];
}
