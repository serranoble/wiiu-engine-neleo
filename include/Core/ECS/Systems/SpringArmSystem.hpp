#pragma once

/**
 * @file SpringArmSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de barrido de colisión y amortiguamiento de brazo de cámara.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/SpringArmComponent.hpp"
#include "Core/ECS/Components/StudioTurntableComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS de barrido de colisión y amortiguamiento de brazo de cámara.
 * 
 * Basado en Mark Haigh-Hutchinson (Real-Time Cameras) y Jason Gregory (Cap. 16.4).
 * Evalúa el rayo desde el objetivo hacia el ojo de la cámara:
 * 1. Prueba de plano horizontal contra minGroundY (evita penetración de suelo o pedestal).
 * 2. Barrido esférico contra los volúmenes BoundingVolumeComponent de las entidades vivas.
 * 3. Integración exponencial asimétrica sobre currentArmLength.
 * 4. Acoplamiento transparente con StudioTurntableComponent::distance.
 */
class SpringArmSystem {
public:
    /**
     * @brief Actualiza la longitud efectiva de todos los brazos de cámara evitando oclusión.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt);
};

} // namespace Neleo
