#include "Core/ECS/SceneSerializer.hpp"
#include "Core/ECS/ComponentReflection.hpp"
#include "Core/StackString.hpp"
#include "Core/Storage/VirtualFileSystem.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace Neleo {

namespace {

struct BufferWriter {
    char* buf{nullptr};
    size_t capacity{0};
    size_t offset{0};
    bool overflow{false};

#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    bool AppendFormat(const char* fmt, ...) noexcept {
        if (overflow || !buf || capacity == 0) {
            overflow = true;
            return false;
        }
        if (offset >= capacity) {
            overflow = true;
            return false;
        }
        va_list args;
        va_start(args, fmt);
        const int written = std::vsnprintf(buf + offset, capacity - offset, fmt, args);
        va_end(args);

        if (written < 0 || static_cast<size_t>(written) >= (capacity - offset)) {
            overflow = true;
            if (capacity > 0) {
                buf[capacity - 1] = '\0';
            }
            return false;
        }
        offset += static_cast<size_t>(written);
        return true;
    }
};

struct PrefabEntry {
    std::string_view name{};
    uint32_t nameHash{0};
    std::string_view body{};
    bool active{false};
};

[[nodiscard]] std::string_view Trim(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

[[nodiscard]] std::string_view StripQuotes(std::string_view sv) noexcept {
    sv = Trim(sv);
    if (sv.size() >= 2 && sv.front() == '"' && sv.back() == '"') {
        sv.remove_prefix(1);
        sv.remove_suffix(1);
    }
    return Trim(sv);
}

[[nodiscard]] bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb)) return false;
    }
    return true;
}

[[nodiscard]] bool CopyTokenToCString(std::string_view tok, char* outBuf, size_t bufSize) noexcept {
    tok = Trim(tok);
    if (tok.empty() || tok.size() >= bufSize) return false;
    std::memcpy(outBuf, tok.data(), tok.size());
    outBuf[tok.size()] = '\0';
    return true;
}

[[nodiscard]] bool ParseBoolValue(std::string_view val, bool& outBool) noexcept {
    val = Trim(val);
    if (EqualsIgnoreCase(val, "true") || val == "1" || EqualsIgnoreCase(val, "on")) {
        outBool = true;
        return true;
    }
    if (EqualsIgnoreCase(val, "false") || val == "0" || EqualsIgnoreCase(val, "off")) {
        outBool = false;
        return true;
    }
    return false;
}

[[nodiscard]] bool ParseInt64Value(std::string_view val, long long& outVal) noexcept {
    char numBuf[64]{};
    if (!CopyTokenToCString(val, numBuf, sizeof(numBuf))) return false;
    char* endPtr = nullptr;
    const long long parsed = std::strtoll(numBuf, &endPtr, 10);
    if (endPtr == numBuf || *endPtr != '\0') return false;
    outVal = parsed;
    return true;
}

[[nodiscard]] bool ParseFloatValue(std::string_view val, float& outVal) noexcept {
    char numBuf[64]{};
    if (!CopyTokenToCString(val, numBuf, sizeof(numBuf))) return false;
    char* endPtr = nullptr;
    const float parsed = std::strtof(numBuf, &endPtr);
    if (endPtr == numBuf || *endPtr != '\0' || !std::isfinite(parsed)) return false;
    outVal = parsed;
    return true;
}

[[nodiscard]] bool NextCommaPart(std::string_view& rest, std::string_view& outPart) noexcept {
    rest = Trim(rest);
    if (rest.empty()) return false;
    const size_t comma = rest.find(',');
    if (comma == std::string_view::npos) {
        outPart = rest;
        rest = std::string_view{};
        return true;
    }
    outPart = Trim(rest.substr(0, comma));
    rest.remove_prefix(comma + 1);
    return true;
}

[[nodiscard]] bool ParseVec3Value(std::string_view val, Point3D& outVec) noexcept {
    std::string_view p0, p1, p2;
    if (!NextCommaPart(val, p0) || !NextCommaPart(val, p1) || !NextCommaPart(val, p2)) return false;
    if (!Trim(val).empty()) return false;
    return ParseFloatValue(p0, outVec.x) && ParseFloatValue(p1, outVec.y) && ParseFloatValue(p2, outVec.z);
}

[[nodiscard]] bool ParseQuatValue(std::string_view val, Quaternion& outQuat) noexcept {
    std::string_view p0, p1, p2, p3;
    if (!NextCommaPart(val, p0) || !NextCommaPart(val, p1) || !NextCommaPart(val, p2) || !NextCommaPart(val, p3)) {
        return false;
    }
    if (!Trim(val).empty()) return false;
    return ParseFloatValue(p0, outQuat.x) && ParseFloatValue(p1, outQuat.y) &&
           ParseFloatValue(p2, outQuat.z) && ParseFloatValue(p3, outQuat.w);
}

[[nodiscard]] bool ParseColorValue(std::string_view val, ColorRGBA& outColor) noexcept {
    std::string_view p0, p1, p2, p3;
    if (!NextCommaPart(val, p0) || !NextCommaPart(val, p1) || !NextCommaPart(val, p2) || !NextCommaPart(val, p3)) {
        return false;
    }
    if (!Trim(val).empty()) return false;
    long long r = 0, g = 0, b = 0, a = 0;
    if (!ParseInt64Value(p0, r) || !ParseInt64Value(p1, g) || !ParseInt64Value(p2, b) || !ParseInt64Value(p3, a)) {
        return false;
    }
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || a < 0 || a > 255) {
        return false;
    }
    outColor.r = static_cast<uint8_t>(r);
    outColor.g = static_cast<uint8_t>(g);
    outColor.b = static_cast<uint8_t>(b);
    outColor.a = static_cast<uint8_t>(a);
    return true;
}

template <typename ComponentT>
[[nodiscard]] ComponentT& EnsureComponent(ECSWorld& world, Entity entity) noexcept {
    if (ComponentT* existing = world.GetComponent<ComponentT>(entity)) {
        return *existing;
    }
    return world.AddComponent<ComponentT>(entity);
}

[[nodiscard]] void* ResolveOrCreateComponent(ECSWorld& world, Entity entity,
                                             std::string_view compName,
                                             const TypeDescriptor*& outDesc) noexcept {
    outDesc = ReflectionRegistry::FindType(compName);
    if (!outDesc) return nullptr;

    const uint32_t h = outDesc->typeHash;
    if (h == GetTypeDescriptor<TransformComponent>().typeHash) {
        return &EnsureComponent<TransformComponent>(world, entity);
    }
    if (h == GetTypeDescriptor<MeshComponent>().typeHash) {
        return &EnsureComponent<MeshComponent>(world, entity);
    }
    if (h == GetTypeDescriptor<MaterialComponent>().typeHash) {
        return &EnsureComponent<MaterialComponent>(world, entity);
    }
    if (h == GetTypeDescriptor<LightComponent>().typeHash) {
        return &EnsureComponent<LightComponent>(world, entity);
    }
    if (h == GetTypeDescriptor<ColliderComponent>().typeHash) {
        return &EnsureComponent<ColliderComponent>(world, entity);
    }
    if (h == GetTypeDescriptor<RigidBodyComponent>().typeHash) {
        return &EnsureComponent<RigidBodyComponent>(world, entity);
    }
    return nullptr;
}

[[nodiscard]] bool ApplyPropertyFromString(const TypeDescriptor& desc, void* instance,
                                           const PropertyDescriptor& prop, std::string_view val) noexcept {
    switch (prop.type) {
        case PropertyType::Bool: {
            bool b = false;
            return ParseBoolValue(val, b) && WriteProperty(desc, instance, prop, b);
        }
        case PropertyType::Int32: {
            long long v = 0;
            if (!ParseInt64Value(val, v)) return false;
            if (v < std::numeric_limits<int32_t>::min() || v > std::numeric_limits<int32_t>::max()) return false;
            return WriteProperty(desc, instance, prop, static_cast<int32_t>(v));
        }
        case PropertyType::UInt8: {
            long long v = 0;
            if (!ParseInt64Value(val, v) || v < 0 || v > 255) return false;
            return WriteProperty(desc, instance, prop, static_cast<uint8_t>(v));
        }
        case PropertyType::UInt16: {
            long long v = 0;
            if (!ParseInt64Value(val, v) || v < 0 || v > 65535) return false;
            return WriteProperty(desc, instance, prop, static_cast<uint16_t>(v));
        }
        case PropertyType::UInt32: {
            long long v = 0;
            if (!ParseInt64Value(val, v) || v < 0 || v > static_cast<long long>(std::numeric_limits<uint32_t>::max())) {
                return false;
            }
            return WriteProperty(desc, instance, prop, static_cast<uint32_t>(v));
        }
        case PropertyType::Float: {
            float f = 0.0f;
            return ParseFloatValue(val, f) && WriteProperty(desc, instance, prop, f);
        }
        case PropertyType::Vec3: {
            Point3D v{};
            return ParseVec3Value(val, v) && WriteProperty(desc, instance, prop, v);
        }
        case PropertyType::Quat: {
            Quaternion q{};
            return ParseQuatValue(val, q) && WriteProperty(desc, instance, prop, q);
        }
        case PropertyType::Color: {
            ColorRGBA c{};
            return ParseColorValue(val, c) && WriteProperty(desc, instance, prop, c);
        }
    }
    return false;
}

void FinalizeEntityComponents(ECSWorld& world, Entity entity) noexcept {
    if (!world.IsAlive(entity)) return;

    if (auto* tr = world.GetComponent<TransformComponent>(entity)) {
        tr->isDirty = true;
    }

    if (auto* rb = world.GetComponent<RigidBodyComponent>(entity)) {
        const auto* col = world.GetComponent<ColliderComponent>(entity);
        if (col && col->shape == ColliderShape::OBB) {
            rb->orientation = col->orientation.Normalized();
        }

        if (rb->motionType != RigidBodyMotionType::Dynamic || rb->mass <= 0.001f) {
            rb->invMass = 0.0f;
            rb->invInertiaLocal = Point3D{0.0f, 0.0f, 0.0f};
            if (rb->motionType == RigidBodyMotionType::Static) {
                rb->canSleep = false;
            }
        } else {
            const float m = rb->mass;
            rb->invMass = 1.0f / m;

            if (col && (col->shape == ColliderShape::AABB || col->shape == ColliderShape::OBB)) {
                const float w = 2.0f * std::max(col->halfExtents.x, 0.01f);
                const float h = 2.0f * std::max(col->halfExtents.y, 0.01f);
                const float d = 2.0f * std::max(col->halfExtents.z, 0.01f);
                const float factor = m / 12.0f;
                const float ix = factor * (h * h + d * d);
                const float iy = factor * (w * w + d * d);
                const float iz = factor * (w * w + h * h);
                rb->invInertiaLocal = Point3D{1.0f / ix, 1.0f / iy, 1.0f / iz};
            } else {
                const float r = (col && col->radius > 0.01f) ? col->radius : 0.5f;
                const float inertia = 0.4f * m * r * r;
                const float invI = 1.0f / inertia;
                rb->invInertiaLocal = Point3D{invI, invI, invI};
            }
        }
    }
}

void ApplyPropertyLines(ECSWorld& world, Entity entity, std::string_view blockBody,
                        SceneLoadResult* outResult) noexcept {
    size_t pos = 0;
    while (pos < blockBody.size()) {
        size_t nl = blockBody.find('\n', pos);
        if (nl == std::string_view::npos) nl = blockBody.size();

        std::string_view line = Trim(blockBody.substr(pos, nl - pos));
        pos = nl + 1;

        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            if (outResult) ++outResult->warningsCount;
            continue;
        }

        const std::string_view lhs = Trim(line.substr(0, eq));
        const std::string_view rhs = Trim(line.substr(eq + 1));
        const size_t dot = lhs.find('.');
        if (dot == std::string_view::npos) {
            if (outResult) ++outResult->warningsCount;
            continue;
        }

        const std::string_view compName = Trim(lhs.substr(0, dot));
        const std::string_view propName = Trim(lhs.substr(dot + 1));

        const TypeDescriptor* desc = nullptr;
        void* instance = ResolveOrCreateComponent(world, entity, compName, desc);
        if (!desc || !instance) {
            if (outResult) ++outResult->warningsCount;
            continue;
        }

        const PropertyDescriptor* prop = desc->FindProperty(propName);
        if (!prop || !prop->isSerializable) {
            if (outResult) ++outResult->warningsCount;
            continue;
        }

        if (ApplyPropertyFromString(*desc, instance, *prop, rhs)) {
            if (outResult) ++outResult->propertiesApplied;
        } else {
            if (outResult) ++outResult->warningsCount;
        }
    }
}

[[nodiscard]] bool SerializeComponentProperties(BufferWriter& writer, const TypeDescriptor& desc,
                                                const void* instance) noexcept {
    if (!instance) return true;

    for (size_t i = 0; i < desc.propertyCount; ++i) {
        const PropertyDescriptor& prop = desc.properties[i];
        if (!prop.isSerializable) continue;

        if (!writer.AppendFormat("%.*s.%.*s = ",
                                 static_cast<int>(desc.name.size()), desc.name.data(),
                                 static_cast<int>(prop.name.size()), prop.name.data())) {
            return false;
        }

        switch (prop.type) {
            case PropertyType::Bool: {
                bool v = false;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%s\n", v ? "true" : "false")) return false;
                break;
            }
            case PropertyType::Int32: {
                int32_t v = 0;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%d\n", static_cast<int>(v))) return false;
                break;
            }
            case PropertyType::UInt8: {
                uint8_t v = 0;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%u\n", static_cast<unsigned>(v))) return false;
                break;
            }
            case PropertyType::UInt16: {
                uint16_t v = 0;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%u\n", static_cast<unsigned>(v))) return false;
                break;
            }
            case PropertyType::UInt32: {
                uint32_t v = 0;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%u\n", static_cast<unsigned>(v))) return false;
                break;
            }
            case PropertyType::Float: {
                float v = 0.0f;
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%.6g\n", static_cast<double>(v))) return false;
                break;
            }
            case PropertyType::Vec3: {
                Point3D v{};
                if (!ReadProperty(desc, instance, prop, v)) return false;
                if (!writer.AppendFormat("%.6g, %.6g, %.6g\n",
                                         static_cast<double>(v.x),
                                         static_cast<double>(v.y),
                                         static_cast<double>(v.z))) {
                    return false;
                }
                break;
            }
            case PropertyType::Quat: {
                Quaternion q{};
                if (!ReadProperty(desc, instance, prop, q)) return false;
                if (!writer.AppendFormat("%.6g, %.6g, %.6g, %.6g\n",
                                         static_cast<double>(q.x),
                                         static_cast<double>(q.y),
                                         static_cast<double>(q.z),
                                         static_cast<double>(q.w))) {
                    return false;
                }
                break;
            }
            case PropertyType::Color: {
                ColorRGBA c{};
                if (!ReadProperty(desc, instance, prop, c)) return false;
                if (!writer.AppendFormat("%u, %u, %u, %u\n",
                                         static_cast<unsigned>(c.r),
                                         static_cast<unsigned>(c.g),
                                         static_cast<unsigned>(c.b),
                                         static_cast<unsigned>(c.a))) {
                    return false;
                }
                break;
            }
        }
    }
    return true;
}

[[nodiscard]] bool SerializeEntityInternal(const ECSWorld& world, Entity entity,
                                           std::string_view entityName,
                                           BufferWriter& writer) noexcept {
    if (!world.IsAlive(entity)) return false;
    if (entityName.empty()) entityName = "Entity";

    if (!writer.AppendFormat("[Entity \"%.*s\"]\n",
                             static_cast<int>(entityName.size()), entityName.data())) {
        return false;
    }

    if (const auto* tr = world.GetComponent<TransformComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<TransformComponent>(), tr)) return false;
    }
    if (const auto* mesh = world.GetComponent<MeshComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<MeshComponent>(), mesh)) return false;
    }
    if (const auto* mat = world.GetComponent<MaterialComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<MaterialComponent>(), mat)) return false;
    }
    if (const auto* light = world.GetComponent<LightComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<LightComponent>(), light)) return false;
    }
    if (const auto* col = world.GetComponent<ColliderComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<ColliderComponent>(), col)) return false;
    }
    if (const auto* rb = world.GetComponent<RigidBodyComponent>(entity)) {
        if (!SerializeComponentProperties(writer, GetTypeDescriptor<RigidBodyComponent>(), rb)) return false;
    }

    return writer.AppendFormat("\n");
}

enum class SectionKind : uint8_t {
    None = 0,
    Prefab,
    Entity
};

struct SectionHeader {
    SectionKind kind{SectionKind::None};
    std::string_view name{};
    std::string_view parentPrefab{};
};

[[nodiscard]] bool ParseSectionHeader(std::string_view line, SectionHeader& outHeader) noexcept {
    line = Trim(line);
    if (line.size() < 3 || line.front() != '[' || line.back() != ']') return false;

    std::string_view inner = Trim(line.substr(1, line.size() - 2));
    if (inner.empty()) return false;

    size_t sp = 0;
    while (sp < inner.size() && inner[sp] != ' ' && inner[sp] != '\t') {
        ++sp;
    }
    const std::string_view keyword = inner.substr(0, sp);
    std::string_view rest = Trim(inner.substr(sp));

    if (keyword == "Prefab") {
        outHeader.kind = SectionKind::Prefab;
        outHeader.name = StripQuotes(rest);
        outHeader.parentPrefab = std::string_view{};
        return !outHeader.name.empty();
    }

    if (keyword == "Entity") {
        outHeader.kind = SectionKind::Entity;
        const size_t colon = rest.find(':');
        if (colon == std::string_view::npos) {
            outHeader.name = StripQuotes(rest);
            outHeader.parentPrefab = std::string_view{};
        } else {
            outHeader.name = StripQuotes(rest.substr(0, colon));
            outHeader.parentPrefab = StripQuotes(rest.substr(colon + 1));
        }
        return !outHeader.name.empty();
    }

    return false;
}

[[nodiscard]] const PrefabEntry* FindPrefab(const std::array<PrefabEntry, SceneSerializer::MAX_PREFABS>& prefabs,
                                            std::string_view name) noexcept {
    const uint32_t h = HashTypeName(name);
    for (const PrefabEntry& entry : prefabs) {
        if (entry.active && entry.nameHash == h && entry.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

void RegisterPrefab(std::array<PrefabEntry, SceneSerializer::MAX_PREFABS>& prefabs,
                    std::string_view name, std::string_view body,
                    SceneLoadResult* outResult) noexcept {
    const uint32_t h = HashTypeName(name);
    for (PrefabEntry& entry : prefabs) {
        if (entry.active && entry.nameHash == h && entry.name == name) {
            entry.body = body;
            return;
        }
    }
    for (PrefabEntry& entry : prefabs) {
        if (!entry.active) {
            entry.name = name;
            entry.nameHash = h;
            entry.body = body;
            entry.active = true;
            if (outResult) ++outResult->prefabsRegistered;
            return;
        }
    }
    if (outResult) ++outResult->warningsCount;
}

} // namespace

bool SceneSerializer::SerializeEntity(const ECSWorld& world, Entity entity,
                                      std::string_view entityName,
                                      char* outBuf, size_t capacity,
                                      size_t* outWritten) noexcept {
    if (!outBuf || capacity == 0 || !world.IsAlive(entity)) {
        if (outWritten) *outWritten = 0;
        return false;
    }

    outBuf[0] = '\0';
    BufferWriter writer{outBuf, capacity, 0, false};
    if (!SerializeEntityInternal(world, entity, entityName, writer) || writer.overflow) {
        if (outWritten) *outWritten = 0;
        return false;
    }

    if (outWritten) *outWritten = writer.offset;
    return true;
}

bool SceneSerializer::SerializeWorld(const ECSWorld& world,
                                     char* outBuf, size_t capacity,
                                     size_t* outWritten) noexcept {
    if (!outBuf || capacity == 0) {
        if (outWritten) *outWritten = 0;
        return false;
    }

    outBuf[0] = '\0';
    BufferWriter writer{outBuf, capacity, 0, false};
    if (!writer.AppendFormat("# Neleo Scene Format v1 (.wscene)\n\n")) {
        if (outWritten) *outWritten = 0;
        return false;
    }

    uint32_t entitySeq = 0;
    bool allOk = true;
    world.ForEachLivingEntity([&](Entity entity) {
        if (!allOk) return;
        StackString<32> nameBuf{};
        nameBuf.Format("E_%u", static_cast<unsigned>(entitySeq++));
        if (!SerializeEntityInternal(world, entity, nameBuf.string_view(), writer)) {
            allOk = false;
        }
    });

    if (!allOk || writer.overflow) {
        if (outWritten) *outWritten = 0;
        return false;
    }

    if (outWritten) *outWritten = writer.offset;
    return true;
}

bool SceneSerializer::LoadFromText(ECSWorld& world, std::string_view text,
                                   SceneLoadResult* outResult,
                                   Entity* outCreatedEntities,
                                   size_t maxCreatedEntities,
                                   size_t* outCreatedCount) noexcept {
    SceneLoadResult localResult{};
    if (outResult) *outResult = SceneLoadResult{};
    if (outCreatedCount) *outCreatedCount = 0;

    size_t createdCaptured = 0;
    std::array<PrefabEntry, MAX_PREFABS> prefabs{};

    SectionHeader currentHeader{};
    size_t currentBodyStart = 0;

    auto flushSection = [&](size_t sectionEndOffset) {
        if (currentHeader.kind == SectionKind::None) return;
        const std::string_view body = (sectionEndOffset >= currentBodyStart)
            ? text.substr(currentBodyStart, sectionEndOffset - currentBodyStart)
            : std::string_view{};

        if (currentHeader.kind == SectionKind::Prefab) {
            RegisterPrefab(prefabs, currentHeader.name, body, &localResult);
        } else if (currentHeader.kind == SectionKind::Entity) {
            if (outCreatedEntities && createdCaptured >= maxCreatedEntities) {
                ++localResult.warningsCount;
                localResult.entityBudgetExceeded = true;
                return;
            }
            const Entity e = world.CreateEntity();
            if (!e.IsValid()) {
                ++localResult.warningsCount;
                return;
            }
            ++localResult.entitiesCreated;
            if (outCreatedEntities) {
                outCreatedEntities[createdCaptured++] = e;
            }

            if (!currentHeader.parentPrefab.empty()) {
                if (const PrefabEntry* prefab = FindPrefab(prefabs, currentHeader.parentPrefab)) {
                    ApplyPropertyLines(world, e, prefab->body, &localResult);
                } else {
                    ++localResult.warningsCount;
                }
            }
            ApplyPropertyLines(world, e, body, &localResult);
            FinalizeEntityComponents(world, e);
        }
    };

    size_t pos = 0;
    while (pos < text.size()) {
        const size_t lineStart = pos;
        size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        pos = (nl < text.size()) ? (nl + 1) : text.size();

        const std::string_view line = Trim(text.substr(lineStart, nl - lineStart));
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }

        if (line.front() == '[') {
            SectionHeader nextHeader{};
            if (ParseSectionHeader(line, nextHeader)) {
                flushSection(lineStart);
                currentHeader = nextHeader;
                currentBodyStart = pos;
            } else {
                ++localResult.warningsCount;
            }
        }
    }
    flushSection(text.size());

    localResult.success = (localResult.entitiesCreated > 0 || localResult.prefabsRegistered > 0);
    if (outCreatedCount) *outCreatedCount = createdCaptured;
    if (outResult) *outResult = localResult;
    return localResult.success;
}

bool SceneSerializer::LoadFromVFS(ECSWorld& world, std::string_view virtualPath,
                                  SceneLoadResult* outResult) noexcept {
    if (outResult) *outResult = SceneLoadResult{};

    VFSAlignedBuffer buffer{};
    if (!VirtualFileSystem::ReadFileAligned(virtualPath, buffer,
                                            VirtualFileSystem::DEFAULT_ALIGNMENT,
                                            MemoryTag::General, "WSceneLoad")) {
        return false;
    }

    const std::string_view text(static_cast<const char*>(buffer.data), buffer.size);
    const bool ok = LoadFromText(world, text, outResult);
    VirtualFileSystem::FreeAlignedBuffer(buffer);
    return ok;
}

Entity SceneSerializer::InstantiatePrefab(ECSWorld& world, std::string_view prefabText,
                                          const Point3D* positionOverride,
                                          SceneLoadResult* outResult) noexcept {
    SceneLoadResult localResult{};
    if (outResult) *outResult = SceneLoadResult{};

    const Entity e = world.CreateEntity();
    if (!e.IsValid()) {
        ++localResult.warningsCount;
        if (outResult) *outResult = localResult;
        return Entity::Null;
    }
    ++localResult.entitiesCreated;

    std::string_view body = prefabText;
    // Si incluye cabecera [Prefab "..."] o [Entity "..."], omitir la línea de cabecera.
    size_t pos = 0;
    while (pos < prefabText.size()) {
        const size_t lineStart = pos;
        size_t nl = prefabText.find('\n', pos);
        if (nl == std::string_view::npos) nl = prefabText.size();
        pos = (nl < prefabText.size()) ? (nl + 1) : prefabText.size();

        const std::string_view line = Trim(prefabText.substr(lineStart, nl - lineStart));
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        if (line.front() == '[') {
            SectionHeader hdr{};
            if (ParseSectionHeader(line, hdr)) {
                body = prefabText.substr(pos);
            }
        }
        break;
    }

    ApplyPropertyLines(world, e, body, &localResult);

    if (positionOverride) {
        auto& tr = EnsureComponent<TransformComponent>(world, e);
        tr.SetPosition(*positionOverride);
    }

    FinalizeEntityComponents(world, e);
    localResult.success = true;
    if (outResult) *outResult = localResult;
    return e;
}

} // namespace Neleo
