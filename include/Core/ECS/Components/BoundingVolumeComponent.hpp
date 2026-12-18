#pragma once

/**
 * @file BoundingVolumeComponent.hpp
 * @ingroup engine_core
 * @brief Componente de volumen delimitador esférico para frustum y small-primitive culling.
 */

#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Componente de volumen delimitador para Frustum y Small-Primitive Culling.
 * 
 * Almacena una esfera delimitadora en espacio local y banderas de visibilidad.
 * Optimizado para vectorización Fast Math en la CPU IBM Espresso PPC 750CL.
 */
struct BoundingVolumeComponent {
    Point3D center{0.0f, 0.0f, 0.0f};      ///< Centro en espacio local de la malla.
    float radius{1.0f};                     ///< Radio en espacio local.
    bool isCulled{false};                   ///< true si está fuera del frustum o es sub-píxel.
    bool enableFrustumCulling{true};        ///< Habilita culling contra los 6 planos del frustum.
    bool enableSmallPrimitiveCulling{true}; ///< Habilita culling de submallas sub-píxel.
    float minScreenRadius{1.5f};            ///< Umbral mínimo de radio en píxeles en pantalla.

    /** @brief Constructor por defecto. */
    constexpr BoundingVolumeComponent() noexcept = default;

    /**
     * @brief Construye un volumen delimitador esférico configurado.
     * @param c Centro en espacio local.
     * @param r Radio en espacio local.
     * @param frustumCull Habilita culling de frustum.
     * @param smallCull Habilita culling de primitivas pequeñas.
     * @param minPixels Umbral mínimo en píxeles en pantalla.
     */
    constexpr explicit BoundingVolumeComponent(const Point3D& c, float r,
                                              bool frustumCull = true,
                                              bool smallCull = true,
                                              float minPixels = 1.5f) noexcept
        : center(c), radius(r), isCulled(false),
          enableFrustumCulling(frustumCull),
          enableSmallPrimitiveCulling(smallCull),
          minScreenRadius(minPixels) {}
};

} // namespace Neleo
