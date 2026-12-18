#pragma once

/**
 * @file CullingSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de frustum culling y small-primitive culling sobre BoundingVolumeComponent.
 */

#include "Core/Spatial/FrustumTypes.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/MeshComponent.hpp"
#include "Core/ECS/Components/CameraComponent.hpp"
#include "Core/ECS/Components/BoundingVolumeComponent.hpp"
#include <cstddef>
#include <cstdint>

namespace Neleo {

class SpatialBVH;

/**
 * @brief Sistema de culling de frustum y primitivas pequeñas en Core 2 o hilo de trabajo.
 * 
 * Extrae los 6 planos del frustum desde CameraComponent y evalúa en paralelo o en lote
 * las esferas delimitadoras de BoundingVolumeComponent, actualizando MeshComponent::isVisible.
 * Previene el desperdicio de ciclos en el Primitive Setup Engine de AMD Latte (R700).
 */
class CullingSystem {
public:
    /**
     * @brief Extrae los 6 planos del frustum desde la matriz View-Projection (Gribb-Hartmann).
     * @param vp Matriz View-Projection combinada.
     * @param[out] planes Arreglo de 6 planos de salida.
     */
    static void ExtractPlanes(const Matrix4x4& vp, FrustumPlane planes[6]) noexcept;

    /**
     * @brief Actualiza la visibilidad de todas las entidades con (TransformComponent, MeshComponent, BoundingVolumeComponent).
     * @param world Mundo ECS activo.
     * @param camera Cámara de referencia para el frustum.
     * @param screenWidth Ancho del viewport en píxeles.
     * @param screenHeight Alto del viewport en píxeles.
     */
    static void Update(ECSWorld& world, const CameraComponent& camera,
                       float screenWidth = 1280.0f, float screenHeight = 720.0f);

    /**
     * @brief Actualización paralela de visibilidad despachando el cálculo geométrico a Core 2 vía JobSystem.
     * @param world Mundo ECS activo.
     * @param camera Cámara de referencia para el frustum.
     * @param screenWidth Ancho del viewport en píxeles.
     * @param screenHeight Alto del viewport en píxeles.
     */
    static void UpdateParallel(ECSWorld& world, const CameraComponent& camera,
                               float screenWidth = 1280.0f, float screenHeight = 720.0f);

    /**
     * @brief Frustum culling jerárquico en O(log N) mediante árbol SpatialBVH.
     * @param world Mundo ECS activo.
     * @param bvh Árbol BVH espacial preconstruido.
     * @param camera Cámara de referencia para el frustum.
     * @param screenWidth Ancho del viewport en píxeles.
     * @param screenHeight Alto del viewport en píxeles.
     * @return Número de entidades visibles tras el culling.
     */
    static size_t UpdateWithBVH(ECSWorld& world, const SpatialBVH& bvh, const CameraComponent& camera,
                                float screenWidth = 1280.0f, float screenHeight = 720.0f);

    /**
     * @brief Evaluación SIMD 4-wide SOA de 4 esferas contra los 6 planos del frustum.
     * @param planes Arreglo de 6 planos del frustum.
     * @param centers Centros de las 4 esferas en espacio de mundo.
     * @param radii Radios de las 4 esferas.
     * @return Máscara de 4 bits indicando qué esferas son visibles.
     */
    [[nodiscard]] static uint32_t TestSphereBatchSIMD4(const FrustumPlane planes[6],
                                                       const Point3D centers[4],
                                                       const float radii[4]) noexcept;
};

} // namespace Neleo
