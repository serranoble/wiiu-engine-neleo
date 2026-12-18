#pragma once

/**
 * @file AnimationSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de muestreo de animación y cálculo lineal de matrices de skinning.
 */

#include "Core/ECS/ECSWorld.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS de muestreo de animación y cálculo de matrices de skinning.
 * 
 * Basado en Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 11.2 & 11.3).
 * Resuelve la jerarquía de huesos en un solo forward loop O(N) lineal sin recursión,
 * con cero alocaciones en caliente y alineación a 256 bytes para hardware DMA.
 */
class AnimationSystem {
public:
    /**
     * @brief Actualiza los animadores activos y calcula las matrices de skinning del mundo ECS.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt);
};

} // namespace Neleo
