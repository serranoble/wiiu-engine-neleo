#pragma once

/**
 * @file CameraComponent.hpp
 * @ingroup engine_core
 * @brief Componente de cámara 3D con proyección perspectiva/ortográfica y destino TV/DRC.
 */

#include "Graphics/Math3D.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Tipo de proyección de la cámara 3D.
 */
enum class CameraProjectionType : uint8_t {
    Perspective = 0, ///< Proyección en perspectiva con frustum cónico.
    Orthographic     ///< Proyección ortográfica paralela.
};

/**
 * @brief Pantalla destino de renderizado para la cámara.
 */
enum class DisplayTarget : uint8_t {
    Both = 0, ///< Renderiza en ambas pantallas (TV y GamePad DRC).
    TV,       ///< Renderiza únicamente en la salida principal de TV.
    DRC       ///< Renderiza únicamente en el GamePad (DRC).
};

/**
 * @brief Rectángulo de viewport normalizado o en píxeles con rango de profundidad.
 */
struct ViewportRect {
    float x{0.0f};        ///< Coordenada X de origen del viewport.
    float y{0.0f};        ///< Coordenada Y de origen del viewport.
    float width{1280.0f}; ///< Ancho del viewport en píxeles.
    float height{720.0f}; ///< Alto del viewport en píxeles.
    float minDepth{0.0f}; ///< Profundidad mínima del rango Z [0.0, 1.0].
    float maxDepth{1.0f}; ///< Profundidad máxima del rango Z [0.0, 1.0].
};

/**
 * @brief Componente de cámara 3D orientado a datos.
 * 
 * Modela los parámetros de proyección, frustum y matrices de vista/proyección.
 * Centraliza el cálculo de cámaras y habilita vistas múltiples asimétricas (TV / DRC GamePad).
 */
struct CameraComponent {
    float fov{65.0f};                                 ///< Campo de visión vertical (Field of View) en grados.
    float nearClip{0.25f};                            ///< Plano de recorte cercano en metros.
    float farClip{120.0f};                            ///< Plano de recorte lejano en metros.
    float aspectRatio{1280.0f / 720.0f};              ///< Relación de aspecto ancho/alto.
    Point3D target{0.0f, 0.8f, 0.0f};                 ///< Punto de mira (Look-At) en espacio de mundo.
    Point3D up{0.0f, 1.0f, 0.0f};                     ///< Vector arriba de referencia.
    Point3D lastPosition{0.0f, 0.0f, 0.0f};           ///< Última posición conocida para detectar cambios.
    float orthoHalfHeight{10.0f};                     ///< Semialto del volumen ortográfico en metros.
    Matrix4x4 viewMatrix{Matrix4x4::Identity()};      ///< Matriz de vista calculada.
    Matrix4x4 projMatrix{Matrix4x4::Identity()};      ///< Matriz de proyección calculada.
    Matrix4x4 viewProjMatrix{Matrix4x4::Identity()};  ///< Matriz combinada View-Projection.
    CameraProjectionType projectionType{CameraProjectionType::Perspective}; ///< Tipo de proyección.
    DisplayTarget displayTarget{DisplayTarget::Both}; ///< Pantalla destino de esta cámara.
    ViewportRect viewport{0.0f, 0.0f, 1280.0f, 720.0f, 0.0f, 1.0f}; ///< Viewport asignado.
    bool isPrimary{true};                             ///< true si es la cámara principal de la escena.
    bool isDirty{true};                               ///< true si las matrices requieren recálculo.

    /** @brief Constructor por defecto. */
    constexpr CameraComponent() noexcept = default;

    /**
     * @brief Construye una cámara perspectiva configurada.
     * @param fovDeg Campo de visión vertical en grados.
     * @param aspect Relación de aspecto.
     * @param nClip Plano cercano en metros.
     * @param fClip Plano lejano en metros.
     * @param camTarget Punto objetivo inicial.
     * @param targetDisp Pantalla destino.
     */
    constexpr CameraComponent(float fovDeg, float aspect, float nClip, float fClip,
                             const Point3D& camTarget = {0.0f, 0.8f, 0.0f},
                             DisplayTarget targetDisp = DisplayTarget::Both) noexcept
        : fov(fovDeg), nearClip(nClip), farClip(fClip), aspectRatio(aspect),
          target(camTarget), up{0.0f, 1.0f, 0.0f},
          viewMatrix(Matrix4x4::Identity()), projMatrix(Matrix4x4::Identity()),
          viewProjMatrix(Matrix4x4::Identity()),
          projectionType(CameraProjectionType::Perspective),
          displayTarget(targetDisp),
          viewport{0.0f, 0.0f, (targetDisp == DisplayTarget::DRC ? 854.0f : 1280.0f),
                               (targetDisp == DisplayTarget::DRC ? 480.0f : 720.0f), 0.0f, 1.0f},
          isPrimary(targetDisp != DisplayTarget::DRC), isDirty(true) {}

    /** @brief Marca la cámara como sucia para recalcular sus matrices en el siguiente pase. */
    void MarkDirty() noexcept {
        isDirty = true;
    }
};

} // namespace Neleo
