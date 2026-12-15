#version 330 core

// uPickPsData[0].xy = (idLowByte / 255.0, idHighByte / 255.0)
uniform vec4 uPickPsData[1];

out vec4 fragColor;

void main() {
    fragColor = vec4(uPickPsData[0].x, uPickPsData[0].y, 0.0, 1.0);
}
