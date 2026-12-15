#pragma once

/**
 * @file SceneSerializer.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de SceneSerializer.
 */

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "Core/ECS/Entity.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Graphics/Math3D.hpp"

namespace Neleo {

/**
 * @brief [Fase 2 - Jason Gregory Cap. 16.2] Telemetría y resultado de carga de escenas/prefabs `.wscene`.
 */
struct SceneLoadResult {
    uint32_t entitiesCreated{0};
    uint32_t prefabsRegistered{0};
    uint32_t propertiesApplied{0};
    uint32_t warningsCount{0};
    bool success{false};
    bool entityBudgetExceeded{false};
};

/**
 * @brief [Fase 2 - Jason Gregory Cap. 16.2 / 16.8] Serializador y Cargador Data-Driven de Escenas y Prefabs (`.wscene`).
 *
 * Opera 100% sin alocaciones dinámicas (Zero-Alloc) mediante vistas `std::string_view`,
 * tablas fijas en pila (`MAX_PREFABS = 32`) y reflexión estática (`ComponentReflection`).
 * Soporta herencia de prefabs (`[Entity "Box" : Crate]`) y carga alineada Zero-Copy vía `VirtualFileSystem`.
 */
class SceneSerializer {
public:
    static constexpr size_t MAX_PREFABS = 32;

    [[nodiscard]] static bool SerializeEntity(const ECSWorld& world, Entity entity,
                                              std::string_view entityName,
                                              char* outBuf, size_t capacity,
                                              size_t* outWritten = nullptr) noexcept;

    [[nodiscard]] static bool SerializeWorld(const ECSWorld& world,
                                             char* outBuf, size_t capacity,
                                             size_t* outWritten = nullptr) noexcept;

    [[nodiscard]] static bool LoadFromText(ECSWorld& world, std::string_view text,
                                           SceneLoadResult* outResult = nullptr,
                                           Entity* outCreatedEntities = nullptr,
                                           size_t maxCreatedEntities = 0,
                                           size_t* outCreatedCount = nullptr) noexcept;

    [[nodiscard]] static bool LoadFromVFS(ECSWorld& world, std::string_view virtualPath,
                                          SceneLoadResult* outResult = nullptr) noexcept;

    [[nodiscard]] static Entity InstantiatePrefab(ECSWorld& world, std::string_view prefabText,
                                                  const Point3D* positionOverride = nullptr,
                                                  SceneLoadResult* outResult = nullptr) noexcept;
};

} // namespace Neleo
