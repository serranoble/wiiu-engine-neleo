#pragma once

/**
 * @file MeshRenderSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de recolección y despacho de mallas estáticas y esqueléticas al renderizador.
 */

namespace Neleo {

class ECSWorld;
class ForwardRendererGX2;

/**
 * @brief MeshRenderSystem: Sistema ECS desacoplado para el despacho de mallas estáticas y skinneds al ForwardRendererGX2.
 * 
 * Itera sobre entidades con:
 * - TransformComponent
 * - MeshComponent (mallas estáticas)
 * - SkeletalMeshComponent (mallas animadas con paleta de huesos LBS)
 * - MaterialComponent (parámetros de brillo, relieve y reflectividad)
 */
class MeshRenderSystem {
public:
    /**
     * @brief Recolecta entidades ECS en RenderQueue 64-bit,
     *        ordena por estado/profundidad, ejecuta Depth Pre-Pass opcional, despacha opacos/transparentes
     *        y finaliza con SkyboxRenderPass (Early-Z).
     * @param world Mundo ECS con las entidades a renderizar.
     * @param renderer Renderizador 3D destino.
     * @param enableEarlyZPrePass Habilita el pase previo de profundidad (Early-Z) si es true.
     */
    static void Render(ECSWorld& world, ForwardRendererGX2& renderer, bool enableEarlyZPrePass = false);
};

} // namespace Neleo
