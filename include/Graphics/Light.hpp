#pragma once

/**
 * @file Light.hpp
 * @ingroup engine_graphics
 * @brief Estructuras básicas de luz direccional y material para iluminación simple.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Color.hpp"
#include <algorithm>
#include <cstdint>

namespace Neleo {

/**
 * @brief Parámetros de una luz direccional básica para sombreado por software o CPU.
 */
struct DirectionalLight {
    Point3D direction{-0.5f, -1.0f, -0.7f}; ///< Dirección de la luz en el espacio.
    ColorRGBA color{255, 255, 240, 255};      ///< Color de la luz (blanco cálido por defecto).
    float intensity{1.2f};                    ///< Intensidad de la luz direccional.
    float ambientIntensity{0.25f};            ///< Intensidad de la luz ambiental global.
};

/**
 * @brief Propiedades básicas de material para iluminación simple.
 */
struct Material {
    ColorRGBA baseColor{255, 255, 255, 255}; ///< Color base difuso del material.
    float specular{0.6f};                    ///< Factor de reflectividad especular.
    float shininess{16.0f};                  ///< Exponente de brillo especular.
};

/**
 * @brief Calcula la iluminación difusa lambertiana más componente ambiental para una normal.
 * @param baseColor Color base de la superficie.
 * @param normal Vector normal de la superficie.
 * @param light Luz direccional aplicada.
 * @return Color resultante con iluminación aplicada y canal alfa preservado.
 */
inline ColorRGBA CalculateLighting(const ColorRGBA& baseColor, const Point3D& normal, 
                                   const DirectionalLight& light) {
    const Point3D n = normal.Normalized();
    const Point3D l = (light.direction * -1.0f).Normalized();

    // Componente Difuso (Lambertian)
    const float diff = std::max(0.0f, Point3D::Dot(n, l));

    // Componente Ambiental
    const float ambient = light.ambientIntensity;
    const float totalLight = std::min(1.0f, ambient + diff * light.intensity);

    const uint8_t r = static_cast<uint8_t>(std::min(255.0f, baseColor.r * totalLight));
    const uint8_t g = static_cast<uint8_t>(std::min(255.0f, baseColor.g * totalLight));
    const uint8_t b = static_cast<uint8_t>(std::min(255.0f, baseColor.b * totalLight));

    return ColorRGBA{r, g, b, baseColor.a};
}

/**
 * @brief Alias en minúscula de CalculateLighting por compatibilidad.
 * @param baseColor Color base de la superficie.
 * @param normal Vector normal de la superficie.
 * @param light Luz direccional aplicada.
 * @return Color resultante con iluminación aplicada.
 */
inline ColorRGBA calculateLighting(const ColorRGBA& baseColor, const Point3D& normal, 
                                   const DirectionalLight& light) {
    return CalculateLighting(baseColor, normal, light);
}

} // namespace Neleo
