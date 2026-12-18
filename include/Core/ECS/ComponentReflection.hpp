#pragma once

/**
 * @file ComponentReflection.hpp
 * @ingroup engine_core
 * @brief Reflexión estática en tiempo de compilación para inspección y serialización de componentes ECS.
 */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <type_traits>

#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Components/MeshComponent.hpp"
#include "Core/ECS/Components/MaterialComponent.hpp"
#include "Core/ECS/Components/LightComponent.hpp"
#include "Core/ECS/Components/ColliderComponent.hpp"
#include "Core/ECS/Components/RigidBodyComponent.hpp"

namespace Neleo {

/**
 * @brief Hash FNV-1a de 32 bits en tiempo de compilación para nombres de tipos/propiedades.
 * @param s Nombre a hashear.
 * @return Hash FNV-1a de 32 bits.
 */
[[nodiscard]] constexpr uint32_t HashTypeName(std::string_view s) noexcept {
    uint32_t h = 2166136261u;
    for (char c : s) {
        h ^= static_cast<uint8_t>(c);
        h *= 16777619u;
    }
    return h;
}

/**
 * @brief Tipos de propiedad soportados por el sistema de reflexión estática sin RTTI ni heap.
 */
enum class PropertyType : uint8_t {
    Bool = 0, ///< Booleano (`bool`).
    Int32,    ///< Entero con signo de 32 bits.
    UInt8,    ///< Entero sin signo de 8 bits.
    UInt16,   ///< Entero sin signo de 16 bits.
    UInt32,   ///< Entero sin signo de 32 bits.
    Float,    ///< Flotante de precisión simple.
    Vec3,     ///< Vector 3D (`Point3D`).
    Quat,     ///< Cuaternión (`Quaternion`).
    Color     ///< Color RGBA (`ColorRGBA`).
};

/**
 * @brief Mapeo en tiempo de compilación de tipos C++20 a `PropertyType`.
 */
template <typename T>
struct PropertyTypeTraits {
    static constexpr bool isSupported = false; ///< Indica si el tipo `T` está soportado.
};

/// @cond INTERNAL
template <> struct PropertyTypeTraits<bool>       { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Bool; };
template <> struct PropertyTypeTraits<int32_t>    { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Int32; };
template <> struct PropertyTypeTraits<uint8_t>    { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::UInt8; };
template <> struct PropertyTypeTraits<uint16_t>   { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::UInt16; };
template <> struct PropertyTypeTraits<uint32_t>   { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::UInt32; };
template <> struct PropertyTypeTraits<float>      { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Float; };
template <> struct PropertyTypeTraits<Point3D>    { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Vec3; };
template <> struct PropertyTypeTraits<Quaternion> { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Quat; };
template <> struct PropertyTypeTraits<ColorRGBA>  { static constexpr bool isSupported = true; static constexpr PropertyType type = PropertyType::Color; };
/// @endcond

/**
 * @brief Devuelve el `PropertyType` correspondiente al tipo C++ `T`.
 * @tparam T Tipo C++ soportado por ComponentReflection.
 * @return Valor PropertyType correspondiente a T.
 */
template <typename T>
[[nodiscard]] constexpr PropertyType PropertyTypeOf() noexcept {
    static_assert(PropertyTypeTraits<T>::isSupported, "Tipo no soportado por ComponentReflection");
    return PropertyTypeTraits<T>::type;
}

/**
 * @brief Descriptor inmutable de un campo perteneciente a un componente ECS.
 */
struct PropertyDescriptor {
    std::string_view name{}; ///< Nombre de la propiedad.
    uint32_t nameHash{0}; ///< Hash FNV-1a de `name`.
    PropertyType type{PropertyType::Float}; ///< Tipo de dato de la propiedad.
    size_t offset{0}; ///< Desplazamiento en bytes dentro del struct.
    size_t size{0}; ///< Tamaño en bytes del campo.
    float minValue{-1.0e9f}; ///< Valor mínimo permitido si `hasRange` es `true`.
    float maxValue{1.0e9f}; ///< Valor máximo permitido si `hasRange` es `true`.
    bool hasRange{false}; ///< Indica si el campo tiene rango acotado.
    bool isSerializable{true}; ///< Indica si se incluye en serialización.
};

/**
 * @brief Construye un PropertyDescriptor en tiempo de compilación.
 * @param name Nombre de la propiedad.
 * @param type Tipo de propiedad.
 * @param offset Desplazamiento en bytes dentro del componente.
 * @param size Tamaño en bytes del campo.
 * @param serializable Indica si la propiedad se serializa.
 * @param hasRange Indica si la propiedad posee rango acotado.
 * @param minVal Valor mínimo permitido cuando hasRange es true.
 * @param maxVal Valor máximo permitido cuando hasRange es true.
 * @return Descriptor de propiedad inicializado.
 */
[[nodiscard]] constexpr PropertyDescriptor MakeProp(
    std::string_view name,
    PropertyType type,
    size_t offset,
    size_t size,
    bool serializable = true,
    bool hasRange = false,
    float minVal = -1.0e9f,
    float maxVal = 1.0e9f) noexcept {
    return PropertyDescriptor{
        name,
        HashTypeName(name),
        type,
        offset,
        size,
        minVal,
        maxVal,
        hasRange,
        serializable
    };
}

/**
 * @brief Descriptor inmutable de tipo para componentes ECS standard-layout.
 */
struct TypeDescriptor {
    std::string_view name{};                 ///< Nombre simbólico del componente.
    uint32_t typeHash{0};                    ///< Hash FNV-1a del nombre del componente.
    size_t byteSize{0};                      ///< Tamaño total en bytes del componente.
    size_t alignment{0};                     ///< Alineación en bytes del componente.
    const PropertyDescriptor* properties{nullptr}; ///< Puntero al arreglo estático de propiedades.
    size_t propertyCount{0};                 ///< Número de propiedades reflejadas.

    /**
     * @brief Busca una propiedad por su nombre exacto.
     * @param propName Nombre de la propiedad a buscar.
     * @return Puntero al descriptor si existe, o nullptr.
     */
    [[nodiscard]] constexpr const PropertyDescriptor* FindProperty(std::string_view propName) const noexcept {
        const uint32_t h = HashTypeName(propName);
        for (size_t i = 0; i < propertyCount; ++i) {
            if (properties[i].nameHash == h && properties[i].name == propName) {
                return &properties[i];
            }
        }
        return nullptr;
    }

    /**
     * @brief Busca una propiedad por su hash FNV-1a.
     * @param hash Hash FNV-1a del nombre de la propiedad.
     * @return Puntero al descriptor si existe, o nullptr.
     */
    [[nodiscard]] constexpr const PropertyDescriptor* FindPropertyByHash(uint32_t hash) const noexcept {
        for (size_t i = 0; i < propertyCount; ++i) {
            if (properties[i].nameHash == hash) {
                return &properties[i];
            }
        }
        return nullptr;
    }
};

/**
 * @brief Plantilla de rasgo de reflexión estática para componentes ECS.
 * @tparam T Tipo de componente ECS.
 */
template <typename T>
struct ComponentReflector;

/**
 * @brief Obtiene el TypeDescriptor estático asociado al componente T.
 * @tparam T Tipo de componente ECS.
 * @return Referencia constante al TypeDescriptor de T.
 */
template <typename T>
[[nodiscard]] constexpr const TypeDescriptor& GetTypeDescriptor() noexcept {
    return ComponentReflector<T>::GetDescriptor();
}

// -----------------------------------------------------------------------------
// Especializaciones constexpr para los 6 componentes núcleo del motor
// -----------------------------------------------------------------------------

/** @brief Especialización de reflexión estática para TransformComponent. */
template <>
struct ComponentReflector<TransformComponent> {
    static_assert(std::is_standard_layout_v<TransformComponent>, "TransformComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 3> kProperties = {{
        MakeProp("position", PropertyType::Vec3, offsetof(TransformComponent, position), sizeof(Point3D)),
        MakeProp("rotation", PropertyType::Vec3, offsetof(TransformComponent, rotation), sizeof(Point3D)),
        MakeProp("scale",    PropertyType::Vec3, offsetof(TransformComponent, scale),    sizeof(Point3D))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "Transform",
        HashTypeName("Transform"),
        sizeof(TransformComponent),
        alignof(TransformComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de TransformComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/** @brief Especialización de reflexión estática para MeshComponent. */
template <>
struct ComponentReflector<MeshComponent> {
    static_assert(std::is_standard_layout_v<MeshComponent>, "MeshComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 5> kProperties = {{
        MakeProp("primitiveMode", PropertyType::UInt32, offsetof(MeshComponent, primitiveMode), sizeof(uint32_t)),
        MakeProp("vertexStride",  PropertyType::UInt16, offsetof(MeshComponent, vertexStride),  sizeof(uint16_t)),
        MakeProp("indexType",     PropertyType::UInt8,  offsetof(MeshComponent, indexType),     sizeof(uint8_t), true, true, 0.0f, 1.0f),
        MakeProp("isVisible",     PropertyType::Bool,   offsetof(MeshComponent, isVisible),     sizeof(bool)),
        MakeProp("castShadows",   PropertyType::Bool,   offsetof(MeshComponent, castShadows),   sizeof(bool))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "Mesh",
        HashTypeName("Mesh"),
        sizeof(MeshComponent),
        alignof(MeshComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de MeshComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/** @brief Especialización de reflexión estática para MaterialComponent. */
template <>
struct ComponentReflector<MaterialComponent> {
    static_assert(std::is_standard_layout_v<MaterialComponent>, "MaterialComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 11> kProperties = {{
        MakeProp("baseColor",    PropertyType::Color,  offsetof(MaterialComponent, baseColor),    sizeof(ColorRGBA)),
        MakeProp("roughness",    PropertyType::Float,  offsetof(MaterialComponent, roughness),    sizeof(float), true, true, 0.0f, 1.0f),
        MakeProp("metallic",     PropertyType::Float,  offsetof(MaterialComponent, metallic),     sizeof(float), true, true, 0.0f, 1.0f),
        MakeProp("uvTiling",     PropertyType::Float,  offsetof(MaterialComponent, uvTiling),     sizeof(float), true, true, 0.001f, 1024.0f),
        MakeProp("materialMode", PropertyType::Float,  offsetof(MaterialComponent, materialMode), sizeof(float), true, true, 0.0f, 16.0f),
        MakeProp("customParam",  PropertyType::Float,  offsetof(MaterialComponent, customParam),  sizeof(float)),
        MakeProp("textureId",    PropertyType::UInt32, offsetof(MaterialComponent, textureId),    sizeof(uint32_t)),
        MakeProp("blendMode",    PropertyType::UInt8,  offsetof(MaterialComponent, blendMode),    sizeof(BlendMode), true, true, 0.0f, 3.0f),
        MakeProp("depthTest",    PropertyType::Bool,   offsetof(MaterialComponent, depthTest),    sizeof(bool)),
        MakeProp("depthWrite",   PropertyType::Bool,   offsetof(MaterialComponent, depthWrite),   sizeof(bool)),
        MakeProp("isVisible",    PropertyType::Bool,   offsetof(MaterialComponent, isVisible),    sizeof(bool))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "Material",
        HashTypeName("Material"),
        sizeof(MaterialComponent),
        alignof(MaterialComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de MaterialComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/** @brief Especialización de reflexión estática para LightComponent. */
template <>
struct ComponentReflector<LightComponent> {
    static_assert(std::is_standard_layout_v<LightComponent>, "LightComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 7> kProperties = {{
        MakeProp("color",       PropertyType::Color, offsetof(LightComponent, color),       sizeof(ColorRGBA)),
        MakeProp("intensity",   PropertyType::Float, offsetof(LightComponent, intensity),   sizeof(float), true, true, 0.0f, 1000.0f),
        MakeProp("range",       PropertyType::Float, offsetof(LightComponent, range),       sizeof(float), true, true, 0.01f, 10000.0f),
        MakeProp("spotAngle",   PropertyType::Float, offsetof(LightComponent, spotAngle),   sizeof(float), true, true, 0.0f, 3.141593f),
        MakeProp("type",        PropertyType::UInt8, offsetof(LightComponent, type),        sizeof(LightType), true, true, 0.0f, 2.0f),
        MakeProp("castShadows", PropertyType::Bool,  offsetof(LightComponent, castShadows), sizeof(bool)),
        MakeProp("isEnabled",   PropertyType::Bool,  offsetof(LightComponent, isEnabled),   sizeof(bool))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "Light",
        HashTypeName("Light"),
        sizeof(LightComponent),
        alignof(LightComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de LightComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/** @brief Especialización de reflexión estática para ColliderComponent. */
template <>
struct ComponentReflector<ColliderComponent> {
    static_assert(std::is_standard_layout_v<ColliderComponent>, "ColliderComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 9> kProperties = {{
        MakeProp("localOffset",   PropertyType::Vec3,   offsetof(ColliderComponent, localOffset),   sizeof(Point3D)),
        MakeProp("halfExtents",   PropertyType::Vec3,   offsetof(ColliderComponent, halfExtents),   sizeof(Point3D)),
        MakeProp("orientation",   PropertyType::Quat,   offsetof(ColliderComponent, orientation),   sizeof(Quaternion)),
        MakeProp("radius",        PropertyType::Float,  offsetof(ColliderComponent, radius),        sizeof(float), true, true, 0.001f, 10000.0f),
        MakeProp("shape",         PropertyType::UInt8,  offsetof(ColliderComponent, shape),         sizeof(ColliderShape), true, true, 0.0f, 2.0f),
        MakeProp("isStatic",      PropertyType::Bool,   offsetof(ColliderComponent, isStatic),      sizeof(bool)),
        MakeProp("isSolid",       PropertyType::Bool,   offsetof(ColliderComponent, isSolid),       sizeof(bool)),
        MakeProp("layer",         PropertyType::UInt16, offsetof(ColliderComponent, layer),         sizeof(uint16_t)),
        MakeProp("collisionMask", PropertyType::UInt16, offsetof(ColliderComponent, collisionMask), sizeof(uint16_t))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "Collider",
        HashTypeName("Collider"),
        sizeof(ColliderComponent),
        alignof(ColliderComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de ColliderComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/** @brief Especialización de reflexión estática para RigidBodyComponent. */
template <>
struct ComponentReflector<RigidBodyComponent> {
    static_assert(std::is_standard_layout_v<RigidBodyComponent>, "RigidBodyComponent debe ser standard-layout");
    /// @brief Arreglo de propiedades reflejadas.
    static constexpr std::array<PropertyDescriptor, 8> kProperties = {{
        MakeProp("motionType",     PropertyType::UInt8, offsetof(RigidBodyComponent, motionType),     sizeof(RigidBodyMotionType), true, true, 0.0f, 2.0f),
        MakeProp("mass",           PropertyType::Float, offsetof(RigidBodyComponent, mass),           sizeof(float), true, true, 0.0f, 100000.0f),
        MakeProp("restitution",    PropertyType::Float, offsetof(RigidBodyComponent, restitution),    sizeof(float), true, true, 0.0f, 1.0f),
        MakeProp("friction",       PropertyType::Float, offsetof(RigidBodyComponent, friction),       sizeof(float), true, true, 0.0f, 1.5f),
        MakeProp("linearDamping",  PropertyType::Float, offsetof(RigidBodyComponent, linearDamping),  sizeof(float), true, true, 0.0f, 10.0f),
        MakeProp("angularDamping", PropertyType::Float, offsetof(RigidBodyComponent, angularDamping), sizeof(float), true, true, 0.0f, 10.0f),
        MakeProp("gravityScale",   PropertyType::Float, offsetof(RigidBodyComponent, gravityScale),   sizeof(float), true, true, -10.0f, 10.0f),
        MakeProp("canSleep",       PropertyType::Bool,  offsetof(RigidBodyComponent, canSleep),       sizeof(bool))
    }};
    static constexpr TypeDescriptor kDesc{ ///< Descriptor de tipo estático.
        "RigidBody",
        HashTypeName("RigidBody"),
        sizeof(RigidBodyComponent),
        alignof(RigidBodyComponent),
        kProperties.data(),
        kProperties.size()
    };
    /**
     * @brief Retorna el TypeDescriptor de RigidBodyComponent.
     * @return Referencia constante al descriptor estático.
     */
    [[nodiscard]] static constexpr const TypeDescriptor& GetDescriptor() noexcept { return kDesc; }
};

/**
 * @brief Registro estático global de todos los componentes reflejados en tiempo de compilación.
 */
struct ReflectionRegistry {
    /// @brief Arreglo estático de descriptores registrados.
    static constexpr std::array<const TypeDescriptor*, 6> kTypes = {{
        &GetTypeDescriptor<TransformComponent>(),
        &GetTypeDescriptor<MeshComponent>(),
        &GetTypeDescriptor<MaterialComponent>(),
        &GetTypeDescriptor<LightComponent>(),
        &GetTypeDescriptor<ColliderComponent>(),
        &GetTypeDescriptor<RigidBodyComponent>()
    }};

    /**
     * @brief Retorna el número de tipos de componentes registrados.
     * @return Cantidad de tipos en el registro.
     */
    [[nodiscard]] static constexpr size_t GetTypeCount() noexcept {
        return kTypes.size();
    }

    /**
     * @brief Obtiene un descriptor de tipo por índice.
     * @param idx Índice en el registro.
     * @return Puntero al TypeDescriptor o nullptr si está fuera de rango.
     */
    [[nodiscard]] static constexpr const TypeDescriptor* GetTypeByIndex(size_t idx) noexcept {
        return (idx < kTypes.size()) ? kTypes[idx] : nullptr;
    }

    /**
     * @brief Busca un descriptor de tipo por su nombre exacto.
     * @param name Nombre del componente.
     * @return Puntero al TypeDescriptor o nullptr si no se encuentra.
     */
    [[nodiscard]] static constexpr const TypeDescriptor* FindType(std::string_view name) noexcept {
        const uint32_t h = HashTypeName(name);
        for (const TypeDescriptor* desc : kTypes) {
            if (desc && desc->typeHash == h && desc->name == name) {
                return desc;
            }
        }
        return nullptr;
    }

    /**
     * @brief Busca un descriptor de tipo por su hash FNV-1a.
     * @param hash Hash FNV-1a del nombre del componente.
     * @return Puntero al descriptor o nullptr si no se encuentra.
     */
    [[nodiscard]] static constexpr const TypeDescriptor* FindTypeByHash(uint32_t hash) noexcept {
        for (const TypeDescriptor* desc : kTypes) {
            if (desc && desc->typeHash == hash) {
                return desc;
            }
        }
        return nullptr;
    }
};

// -----------------------------------------------------------------------------
// Helpers seguros de lectura/escritura por reflexión (Zero-Alloc, std::memcpy)
// -----------------------------------------------------------------------------

/**
 * @brief Lee de forma segura el valor de una propiedad reflejada mediante std::memcpy.
 * @tparam ValueT Tipo C++ esperado de la propiedad.
 * @param desc Descriptor de tipo del componente.
 * @param instance Puntero a la instancia del componente.
 * @param prop Descriptor de la propiedad a leer.
 * @param outVal Variable de salida donde se copiará el valor.
 * @return true si la lectura fue válida y segura; false en caso contrario.
 */
template <typename ValueT>
[[nodiscard]] inline bool ReadProperty(const TypeDescriptor& desc, const void* instance,
                                       const PropertyDescriptor& prop, ValueT& outVal) noexcept {
    if (!instance) return false;
    if (prop.type != PropertyTypeOf<ValueT>()) return false;
    if (sizeof(ValueT) != prop.size) return false;
    if (prop.offset + prop.size > desc.byteSize) return false;

    const auto* base = static_cast<const uint8_t*>(instance);
    std::memcpy(&outVal, base + prop.offset, sizeof(ValueT));
    return true;
}

/**
 * @brief Escribe de forma segura el valor de una propiedad reflejada aplicando saneamiento y clamping.
 * @tparam ValueT Tipo C++ esperado de la propiedad.
 * @param desc Descriptor de tipo del componente.
 * @param instance Puntero mutable a la instancia del componente.
 * @param prop Descriptor de la propiedad a escribir.
 * @param inVal Valor de entrada a validar y copiar.
 * @return true si la escritura fue válida; false en caso contrario.
 */
template <typename ValueT>
[[nodiscard]] inline bool WriteProperty(const TypeDescriptor& desc, void* instance,
                                        const PropertyDescriptor& prop, const ValueT& inVal) noexcept {
    if (!instance) return false;
    if (prop.type != PropertyTypeOf<ValueT>()) return false;
    if (sizeof(ValueT) != prop.size) return false;
    if (prop.offset + prop.size > desc.byteSize) return false;

    ValueT sanitized = inVal;
    if constexpr (std::is_same_v<ValueT, float>) {
        if (!std::isfinite(sanitized)) return false;
        if (prop.hasRange) {
            sanitized = std::clamp(sanitized, prop.minValue, prop.maxValue);
        }
    } else if constexpr (std::is_same_v<ValueT, Point3D>) {
        if (!std::isfinite(sanitized.x) || !std::isfinite(sanitized.y) || !std::isfinite(sanitized.z)) {
            return false;
        }
    } else if constexpr (std::is_same_v<ValueT, Quaternion>) {
        if (!std::isfinite(sanitized.x) || !std::isfinite(sanitized.y) ||
            !std::isfinite(sanitized.z) || !std::isfinite(sanitized.w)) {
            return false;
        }
    } else if constexpr (std::is_same_v<ValueT, int32_t>) {
        if (prop.hasRange) {
            const int32_t minI = static_cast<int32_t>(prop.minValue);
            const int32_t maxI = static_cast<int32_t>(prop.maxValue);
            sanitized = std::clamp(sanitized, minI, maxI);
        }
    } else if constexpr (std::is_same_v<ValueT, uint8_t>) {
        if (prop.hasRange) {
            const uint8_t minU = static_cast<uint8_t>(std::max(0.0f, prop.minValue));
            const uint8_t maxU = static_cast<uint8_t>(std::min(255.0f, prop.maxValue));
            sanitized = std::clamp(sanitized, minU, maxU);
        }
    } else if constexpr (std::is_same_v<ValueT, uint16_t>) {
        if (prop.hasRange) {
            const uint16_t minU = static_cast<uint16_t>(std::max(0.0f, prop.minValue));
            const uint16_t maxU = static_cast<uint16_t>(std::min(65535.0f, prop.maxValue));
            sanitized = std::clamp(sanitized, minU, maxU);
        }
    } else if constexpr (std::is_same_v<ValueT, uint32_t>) {
        if (prop.hasRange) {
            const uint32_t minU = static_cast<uint32_t>(std::max(0.0f, prop.minValue));
            const uint32_t maxU = static_cast<uint32_t>(prop.maxValue);
            sanitized = std::clamp(sanitized, minU, maxU);
        }
    }

    auto* base = static_cast<uint8_t*>(instance);
    std::memcpy(base + prop.offset, &sanitized, sizeof(ValueT));
    return true;
}

} // namespace Neleo
