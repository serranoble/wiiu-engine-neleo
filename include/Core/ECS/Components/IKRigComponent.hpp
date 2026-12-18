#pragma once

/**
 * @file IKRigComponent.hpp
 * @ingroup engine_core
 * @brief Componente de cinemática inversa (Two-Bone IK y Look-At/Aim IK) Zero-Alloc.
 */

#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <cstdint>

namespace Neleo {

/**
 * @brief Configuración analítica de cadena Two-Bone IK (Cadera-Rodilla-Pie / Hombro-Codo-Mano).
 *
 * Basado en Jason Gregory (Game Engine Architecture, 3ª Ed., Cap. 12.5.1).
 */
struct TwoBoneIKSolverConfig {
    int16_t rootJoint{-1};                   ///< Índice del hueso raíz (cadera/hombro).
    int16_t midJoint{-1};                    ///< Índice del hueso intermedio (rodilla/codo).
    int16_t endJoint{-1};                    ///< Índice del hueso efector final (pie/mano).
    Point3D targetWorldPos{0.0f, 0.0f, 0.0f}; ///< Posición objetivo en espacio de mundo.
    Point3D poleVectorModel{0.0f, 0.0f, 1.0f}; ///< Vector polo en espacio del modelo para orientar la articulación.
    float weight{1.0f};                      ///< Peso de mezcla IK [0.0, 1.0].
    float soften{0.995f};                    ///< Factor de suavizado cerca de la extensión máxima.
    bool enabled{false};                     ///< true si esta cadena está activa.
};

/**
 * @brief Configuración analítica Look-At / Aim IK para cabeza y torso superior.
 *
 * Basado en Jason Gregory (Game Engine Architecture, 3ª Ed., Cap. 12.5.1).
 */
struct LookAtIKSolverConfig {
    int16_t chestJoint{-1};                  ///< Índice del hueso de pecho/torso.
    int16_t headJoint{-1};                   ///< Índice del hueso de cabeza.
    Point3D targetWorldPos{0.0f, 2.0f, 3.0f}; ///< Punto objetivo a mirar en espacio de mundo.
    Point3D localForwardAxis{0.0f, 0.0f, 1.0f}; ///< Eje frontal local del hueso.
    float chestWeight{0.30f};                ///< Peso de rotación aplicado al pecho [0.0, 1.0].
    float headWeight{0.75f};                 ///< Peso de rotación aplicado a la cabeza [0.0, 1.0].
    float maxAngleRad{1.05f};                ///< Ángulo máximo de giro permitido en radianes.
    bool enabled{false};                     ///< true si el Look-At IK está activo.
};

/**
 * @brief Configuración iterativa FABRIK (Forward And Backward Reaching Inverse Kinematics).
 *
 * Basado en Aristidou & Lasenby (2011) y Jason Gregory (3ª Ed., Cap. 12.5.2).
 * Opera en arreglos fijos en pila (MAX_CHAIN_JOINTS = 8) con 0 heap allocations.
 */
struct FABRIKChainConfig {
    static constexpr uint32_t MAX_CHAIN_JOINTS = 8; ///< Número máximo de articulaciones en una cadena FABRIK.

    int16_t jointIndices[MAX_CHAIN_JOINTS]{-1, -1, -1, -1, -1, -1, -1, -1}; ///< Índices ordenados de raíz a efector.
    uint32_t jointCount{0};                  ///< Número de articulaciones activas en la cadena.
    Point3D targetWorldPos{0.0f, 0.0f, 0.0f}; ///< Posición objetivo del efector en espacio de mundo.
    float weight{1.0f};                      ///< Peso de mezcla IK [0.0, 1.0].
    float tolerance{0.002f};                 ///< Tolerancia de convergencia en metros.
    uint32_t maxIterations{6};               ///< Máximo de iteraciones por frame.
    bool enabled{false};                     ///< true si la cadena FABRIK está activa.
};

/**
 * @brief Componente ECS para cinemática inversa esquelética en post-procesamiento.
 *
 * Soporta hasta 4 cadenas analíticas Two-Bone IK (pies sobre terreno y brazos),
 * seguimiento Look-At IK acotado para pecho/cabeza y una cadena multi-hueso FABRIK.
 */
struct IKRigComponent {
    static constexpr uint32_t MAX_TWO_BONE_CHAINS = 4; ///< Máximo de cadenas Two-Bone IK simultáneas.

    TwoBoneIKSolverConfig twoBoneChains[MAX_TWO_BONE_CHAINS]{}; ///< Cadenas Two-Bone IK registradas.
    uint32_t twoBoneChainCount{0};           ///< Número de cadenas Two-Bone registradas.
    LookAtIKSolverConfig lookAt{};           ///< Configuración de Look-At IK.
    FABRIKChainConfig fabrikChain{};         ///< Configuración de cadena FABRIK.
    float pelvisOffsetY{0.0f};               ///< Desplazamiento vertical compensatorio de pelvis en metros.
    bool ikEnabled{true};                    ///< Interruptor maestro de IK para la entidad.
    uint32_t lastSolvedIterations{0};        ///< Iteraciones ejecutadas en la última resolución FABRIK.

    /**
     * @brief Registra una nueva cadena Two-Bone IK en el rig y retorna su índice (o -1 si está lleno).
     * @param rootJoint Índice del hueso raíz.
     * @param midJoint Índice del hueso intermedio.
     * @param endJoint Índice del hueso efector final.
     * @param poleVectorModel Vector polo en espacio del modelo.
     * @param weight Peso de mezcla [0.0, 1.0].
     * @param enabled Estado inicial de activación.
     * @return Índice de la cadena o -1 si se alcanzó MAX_TWO_BONE_CHAINS.
     */
    int32_t AddTwoBoneChain(int16_t rootJoint, int16_t midJoint, int16_t endJoint,
                            const Point3D& poleVectorModel, float weight = 1.0f, bool enabled = true) noexcept {
        if (twoBoneChainCount >= MAX_TWO_BONE_CHAINS) return -1;
        const uint32_t idx = twoBoneChainCount++;
        twoBoneChains[idx].rootJoint = rootJoint;
        twoBoneChains[idx].midJoint = midJoint;
        twoBoneChains[idx].endJoint = endJoint;
        twoBoneChains[idx].poleVectorModel = poleVectorModel;
        twoBoneChains[idx].weight = std::clamp(weight, 0.0f, 1.0f);
        twoBoneChains[idx].soften = 0.995f;
        twoBoneChains[idx].enabled = enabled;
        return static_cast<int32_t>(idx);
    }

    /**
     * @brief Configura el solver Look-At / Aim IK de torso y cabeza.
     * @param chestJoint Índice de la articulación del torso (-1 si no se usa).
     * @param headJoint Índice de la articulación de la cabeza (-1 si no se usa).
     * @param localForward Eje forward local de la cabeza/torso.
     * @param chestWeight Peso de rotación aplicado al torso [0..1].
     * @param headWeight Peso de rotación aplicado a la cabeza [0..1].
     * @param maxAngleRad Ángulo máximo permitido en radianes.
     * @param enabled Habilita o deshabilita el solver Look-At.
     */
    void ConfigureLookAt(int16_t chestJoint, int16_t headJoint,
                         const Point3D& localForward = Point3D{0.0f, 0.0f, 1.0f},
                         float chestWeight = 0.30f, float headWeight = 0.75f,
                         float maxAngleRad = 1.05f, bool enabled = true) noexcept {
        lookAt.chestJoint = chestJoint;
        lookAt.headJoint = headJoint;
        lookAt.localForwardAxis = localForward;
        lookAt.chestWeight = std::clamp(chestWeight, 0.0f, 1.0f);
        lookAt.headWeight = std::clamp(headWeight, 0.0f, 1.0f);
        lookAt.maxAngleRad = maxAngleRad;
        lookAt.enabled = enabled;
    }

    /**
     * @brief Configura la cadena multi-articulación FABRIK ordenada desde raíz hasta efector final.
     * @param joints Arreglo con los índices de articulaciones desde la raíz al efector.
     * @param count Cantidad de articulaciones en la cadena (mínimo 2).
     * @param maxIters Número máximo de iteraciones del solver.
     * @param tol Tolerancia de convergencia en metros.
     * @param enabled Habilita o deshabilita la cadena FABRIK.
     */
    void ConfigureFABRIK(const int16_t* joints, uint32_t count,
                         uint32_t maxIters = 6, float tol = 0.002f, bool enabled = true) noexcept {
        if (!joints || count < 2) {
            fabrikChain.jointCount = 0;
            fabrikChain.enabled = false;
            return;
        }
        const uint32_t clampedCount = std::min(count, FABRIKChainConfig::MAX_CHAIN_JOINTS);
        fabrikChain.jointCount = clampedCount;
        for (uint32_t i = 0; i < clampedCount; ++i) {
            fabrikChain.jointIndices[i] = joints[i];
        }
        fabrikChain.maxIterations = std::max(maxIters, 1u);
        fabrikChain.tolerance = std::max(tol, 1e-4f);
        fabrikChain.enabled = enabled;
    }
};

} // namespace Neleo
