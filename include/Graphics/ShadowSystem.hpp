#pragma once

/**
 * @file ShadowSystem.hpp
 * @ingroup engine_graphics
 * @brief Sistema de Cascaded Shadow Maps (CSM) con estabilización de texels.
 */

#include "Core/Config/PlatformTier.hpp"
#include "Graphics/Math3D.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Descriptor de cámara agnóstico a ECS para el cálculo de cascadas CSM.
 */
struct ShadowCameraDesc {
    Point3D position{0.0f, 0.0f, 0.0f}; ///< Posición de la cámara en espacio mundo.
    Point3D target{0.0f, 0.0f, -1.0f};  ///< Punto objetivo hacia donde mira la cámara.
    Point3D up{0.0f, 1.0f, 0.0f};       ///< Vector arriba de la cámara.
    float fovDeg{60.0f};                ///< Campo de visión vertical en grados.
    float aspectRatio{16.0f / 9.0f};    ///< Relación de aspecto de la proyección.
    float nearClip{0.20f};              ///< Distancia del plano cercano en metros.
    float farClip{120.0f};              ///< Distancia del plano lejano en metros.
};

/**
 * @brief Datos por cascada de sombra direccional con estabilización de texels (anti-shimmering).
 */
struct ShadowCascade {
    float splitDepthNear{0.1f};      ///< Profundidad de inicio de la cascada en espacio de vista.
    float splitDepthFar{50.0f};      ///< Profundidad de fin de la cascada en espacio de vista.
    Matrix4x4 lightViewMatrix;       ///< Matriz de vista ortográfica de la luz.
    Matrix4x4 lightProjMatrix;       ///< Matriz de proyección ortográfica de la luz.
    Matrix4x4 lightViewProjMatrix;   ///< Matriz combinada View-Projection de la luz.
    float orthoRadius{10.0f};        ///< Radio ortográfico de cobertura de la cascada.
    float texelWorldSize{0.02f};     ///< Tamaño de un texel del shadow map en unidades del mundo.
};

/**
 * @brief Configuración global reutilizable del sistema de sombras en tiempo real.
 */
struct ShadowConfig {
    uint32_t cascadeCount{3};        ///< Número de cascadas CSM (1 a 4, típico 3 en consola).
    uint32_t shadowMapResolution{1024}; ///< Resolución en píxeles de cada mapa de sombra.
    float splitLambda{0.65f};        ///< Mezcla logarítmica/uniforme del Practical Split Scheme.
    float maxShadowDistance{120.0f}; ///< Distancia máxima de proyección de sombras en metros.
    float depthBias{0.0025f};        ///< Sesgo de profundidad para evitar shadow acne.
    float pcfFilterRadius{1.5f};     ///< Radio de suavizado Percentage Closer Filtering.
    float lightSourceRadius{0.45f};  ///< Radio de fuente de área para penumbra analítica / RT.

    /**
     * @brief Construye una configuración de sombras a partir de un perfil de presupuesto de plataforma.
     * @param profile Perfil de presupuesto del tier gráfico activo.
     * @return Configuración ShadowConfig ajustada al perfil.
     */
    [[nodiscard]] static constexpr ShadowConfig FromTierProfile(const TierBudgetProfile& profile) noexcept {
        ShadowConfig cfg{};
        cfg.cascadeCount = (profile.csmCascadeCount >= 1u && profile.csmCascadeCount <= 4u)
            ? profile.csmCascadeCount
            : 1u;
        cfg.shadowMapResolution = (profile.shadowMapResolution >= 256u && profile.shadowMapResolution <= 2048u)
            ? profile.shadowMapResolution
            : 1024u;
        return cfg;
    }
};

/**
 * @brief Subsistema de Sombras en Tiempo Real y Cascaded Shadow Maps (CSM).
 * Calcula particiones prácticas de frustum y matrices ortográficas estabilizadas al tamaño de texel
 * para erradicar el parpadeo en bordes durante el movimiento de cámara.
 */
class ShadowSystem {
public:
    static constexpr uint32_t MAX_CASCADES = 4; ///< Número máximo de cascadas CSM soportadas.

    /**
     * @brief Calcula las profundidades de corte mediante el esquema práctico logarítmico-lineal.
     * @param nearPlane Plano cercano de la cámara.
     * @param farPlane Plano lejano de la cámara.
     * @param count Número de cascadas a calcular.
     * @param lambda Factor de mezcla entre distribución uniforme (0) y logarítmica (1).
     * @param outSplits Arreglo de salida con las profundidades de corte.
     */
    static void ComputeCascadeSplits(float nearPlane, float farPlane, uint32_t count,
                                     float lambda, float* outSplits) noexcept;

    /**
     * @brief Calcula las matrices View-Projection ortográficas estabilizadas para cada cascada CSM.
     * @param camera Descriptor de la cámara principal.
     * @param lightDir Dirección normalizada de la luz direccional.
     * @param config Configuración global de sombras.
     * @param outCascades Arreglo de salida con los datos de cada cascada.
     */
    static void ComputeCascades(const ShadowCameraDesc& camera,
                                const Point3D& lightDir, const ShadowConfig& config,
                                ShadowCascade outCascades[MAX_CASCADES]) noexcept;

    /**
     * @brief Calcula el factor de penumbra analítico para sombras suaves por distancia al oclusor.
     * @param occluderDist Distancia desde el receptor hasta el oclusor.
     * @param lightRadius Radio de la fuente de luz de área.
     * @param minFactor Factor mínimo de iluminación en sombra total.
     * @return Factor de penumbra en el rango [minFactor, 1.0] (0 = sombra total, 1 = luz total).
     */
    [[nodiscard]] static float ComputeSoftShadowPenumbra(float occluderDist, float lightRadius,
                                                         float minFactor = 0.15f) noexcept;
};

} // namespace Neleo
