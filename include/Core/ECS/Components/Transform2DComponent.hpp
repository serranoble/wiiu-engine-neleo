#pragma once

/**
 * @file Transform2DComponent.hpp
 * @ingroup engine_core
 * @brief Componente de transformación espacial 2D orientado a datos.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Componente POD de transformación 2D (posición, rotación, escala y profundidad de capa).
 */
struct Transform2DComponent {
    float x{0.0f};            ///< Coordenada X en espacio de mundo 2D.
    float y{0.0f};            ///< Coordenada Y en espacio de mundo 2D.
    float rotationRad{0.0f};  ///< Rotación en radianes en el plano 2D.
    float scaleX{1.0f};       ///< Factor de escala horizontal.
    float scaleY{1.0f};       ///< Factor de escala vertical.
    int8_t zLayer{0};         ///< Capa de profundidad para ordenamiento de dibujado.
    bool isDirty{true};       ///< true si la transformación cambió desde el último paso.

    /** @brief Constructor por defecto. */
    constexpr Transform2DComponent() noexcept = default;
    /**
     * @brief Construye una transformación 2D configurada.
     * @param posX Posición X inicial.
     * @param posY Posición Y inicial.
     * @param rotRad Rotación inicial en radianes.
     * @param sx Escala horizontal.
     * @param sy Escala vertical.
     * @param layer Capa de profundidad Z.
     */
    constexpr Transform2DComponent(float posX, float posY,
                                   float rotRad = 0.0f,
                                   float sx = 1.0f,
                                   float sy = 1.0f,
                                   int8_t layer = 0) noexcept
        : x(posX), y(posY), rotationRad(rotRad), scaleX(sx), scaleY(sy), zLayer(layer), isDirty(true) {}

    /**
     * @brief Actualiza la posición 2D y marca el componente como sucio.
     * @param nx Nueva coordenada X.
     * @param ny Nueva coordenada Y.
     */
    void SetPosition(float nx, float ny) noexcept {
        x = nx;
        y = ny;
        isDirty = true;
    }

    /**
     * @brief Actualiza la rotación 2D y marca el componente como sucio.
     * @param rad Nuevo ángulo en radianes.
     */
    void SetRotation(float rad) noexcept {
        rotationRad = rad;
        isDirty = true;
    }

    /**
     * @brief Actualiza la escala 2D y marca el componente como sucio.
     * @param sx Nueva escala horizontal.
     * @param sy Nueva escala vertical.
     */
    void SetScale(float sx, float sy) noexcept {
        scaleX = sx;
        scaleY = sy;
        isDirty = true;
    }
};

} // namespace Neleo
