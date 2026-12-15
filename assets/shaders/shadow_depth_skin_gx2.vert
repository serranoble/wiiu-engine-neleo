#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in uvec4 aBoneIndices;
layout(location = 2) in vec4 aBoneWeights;

uniform mat4 uLightMVP;
uniform mat4 uBones[24];

void main() {
    uvec4 bIdx = min(aBoneIndices, uvec4(23u));
    mat4 skinMat = uBones[bIdx.x] * aBoneWeights.x +
                   uBones[bIdx.y] * aBoneWeights.y +
                   uBones[bIdx.z] * aBoneWeights.z +
                   uBones[bIdx.w] * aBoneWeights.w;

    vec4 skinnedLocalPos = skinMat * vec4(aPos, 1.0);
    gl_Position = uLightMVP * skinnedLocalPos;
}
