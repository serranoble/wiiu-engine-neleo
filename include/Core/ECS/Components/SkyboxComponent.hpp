#pragma once

/**
 * @file SkyboxComponent.hpp
 * @ingroup engine_core
 * @brief Componente ECS agnóstico a hardware para renderizado de Skybox o domo celeste.
 */

#include "Graphics/Color.hpp"
#include <cstdint>

namespace Neleo {

class StaticMesh;

/**
 * @brief Componente ECS agnóstico a hardware para Skybox / Domo Celeste.
 *
 * Usa puntero RHI opaco (void*) para mantener 0 acoplamiento de GPU específica en Core/ECS
 * y portabilidad completa multi-consola (Wii U, Switch, PC).
 */
struct SkyboxComponent {
    StaticMesh* mesh{nullptr};                 ///< Malla estática del domo o cubo celeste.
    void* skyTexture{nullptr};                 ///< Puntero RHI opaco de textura (GX2Texture* en Wii U).

    ColorRGBA zenithColor{35, 95, 185, 255};   ///< Color del cenit para gradiente procedural.
    ColorRGBA horizonColor{165, 205, 235, 255}; ///< Color del horizonte para gradiente procedural.
    float exposure{1.0f};                      ///< Factor de exposición HDR/LDR del cielo.
    float rotationYawRad{0.0f};                ///< Rotación azimutal en radianes.
    bool isCubeMap{false};                     ///< true si skyTexture corresponde a un cubemap.
    bool enabled{true};                        ///< true si el skybox está activo para renderizado.

    /** @brief Constructor por defecto. */
    constexpr SkyboxComponent() noexcept = default;
};

} // namespace Neleo
