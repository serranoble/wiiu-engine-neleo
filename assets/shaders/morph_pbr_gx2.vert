#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec3 aMorphPos0;
layout(location = 5) in vec3 aMorphPos1;
layout(location = 6) in vec3 aMorphPos2;
layout(location = 7) in vec3 aMorphPos3;
layout(location = 8) in vec3 aMorphNorm0;
layout(location = 9) in vec3 aMorphNorm1;
layout(location = 10) in vec3 aMorphNorm2;
layout(location = 11) in vec3 aMorphNorm3;

// [0..3] = columnas uMVP, [4..7] = columnas uModel, [8] = uMorphWeights
uniform vec4 uMorphVsData[9];

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;
out vec4 vColor;

void main() {
    vec4 w = uMorphVsData[8];
    vec3 morphedPos = aPos + aMorphPos0 * w.x + aMorphPos1 * w.y + aMorphPos2 * w.z + aMorphPos3 * w.w;
    vec3 rawNorm = aNormal + aMorphNorm0 * w.x + aMorphNorm1 * w.y + aMorphNorm2 * w.z + aMorphNorm3 * w.w;
    float nLenSq = dot(rawNorm, rawNorm);
    vec3 morphedNorm = (nLenSq > 1e-8) ? (rawNorm * inversesqrt(nLenSq)) : aNormal;

    vec4 worldPos = uMorphVsData[4] * morphedPos.x +
                    uMorphVsData[5] * morphedPos.y +
                    uMorphVsData[6] * morphedPos.z +
                    uMorphVsData[7];
    vWorldPos = worldPos.xyz;
    // Asume transformaciones rígidas / escala uniforme en el personaje u objeto con Morph Targets
    vNormal = (uMorphVsData[4].xyz * morphedNorm.x) +
              (uMorphVsData[5].xyz * morphedNorm.y) +
              (uMorphVsData[6].xyz * morphedNorm.z);
    vTexCoord = aTexCoord;
    vColor = aColor;

    gl_Position = uMorphVsData[0] * morphedPos.x +
                  uMorphVsData[1] * morphedPos.y +
                  uMorphVsData[2] * morphedPos.z +
                  uMorphVsData[3];
}
