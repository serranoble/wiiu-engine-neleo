#version 330 core

in vec3 vWorldDir;

// [0] = (sunDir.x, sunDir.y, sunDir.z, turbidity)
// [1] = (rayleighStrength, mieStrength, sunIntensity, exposure)
uniform vec4 uAtmoData[2];

out vec4 fragColor;

void main() {
    vec3 dir = normalize(vWorldDir);
    vec3 sunDir = normalize(uAtmoData[0].xyz);
    float turbidity = clamp(uAtmoData[0].w, 1.0, 8.0);
    float rayleighStr = max(uAtmoData[1].x, 0.0);
    float mieStr      = max(uAtmoData[1].y, 0.0);
    float sunInt      = max(uAtmoData[1].z, 0.0);
    float exposure    = max(uAtmoData[1].w, 0.1);

    float cosTheta = clamp(dot(dir, sunDir), -1.0, 1.0);
    float zenith = clamp(dir.y, 0.0, 1.0);
    float sunHeight = clamp(sunDir.y, -0.25, 1.0);

    // Masa óptica atmosférica aproximada sin pow()
    float airMass = 1.0 / (zenith + 0.14);
    float sunAir  = 1.0 / (max(sunHeight, 0.0) + 0.16);

    // Color de dispersión Rayleigh (cenit azul profundo <-> horizonte cálido al atardecer)
    vec3 betaR = vec3(0.24, 0.54, 0.98);
    vec3 zenithCol  = vec3(0.03, 0.11, 0.36);
    vec3 horizonDay = vec3(0.20, 0.34, 0.58);
    vec3 horizonSet = vec3(0.78, 0.28, 0.08);
    float sunsetFactor = clamp(1.0 - sunHeight * 2.6, 0.0, 1.0);
    vec3 horizonCol = mix(horizonDay, horizonSet, sunsetFactor);

    float rayPhase = 0.75 * (1.0 + cosTheta * cosTheta);
    float horizMix = exp2(-zenith * 4.2);
    vec3 rayleigh = mix(zenithCol, horizonCol, horizMix) * (0.55 + 0.25 * rayPhase) * rayleighStr;
    rayleigh *= (betaR * (0.45 + 0.06 * airMass * 0.25) + vec3(0.35)) * 0.72;
    // Atenuación nocturna suave cuando el sol cae bajo el horizonte
    float dayVis = clamp(sunHeight * 3.0 + 0.45, 0.08, 1.0);
    rayleigh *= dayVis;

    // Fase Henyey-Greenstein Mie sin pow() (g = 0.86)
    float g = 0.86;
    float denom = max(1.0 + g * g - 2.0 * g * cosTheta, 0.004);
    float miePhase = min((1.0 - g * g) / (denom * sqrt(denom)), 45.0);
    vec3 mieCol = mix(vec3(1.00, 0.94, 0.82), vec3(1.00, 0.48, 0.18), sunsetFactor);
    vec3 mie = mieCol * (miePhase * 0.0085 * mieStr * turbidity * dayVis);

    // Disco solar brillante para HDR Bloom + God Rays
    float sunDisc = smoothstep(0.9978, 0.9995, cosTheta) * step(-0.06, sunDir.y) * step(-0.04, dir.y);
    vec3 sunCol = mix(vec3(1.0, 0.96, 0.86), vec3(1.0, 0.58, 0.22), sunsetFactor) * (sunDisc * sunInt);

    // Suelo bajo horizonte para reflejos IBL / vistas hacia abajo
    vec3 groundCol = mix(vec3(0.05, 0.06, 0.08), horizonCol * 0.35, exp2(-max(-dir.y, 0.0) * 8.0)) * dayVis;
    vec3 skyHDR = (dir.y >= -0.02) ? (rayleigh + mie + sunCol) : mix(groundCol, rayleigh + mie, 0.25);

    // Brillo sutil cerca del sol inverso según aire
    skyHDR *= exposure / (0.85 + 0.06 * sunAir);
    fragColor = vec4(max(skyHDR, vec3(0.0)), 1.0);
}
