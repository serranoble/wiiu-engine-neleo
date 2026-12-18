#pragma once

/**
 * @file LightComponent.hpp
 * @ingroup engine_core
 * @brief Componente de fuente de iluminación 3D (puntual, direccional o focal) orientado a datos.
 */

#include "Graphics/Color.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Tipos de fuentes de iluminación 3D soportadas.
 */
enum class LightType : uint8_t {
    Point = 0,   ///< Luz puntual omnidireccional con atenuación por distancia.
    Directional, ///< Luz direccional infinita (ej. sol).
    Spot         ///< Luz focal cónica con ángulo de apertura.
};

/**
 * @brief Componente de fuente de iluminación 3D orientado a datos.
 * 
 * Almacena parámetros fotométricos para subida a registros de uniformes CafeGLSL (KC2[0..4]).
 */
struct LightComponent {
    ColorRGBA color{ColorRGBA::White()}; ///< Color cromático de la luz.
    float intensity{1.0f};               ///< Intensidad luminosa multiplicadora.
    float range{20.0f};                  ///< Alcance máximo efectivo en metros.
    float spotAngle{0.0f};               ///< Ángulo de apertura del cono en radianes (para Spot).
    LightType type{LightType::Point};    ///< Tipo de fuente de luz.
    bool castShadows{false};             ///< true si la luz proyecta sombras.
    bool isEnabled{true};                ///< true si la luz está activa.

    /** @brief Constructor por defecto. */
    constexpr LightComponent() noexcept = default;

    /**
     * @brief Construye una fuente de luz configurada.
     * @param col Color de la luz.
     * @param inten Intensidad luminosa.
     * @param rng Alcance en metros.
     * @param lType Tipo de luz.
     * @param shadows true para habilitar proyección de sombras.
     */
    constexpr LightComponent(const ColorRGBA& col, float inten = 1.0f, float rng = 20.0f,
                             LightType lType = LightType::Point, bool shadows = false) noexcept
        : color(col), intensity(inten), range(rng), type(lType), castShadows(shadows), isEnabled(true) {}
};

} // namespace Neleo
