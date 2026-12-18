#pragma once

/**
 * @file NetIdentityComponent.hpp
 * @ingroup engine_core
 * @brief Componente POD de identidad y replicación de red ECS sin dependencias de sockets.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Identidad de red ECS (POD puro en engine_core, cero includes de sockets).
 */
struct NetIdentityComponent {
    uint32_t netId{0};              ///< Identificador único de red de la entidad.
    uint16_t lastAckedTick{0};      ///< Último tick de simulación confirmado por el servidor.
    bool isLocalAuthority{true};    ///< true si la instancia local posee autoridad sobre esta entidad.
    bool replicateTransform{true};  ///< true si la transformación debe replicarse por red.

    /** @brief Constructor por defecto. */
    constexpr NetIdentityComponent() noexcept = default;
    /**
     * @brief Construye una identidad de red configurada.
     * @param id Identificador único de red.
     * @param localAuthority true si tiene autoridad local.
     * @param replicate true si replica su transformación.
     */
    constexpr NetIdentityComponent(uint32_t id, bool localAuthority = true, bool replicate = true) noexcept
        : netId(id), isLocalAuthority(localAuthority), replicateTransform(replicate) {}
};

} // namespace Neleo
