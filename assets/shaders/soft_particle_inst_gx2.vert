#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aTexCoord;

// Per-instance SoftParticleInstance (buffer 1, GX2_ATTRIB_INDEX_PER_INSTANCE, divisor = 1)
layout(location = 4) in vec4 aInstPosRadius;   // xyz = worldPos, w = radius
layout(location = 5) in vec4 aInstColorAlpha;  // rgb = linear color, w = alpha
layout(location = 6) in vec4 aInstStretchSoft; // xyz = stretch dir/len (0 = spherical), w = softRange

// [0..3] = uViewProj (columns 0..3)
// [4]    = (camRight.xyz, 0.0)
// [5]    = (camUp.xyz, 0.0)
uniform vec4 uBatchVsData[6];

out vec2 vTexCoord;
out vec4 vColor;
out float vSoftRange;

void main() {
    vec3 center = aInstPosRadius.xyz;
    float rad = max(aInstPosRadius.w, 0.01);
    vec3 stretch = aInstStretchSoft.xyz;
    float stretchLenSq = dot(stretch, stretch);

    vec3 rightVec = uBatchVsData[4].xyz * rad;
    vec3 upVec = uBatchVsData[5].xyz * rad;
    if (stretchLenSq > 1e-4) {
        vec3 side = cross(stretch, cross(uBatchVsData[4].xyz, uBatchVsData[5].xyz));
        float sLenSq = dot(side, side);
        if (sLenSq > 1e-5) {
            rightVec = (side * inversesqrt(sLenSq)) * rad;
            upVec = stretch * 0.5;
        }
    }

    vec3 worldPos = center + rightVec * aPos.x + upVec * aPos.y;
    vTexCoord = aTexCoord;
    vColor = aInstColorAlpha;
    vSoftRange = aInstStretchSoft.w;

    gl_Position = uBatchVsData[0] * worldPos.x +
                  uBatchVsData[1] * worldPos.y +
                  uBatchVsData[2] * worldPos.z +
                  uBatchVsData[3];
}
