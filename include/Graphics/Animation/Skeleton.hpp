#pragma once

/**
 * @file Skeleton.hpp
 * @ingroup engine_graphics
 * @brief Estructuras de esqueleto jerárquico y articulaciones con ordenamiento topológico.
 */

#include "Graphics/Math3D.hpp"
#include <cstdint>
#include <cstring>

namespace Neleo {

constexpr uint32_t MAX_SKELETON_JOINTS = 24; ///< Máximo de articulaciones soportadas por esqueleto.

/**
 * @brief Articulación individual de un esqueleto con ordenamiento topológico.
 *
 * Basado en Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 11.2).
 * Garantiza que parentIndex < currentIndex (excepto raíz con -1),
 * permitiendo resolver la pose global en un único bucle lineal hacia adelante O(N) sin recursión.
 */
struct SkeletonJoint {
    char name[32]{};                              ///< Nombre identificador de la articulación.
    int16_t parentIndex{-1};                      ///< Índice del hueso padre (-1 para la raíz).
    int16_t reserved{0};                          ///< Relleno de alineación a 4 bytes.
    Matrix4x4 invBindPose{Matrix4x4::Identity()};   ///< Matriz inversa de postura de reposo (Modelo -> Hueso).
    Matrix4x4 localBindPose{Matrix4x4::Identity()}; ///< Matriz local en postura de reposo.
};

/**
 * @brief Estructura de datos POD que contiene la jerarquía de huesos completa.
 */
struct Skeleton {
    uint32_t jointCount{0};                       ///< Número de articulaciones activas en el esqueleto.
    SkeletonJoint joints[MAX_SKELETON_JOINTS]{};  ///< Arreglo de articulaciones ordenadas topológicamente.

    /**
     * @brief Busca el índice de una articulación por su nombre exacto.
     * @param jointName Nombre de la articulación a buscar.
     * @return Índice de la articulación o -1 si no se encuentra.
     */
    int32_t FindJointIndex(const char* jointName) const noexcept {
        if (!jointName) return -1;
        const uint32_t safeCount = (jointCount > MAX_SKELETON_JOINTS) ? MAX_SKELETON_JOINTS : jointCount;
        for (uint32_t i = 0; i < safeCount; ++i) {
            if (std::strncmp(joints[i].name, jointName, sizeof(joints[i].name)) == 0) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }
};

} // namespace Neleo
