#pragma once

/**
 * @file SceneSerializer.hpp
 * @ingroup engine_core
 * @brief Serializador y cargador data-driven Zero-Alloc de escenas y prefabs `.wscene`.
 */

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Core/ECS/Entity.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief Telemetría y resultado de carga de escenas y prefabs `.wscene`.
 */
struct SceneLoadResult {
    uint32_t entitiesCreated{0};   ///< Número de entidades creadas durante la carga.
    uint32_t prefabsRegistered{0}; ///< Número de prefabs registrados durante el análisis.
    uint32_t propertiesApplied{0}; ///< Número de propiedades aplicadas mediante reflexión.
    uint32_t warningsCount{0};     ///< Número de advertencias no fatales encontradas.
    bool success{false};           ///< Indica si la carga concluyó sin errores críticos.
    bool entityBudgetExceeded{false}; ///< Indica si se alcanzó el límite máximo de entidades del mundo.
};

/**
 * @brief Serializador y cargador data-driven de escenas y prefabs (`.wscene`).
 *
 * Opera 100% sin alocaciones dinámicas (Zero-Alloc) mediante vistas `std::string_view`,
 * tablas fijas en pila (`MAX_PREFABS = 32`) y reflexión estática (`ComponentReflection`).
 * Soporta herencia de prefabs (`[Entity "Box" : Crate]`) y carga alineada Zero-Copy vía `VirtualFileSystem`.
 */
class SceneSerializer {
public:
    static constexpr size_t MAX_PREFABS = 32; ///< Número máximo de prefabs soportados en pila durante la carga.

    /**
     * @brief Serializa una entidad individual y sus componentes reflejados en formato `.wscene`.
     * @param world Mundo ECS origen.
     * @param entity Entidad a serializar.
     * @param entityName Nombre simbólico asignado a la entidad en el texto.
     * @param outBuf Búfer de salida de texto.
     * @param capacity Capacidad total del búfer en bytes.
     * @param outWritten Puntero opcional para recibir los bytes escritos.
     * @return true si la serialización cupo en el búfer; false en caso contrario.
     */
    [[nodiscard]] static bool SerializeEntity(const ECSWorld& world, Entity entity,
                                              std::string_view entityName,
                                              char* outBuf, size_t capacity,
                                              size_t* outWritten = nullptr) noexcept;

    /**
     * @brief Serializa todas las entidades vivas del mundo en formato `.wscene`.
     * @param world Mundo ECS origen.
     * @param outBuf Búfer de salida de texto.
     * @param capacity Capacidad total del búfer en bytes.
     * @param outWritten Puntero opcional para recibir los bytes escritos.
     * @return true si la serialización cupo en el búfer; false en caso contrario.
     */
    [[nodiscard]] static bool SerializeWorld(const ECSWorld& world,
                                             char* outBuf, size_t capacity,
                                             size_t* outWritten = nullptr) noexcept;

    /**
     * @brief Carga entidades y prefabs en un ECSWorld a partir de texto `.wscene`.
     * @param world Mundo ECS destino.
     * @param text Contenido textual `.wscene`.
     * @param outResult Puntero opcional para recibir telemetría de carga.
     * @param outCreatedEntities Arreglo opcional para recibir las entidades creadas.
     * @param maxCreatedEntities Capacidad del arreglo outCreatedEntities.
     * @param outCreatedCount Puntero opcional para recibir la cantidad de entidades escritas en outCreatedEntities.
     * @return true si la carga fue exitosa; false en caso contrario.
     */
    [[nodiscard]] static bool LoadFromText(ECSWorld& world, std::string_view text,
                                           SceneLoadResult* outResult = nullptr,
                                           Entity* outCreatedEntities = nullptr,
                                           size_t maxCreatedEntities = 0,
                                           size_t* outCreatedCount = nullptr) noexcept;

    /**
     * @brief Carga una escena `.wscene` desde el sistema de archivos virtual (VFS).
     * @param world Mundo ECS destino.
     * @param virtualPath Ruta virtual del archivo `.wscene`.
     * @param outResult Puntero opcional para recibir telemetría de carga.
     * @return true si el archivo se leyó y cargó correctamente; false en caso contrario.
     */
    [[nodiscard]] static bool LoadFromVFS(ECSWorld& world, std::string_view virtualPath,
                                          SceneLoadResult* outResult = nullptr) noexcept;

    /**
     * @brief Instancia un prefab `.wscene` creando una nueva entidad en el mundo.
     * @param world Mundo ECS destino.
     * @param prefabText Definición textual del prefab.
     * @param positionOverride Posición mundial opcional para sobrescribir la transformación inicial.
     * @param outResult Puntero opcional para recibir telemetría de instanciación.
     * @return Entidad creada, o Entity::Invalid() si falló.
     */
    [[nodiscard]] static Entity InstantiatePrefab(ECSWorld& world, std::string_view prefabText,
                                                  const Point3D* positionOverride = nullptr,
                                                  SceneLoadResult* outResult = nullptr) noexcept;
};

} // namespace Neleo
