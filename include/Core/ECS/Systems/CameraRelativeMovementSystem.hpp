#pragma once

/**
 * @file CameraRelativeMovementSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de locomoción cinemática relativa a la orientación de la cámara.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/KinematicCharacterComponent.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Sistema Reutilizable de Locomoción Cinemática Relativa a Cámara.
 *
 * Desacopla la proyeccion de ejes del stick izquierdo sobre la base ortonormal XZ de la camara
 * (forward/right), eliminando matematicas duplicadas y errores de polaridad en escenas 3D.
 */
class CameraRelativeMovementSystem {
public:
    /**
     * @brief Calcula un vector unitario/escalado de dirección en plano XZ relativo al vector camForward.
     * @param stickX Eje horizontal del stick [-1 = izquierda, +1 = derecha].
     * @param stickY Eje vertical del stick [-1 = atrás, +1 = adelante].
     * @param camForward Vector forward de la cámara en espacio de mundo.
     * @return Dirección de movimiento en el plano XZ.
     */
    [[nodiscard]] static Point3D ComputeWorldMoveDirection(float stickX, float stickY,
                                                           const Point3D& camForward) noexcept;

    /**
     * @brief Aplica movimiento relativo a la cámara directamente a un KinematicCharacterComponent.
     * @param kcc Componente de personaje cinemático a actualizar.
     * @param stickX Eje horizontal del stick [-1 = izquierda, +1 = derecha].
     * @param stickY Eje vertical del stick [-1 = atrás, +1 = adelante].
     * @param camForward Vector forward de la cámara en espacio de mundo.
     * @param sprint Indica si el personaje está esprintando.
     * @param jumpTriggered Indica si se solicitó un salto en este frame.
     */
    static void ApplyToCharacter(KinematicCharacterComponent& kcc,
                                 float stickX, float stickY,
                                 const Point3D& camForward,
                                 bool sprint = false,
                                 bool jumpTriggered = false) noexcept;

    /**
     * @brief Versión directa por ángulo orbital Yaw (radianes) de la cámara.
     * @param kcc Componente de personaje cinemático a actualizar.
     * @param stickX Eje horizontal del stick [-1 = izquierda, +1 = derecha].
     * @param stickY Eje vertical del stick [-1 = atrás, +1 = adelante].
     * @param cameraYawRad Ángulo Yaw de la cámara en radianes.
     * @param sprint Indica si el personaje está esprintando.
     * @param jumpTriggered Indica si se solicitó un salto en este frame.
     */
    static void ApplyToCharacterYaw(KinematicCharacterComponent& kcc,
                                    float stickX, float stickY,
                                    float cameraYawRad,
                                    bool sprint = false,
                                    bool jumpTriggered = false) noexcept;
};

} // namespace Neleo
