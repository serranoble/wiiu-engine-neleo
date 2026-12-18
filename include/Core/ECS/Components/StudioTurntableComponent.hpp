#pragma once

/**
 * @file StudioTurntableComponent.hpp
 * @ingroup engine_core
 * @brief Componente de plataforma giratoria y cámara orbital suavizada para visores 3D.
 */

#include "Graphics/Math3D.hpp"
#include <cmath>

namespace Neleo {

/**
 * @brief Componente reutilizable de plataforma giratoria y cámara de estudio.
 * 
 * Basado en Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 16)
 * y Mark Haigh-Hutchinson (Real-Time Cameras).
 * Proporciona rotación orbital suave, amortiguamiento exponencial acoplado
 * y auto-rotación desacoplada para visores de modelos, galerías y trofeos 3D.
 */
struct StudioTurntableComponent {
    float yaw{0.65f};                       ///< Ángulo horizontal actual (Yaw) en radianes.
    float pitch{0.28f};                     ///< Ángulo vertical actual (Pitch) en radianes.
    float distance{10.5f};                  ///< Distancia actual al objetivo en metros.
    Point3D target{0.0f, 2.55f, 0.0f};      ///< Posición actual del punto de enfoque.

    float targetYaw{0.65f};                 ///< Ángulo Yaw objetivo para suavizado exponencial.
    float targetPitch{0.28f};               ///< Ángulo Pitch objetivo para suavizado exponencial.
    float targetDistance{10.5f};            ///< Distancia objetivo para suavizado exponencial.
    Point3D targetTarget{0.0f, 2.55f, 0.0f}; ///< Punto de enfoque objetivo para suavizado exponencial.

    float autoRotateSpeed{0.28f};           ///< Velocidad de auto-rotación en radianes por segundo.
    bool autoRotate{false};                 ///< true para habilitar rotación automática continua.

    float minPitch{-0.35f};                 ///< Límite inferior de ángulo Pitch en radianes.
    float maxPitch{1.35f};                  ///< Límite superior de ángulo Pitch en radianes.
    float minDistance{2.5f};                ///< Distancia mínima permitida al objetivo.
    float maxDistance{40.0f};               ///< Distancia máxima permitida al objetivo.
    float smoothFactor{12.0f};              ///< Factor de amortiguamiento exponencial.

    bool isDragging{false};                 ///< true mientras el usuario arrastra manualmente la cámara.

    /** @brief Constructor por defecto. */
    constexpr StudioTurntableComponent() noexcept = default;

    /**
     * @brief Construye una plataforma turntable configurada.
     * @param initYaw Ángulo Yaw inicial en radianes.
     * @param initPitch Ángulo Pitch inicial en radianes.
     * @param initDist Distancia inicial al objetivo.
     * @param initTarget Punto de enfoque inicial.
     * @param autoRot true para activar auto-rotación inicial.
     */
    constexpr StudioTurntableComponent(float initYaw, float initPitch, float initDist,
                                       const Point3D& initTarget, bool autoRot = false) noexcept
        : yaw(initYaw), pitch(initPitch), distance(initDist), target(initTarget),
          targetYaw(initYaw), targetPitch(initPitch), targetDistance(initDist), targetTarget(initTarget),
          autoRotateSpeed(0.28f), autoRotate(autoRot),
          minPitch(-0.35f), maxPitch(1.35f), minDistance(2.5f), maxDistance(40.0f),
          smoothFactor(12.0f), isDragging(false) {}

    /**
     * @brief Calcula la posición mundial del ojo de la cámara a partir de yaw, pitch y distance.
     * @return Posición de la cámara en espacio de mundo.
     */
    [[nodiscard]] Point3D ComputeEyePosition() const noexcept {
        float cosPitch = std::cos(pitch);
        float sinPitch = std::sin(pitch);
        float sinYaw = std::sin(yaw);
        float cosYaw = std::cos(yaw);
        return Point3D{
            target.x + distance * sinYaw * cosPitch,
            target.y + distance * sinPitch,
            target.z - distance * cosYaw * cosPitch
        };
    }
};

} // namespace Neleo
