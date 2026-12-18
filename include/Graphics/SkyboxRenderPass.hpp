#pragma once

/**
 * @file SkyboxRenderPass.hpp
 * @ingroup engine_graphics
 * @brief Pase modular de renderizado de skybox con Early-Z y orden inverso.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/ForwardRendererGX2.hpp"

namespace Neleo {

/**
 * @brief Pase modular de Skybox con Early-Z y orden inverso de dibujado.
 *
 * Se invoca al final del pase de geometría opaca para que el Z-Buffer / Hi-Z de AMD Latte
 * descarte automáticamente todos los fragmentos cubiertos por la geometría del mundo antes
 * de evaluar el Pixel Shader del cielo (Z = W = 1.0, compare = LEQUAL, depthWrite = false).
 */
class SkyboxRenderPass {
public:
    /**
     * @brief Renderiza el skybox activo del mundo si existe en la escena.
     * @param world Mundo ECS que contiene la entidad con el componente skybox.
     * @param renderer Renderizador forward encargado de emitir el pase del cielo.
     * @return true si el skybox se renderizó correctamente; false en caso contrario.
     */
    static bool Render(ECSWorld& world, ForwardRendererGX2& renderer);
};

} // namespace Neleo
