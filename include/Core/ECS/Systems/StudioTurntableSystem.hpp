#pragma once

/**
 * @file StudioTurntableSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de actualización e integración angular para plataformas giratorias de estudio.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/StudioTurntableComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS para actualización desacoplada de plataformas de estudio (StudioTurntableSystem).
 * 
 * Gestiona la integración temporal de rotación turntable continua,
 * el amortiguamiento exponencial hacia los ángulos objetivos y la renormalización acoplada
 * en el grupo circular SO(2) [-2*pi, +2*pi] sin salto visual.
 */
class StudioTurntableSystem {
public:
    /**
     * @brief Integra la rotación y amortiguamiento de las plataformas turntable activas.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt);
};

} // namespace Neleo
