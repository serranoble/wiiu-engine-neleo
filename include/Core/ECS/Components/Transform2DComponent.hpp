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
    float x{0.0f};
    float y{0.0f};
    float rotationRad{0.0f};
    float scaleX{1.0f};
    float scaleY{1.0f};
    int8_t zLayer{0};
    bool isDirty{true};

    constexpr Transform2DComponent() noexcept = default;
    constexpr Transform2DComponent(float posX, float posY,
                                   float rotRad = 0.0f,
                                   float sx = 1.0f,
                                   float sy = 1.0f,
                                   int8_t layer = 0) noexcept
        : x(posX), y(posY), rotationRad(rotRad), scaleX(sx), scaleY(sy), zLayer(layer), isDirty(true) {}

    void SetPosition(float nx, float ny) noexcept {
        x = nx;
        y = ny;
        isDirty = true;
    }

    void SetRotation(float rad) noexcept {
        rotationRad = rad;
        isDirty = true;
    }

    void SetScale(float sx, float sy) noexcept {
        scaleX = sx;
        scaleY = sy;
        isDirty = true;
    }
};

} // namespace Neleo
