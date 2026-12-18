#pragma once

/**
 * @file KinematicCharacterSystem.hpp
 * @ingroup engine_core
 * @brief Sistema ECS de control cinemático de personaje, detección de suelo y barrido de colisión.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/KinematicCharacterComponent.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Sistema cinemático de control de personaje y físicas reactivas (KinematicCharacterSystem).
 * 
 * Implementa la simulación cinemática del jugador y actores móviles sobre AMD Latte / IBM Espresso:
 * 1. Integración de aceleración, gravedad e impulsos de salto sin inestabilidades de fuerzas de masa.
 * 2. Detección continua de suelo y límite de pendientes (slope limit ~45 grados).
 * 3. Barrido de colisión continuo (Swept Capsule / Slide Response) contra terreno, muralla y peñascos.
 * 4. Trazado analítico de oclusión acústica (Line of Sight Raycast) para el motor AudioEngine3D.
 * 5. Cero asignaciones dinámicas de memoria (0 bytes malloc/new) en el bucle interactivo de 60 FPS.
 */
class KinematicCharacterSystem {
public:
    /** @brief Caja AABB canónica para obstáculos estáticos del entorno. */
    struct ObstacleAABB {
        Point3D min; ///< Esquina mínima de la caja AABB.
        Point3D max; ///< Esquina máxima de la caja AABB.
    };

    /** @brief Esfera canónica para obstáculos estáticos del entorno. */
    struct ObstacleSphere {
        Point3D center; ///< Centro de la esfera en espacio de mundo.
        float radius;   ///< Radio de la esfera en metros.
    };

    static constexpr ObstacleAABB WALL_AABB{ ///< Caja AABB del muro de referencia del entorno.
        Point3D{-6.0f, 0.45f, -3.2f},
        Point3D{-1.0f, 1.45f, -2.4f}
    };

    static constexpr ObstacleSphere ROCK1_SPHERE{ ///< Esfera del primer peñasco de referencia.
        Point3D{-3.5f, 0.65f, 3.8f},
        1.45f
    };

    static constexpr ObstacleSphere ROCK2_SPHERE{ ///< Esfera del segundo peñasco de referencia.
        Point3D{6.2f, -0.45f, 6.4f},
        1.25f
    };

    /** @brief Callback invocado al detectar un evento de pisada del personaje. */
    using FootstepCallback = void(*)(const Point3D& position, void* userData);

    /**
     * @brief Registra el callback global para eventos de pisadas.
     * @param cb Función callback o nullptr para desactivar.
     * @param userData Puntero de contexto opcional pasado al callback.
     */
    static void SetFootstepCallback(FootstepCallback cb, void* userData = nullptr) noexcept;

    /**
     * @brief Actualiza la cinemática de todas las entidades con (TransformComponent, KinematicCharacterComponent).
     * @param world Mundo ECS activo.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void Update(ECSWorld& world, float dt);

    /**
     * @brief Evalúa y actualiza las transiciones de la máquina de estados KCC-FSM (Idle/Walk/Run/Jump/Fall/Slide/Land).
     * @param kcc Componente de personaje cinemático a actualizar.
     * @param wasGrounded Indica si el personaje estaba en el suelo en el frame anterior.
     * @param onSteepSlope Indica si se encuentra sobre una pendiente superior al límite.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void UpdateLocomotionFSM(KinematicCharacterComponent& kcc,
                                    bool wasGrounded,
                                    bool onSteepSlope,
                                    float dt) noexcept;

    /**
     * @brief Evalúa la elevación analítica continua del mapa de alturas del terreno en (x, z).
     * @param x Coordenada X en espacio de mundo.
     * @param z Coordenada Z en espacio de mundo.
     * @return Altura del terreno en metros.
     */
    [[nodiscard]] static float GetTerrainHeight(float x, float z) noexcept;

    /**
     * @brief Evalúa el vector normal unitario de la superficie del terreno en (x, z).
     * @param x Coordenada X en espacio de mundo.
     * @param z Coordenada Z en espacio de mundo.
     * @return Vector normal unitario de la superficie.
     */
    [[nodiscard]] static Point3D GetTerrainNormal(float x, float z) noexcept;

    /**
     * @brief Resuelve la colisión continua de barrido (Swept Collision) y deslizamiento (Slide).
     * Modifica in-situ la posición y el vector de velocidad horizontal ante impactos.
     * @param[in,out] pos Posición del personaje en espacio de mundo.
     * @param[in,out] vel Vector de velocidad del personaje.
     * @param radius Radio de la cápsula del personaje.
     * @param height Altura total de la cápsula del personaje.
     * @param dt Delta de tiempo del frame en segundos.
     */
    static void ResolveSweptCollision(Point3D& pos, Point3D& vel, float radius, float height, float dt) noexcept;

    /**
     * @brief Trazado analítico de línea de visión acústica entre un emisor y un oyente.
     * Evalúa oclusión contra el terreno intermedio, la muralla de ladrillos y los peñascos.
     * @param from Posición del emisor o receptor.
     * @param to Posición del receptor o emisor.
     * @param outOcclusion Factor de oclusión acústica resultante [0.0 = despejado, 1.0 = ocluido].
     * @return True si existe obstrucción física en la línea de visión.
     */
    static bool CheckLineOfSight(const Point3D& from, const Point3D& to, float& outOcclusion) noexcept;
};

} // namespace Neleo
