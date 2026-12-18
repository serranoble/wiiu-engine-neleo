#pragma once

/**
 * @file IKSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de resolución de cinemática inversa (Two-Bone, Look-At y FABRIK).
 */

#include "Core/ECS/ECSWorld.hpp"

namespace Neleo {

/**
 * @brief Sistema ECS de cinemática inversa esquelética (Two-Bone, Look-At y FABRIK).
 *
 * Basado en Jason Gregory (Game Engine Architecture, 3ª Ed., Cap. 12.5).
 * Ejecuta como post-proceso sobre la pose FK muestreada de `SkeletalMeshComponent`,
 * con cero asignaciones dinámicas y actualización topológica de `skinningMatrices`.
 */
class IKSystem {
public:
    /**
     * @brief Resuelve las cadenas de cinemática inversa sobre las poses esqueléticas del mundo ECS.
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt) noexcept;
};

} // namespace Neleo
