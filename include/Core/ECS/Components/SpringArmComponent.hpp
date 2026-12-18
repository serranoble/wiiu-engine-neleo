#pragma once

/**
 * @file SpringArmComponent.hpp
 * @ingroup engine_core
 * @brief Componente de brazo elástico y barrido de colisión de cámara (Spring-Arm).
 */

#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Componente ECS de brazo elástico y barrido de colisión de cámara (Spring-Arm).
 * 
 * Basado en Mark Haigh-Hutchinson (Real-Time Cameras, Morgan Kaufmann, Cap. 7)
 * y Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 16.4).
 * Proporciona:
 * 1. Longitud objetivo deseada vs longitud real colisionada.
 * 2. Radio de la sonda esférica de la cámara (Probe Radius).
 * 3. Amortiguamiento elástico asimétrico: retracción rápida para prevenir clipping,
 *    extensión suave de retorno cuando el obstáculo desaparece.
 * 4. Cota mínima de suelo (Ground Plane Prevention) para evitar que la cámara perfore el suelo o pedestal.
 */
struct SpringArmComponent {
    float targetArmLength{10.5f};    ///< Longitud objetivo deseada del brazo en metros.
    float currentArmLength{10.5f};   ///< Longitud actual efectiva tras colisiones y amortiguamiento.
    float probeRadius{0.35f};        ///< Radio de la sonda esférica de la cámara.
    float minArmLength{1.8f};        ///< Longitud mínima permitida al comprimirse.
    float maxArmLength{40.0f};       ///< Longitud máxima permitida al extenderse.
    float minGroundY{0.35f};         ///< Cota mínima absoluta sobre el suelo.
    float collapseDamping{24.0f};    ///< Amortiguamiento rápido al retractarse por colisión.
    float extendDamping{6.0f};       ///< Amortiguamiento suave al extenderse de retorno.
    bool collisionEnabled{true};     ///< true si la detección de colisiones del brazo está activa.
    bool isObstructed{false};        ///< true si el brazo se encuentra obstruido en el frame actual.

    /** @brief Constructor por defecto. */
    constexpr SpringArmComponent() noexcept = default;

    /**
     * @brief Construye un brazo de cámara Spring-Arm configurado.
     * @param targetLen Longitud objetivo deseada.
     * @param probeRad Radio de la sonda esférica.
     * @param minLen Longitud mínima permitida.
     * @param maxLen Longitud máxima permitida.
     * @param groundY Cota mínima sobre el suelo.
     */
    constexpr explicit SpringArmComponent(float targetLen, float probeRad = 0.35f,
                                          float minLen = 1.8f, float maxLen = 40.0f,
                                          float groundY = 0.35f) noexcept
        : targetArmLength(targetLen), currentArmLength(targetLen), probeRadius(probeRad),
          minArmLength(minLen), maxArmLength(maxLen), minGroundY(groundY),
          collapseDamping(24.0f), extendDamping(6.0f),
          collisionEnabled(true), isObstructed(false) {}
};

} // namespace Neleo
