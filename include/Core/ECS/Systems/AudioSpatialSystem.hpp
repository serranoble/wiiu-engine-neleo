#pragma once

/**
 * @file AudioSpatialSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de sincronización espacial 3D entre emisores y AudioEngine3D.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/AudioEmitterComponent.hpp"

namespace Neleo {

/**
 * @brief Sistema de audio espacial 3D orientado a datos (AudioSpatialSystem).
 * 
 * Itera mediante Sparse-Set View conjunta sobre (TransformComponent, AudioEmitterComponent).
 * Sincroniza la posición espacial 3D física de los emisores acústicos con AudioEngine3D
 * y gestiona el ciclo de vida de los canales del Voice Pool de 32 canales en tiempo real.
 */
class AudioSpatialSystem {
public:
    /**
     * @brief Sincroniza los emisores espaciales con AudioEngine3D usando paso de tiempo por defecto.
     * @param world Mundo ECS activo.
     */
    static void Update(ECSWorld& world);

    /**
     * @brief Sincroniza los emisores espaciales y actualiza el estado de reproducción.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt);
};

} // namespace Neleo
