#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;

// [0..3] = uMVP, [4..7] = uModel, [8..11] = uView
uniform vec4 uClusterVsData[12];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec4 vColor;
out vec4 vClipPos;
out float vLinearDepth;

void main() {
    vec4 worldPos = uClusterVsData[4] * aPos.x +
                    uClusterVsData[5] * aPos.y +
                    uClusterVsData[6] * aPos.z +
                    uClusterVsData[7];
    vWorldPos = worldPos.xyz;

    vNormal = (uClusterVsData[4].xyz * aNormal.x) +
              (uClusterVsData[5].xyz * aNormal.y) +
              (uClusterVsData[6].xyz * aNormal.z);
    vTexCoord = aTexCoord;
    vColor = aColor;

    vec4 viewPos = uClusterVsData[8]  * worldPos.x +
                   uClusterVsData[9]  * worldPos.y +
                   uClusterVsData[10] * worldPos.z +
                   uClusterVsData[11];
    vLinearDepth = -viewPos.z;

    vec4 clipPos = uClusterVsData[0] * aPos.x +
                   uClusterVsData[1] * aPos.y +
                   uClusterVsData[2] * aPos.z +
                   uClusterVsData[3];
    vClipPos = clipPos;
    gl_Position = clipPos;
}
