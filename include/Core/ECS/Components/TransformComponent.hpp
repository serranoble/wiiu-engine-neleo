#pragma once

/**
 * @file TransformComponent.hpp
 * @ingroup engine_core
 * @brief Componente de transformación espacial 3D (posición, rotación Euler, escala y matriz mundial).
 */

#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Componente de transformación espacial 3D orientado a datos (Data-Oriented POD).
 * 
 * Modela la posición, rotación Euler (radianes) y escala en espacio local/mundo.
 * Incluye bandera sucia (`isDirty`) para evitar recálculos matriciales innecesarios
 * cuando los actores permanecen estáticos.
 */
struct TransformComponent {
    Point3D position{0.0f, 0.0f, 0.0f};          ///< Posición en espacio local/mundo.
    Point3D rotation{0.0f, 0.0f, 0.0f};          ///< Rotación Euler en radianes (rotX, rotY, rotZ).
    Point3D scale{1.0f, 1.0f, 1.0f};             ///< Escala en los ejes X, Y, Z.
    Matrix4x4 worldMatrix{Matrix4x4::Identity()}; ///< Matriz de transformación mundial cacheada.
    bool isDirty{true};                          ///< true si la matriz debe recalcularse.

    /** @brief Constructor por defecto. */
    constexpr TransformComponent() noexcept = default;
    /**
     * @brief Construye una transformación con posición, rotación y escala iniciales.
     * @param pos Posición inicial.
     * @param rot Rotación Euler inicial en radianes.
     * @param scl Escala inicial.
     */
    constexpr TransformComponent(const Point3D& pos, const Point3D& rot = {0,0,0}, const Point3D& scl = {1,1,1}) noexcept
        : position(pos), rotation(rot), scale(scl), worldMatrix(Matrix4x4::Identity()), isDirty(true) {}

    /**
     * @brief Establece la posición y marca la transformación como sucia.
     * @param pos Nueva posición.
     */
    void SetPosition(const Point3D& pos) noexcept {
        position = pos;
        isDirty = true;
    }

    /**
     * @brief Establece la rotación Euler y marca la transformación como sucia.
     * @param rot Nueva rotación en radianes.
     */
    void SetRotation(const Point3D& rot) noexcept {
        rotation = rot;
        isDirty = true;
    }

    /**
     * @brief Establece la escala y marca la transformación como sucia.
     * @param scl Nueva escala.
     */
    void SetScale(const Point3D& scl) noexcept {
        scale = scl;
        isDirty = true;
    }

    /** @brief Marca la transformación como sucia para forzar el recálculo matricial. */
    void MarkDirty() noexcept {
        isDirty = true;
    }
};

} // namespace Neleo
