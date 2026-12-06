#include "Core/ECS/WorldChunkManager.hpp"
#include "Core/ECS/SceneSerializer.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/Storage/StorageManager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Neleo {

namespace {

inline void WriteU32LE(uint8_t* dst, uint32_t value) noexcept {
    dst[0] = static_cast<uint8_t>(value & 0xFFu);
    dst[1] = static_cast<uint8_t>((value >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((value >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((value >> 24) & 0xFFu);
}

inline void WriteI32LE(uint8_t* dst, int32_t value) noexcept {
    uint32_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    WriteU32LE(dst, bits);
}

inline void WriteF32LE(uint8_t* dst, float value) noexcept {
    uint32_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    WriteU32LE(dst, bits);
}

[[nodiscard]] inline uint32_t ReadU32LE(const uint8_t* src) noexcept {
    return static_cast<uint32_t>(src[0]) |
           (static_cast<uint32_t>(src[1]) << 8) |
           (static_cast<uint32_t>(src[2]) << 16) |
           (static_cast<uint32_t>(src[3]) << 24);
}

[[nodiscard]] inline int32_t ReadI32LE(const uint8_t* src) noexcept {
    const uint32_t bits = ReadU32LE(src);
    int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

[[nodiscard]] inline float ReadF32LE(const uint8_t* src) noexcept {
    const uint32_t bits = ReadU32LE(src);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

[[nodiscard]] int32_t SafeFloorCellCoord(float worldCoord, float cellSize) noexcept {
    if (!std::isfinite(worldCoord) || !std::isfinite(cellSize) || cellSize <= 1e-4f) {
        return 0;
    }
    const double floored = std::floor(static_cast<double>(worldCoord) / static_cast<double>(cellSize));
    if (!std::isfinite(floored)) {
        return 0;
    }
    constexpr double kMinCell = -2147483520.0;
    constexpr double kMaxCell = 2147483520.0;
    const double clamped = (floored < kMinCell) ? kMinCell : ((floored > kMaxCell) ? kMaxCell : floored);
    return static_cast<int32_t>(clamped);
}

[[nodiscard]] int64_t ChebyshevCellDistance(WorldChunkCoord a, WorldChunkCoord b) noexcept {
    const int64_t dx = static_cast<int64_t>(a.x) - static_cast<int64_t>(b.x);
    const int64_t dz = static_cast<int64_t>(a.z) - static_cast<int64_t>(b.z);
    const int64_t adx = (dx < 0) ? -dx : dx;
    const int64_t adz = (dz < 0) ? -dz : dz;
    return (adx > adz) ? adx : adz;
}

[[nodiscard]] uint32_t CountEntitySectionHints(std::string_view text) noexcept {
    uint32_t count = 0u;
    size_t pos = 0u;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        std::string_view line = text.substr(pos, nl - pos);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r')) {
            line.remove_prefix(1);
        }
        if (line.rfind("[Entity", 0) == 0) {
            ++count;
        }
        pos = (nl < text.size()) ? (nl + 1u) : text.size();
    }
    return count;
}

[[nodiscard]] bool FormatChunkPattern(std::string_view pattern,
                                      WorldChunkCoord coord,
                                      StackString<256>& outPath) noexcept {
    outPath.Clear();
    char numX[24]{};
    char numZ[24]{};
    std::snprintf(numX, sizeof(numX), "%d", coord.x);
    std::snprintf(numZ, sizeof(numZ), "%d", coord.z);

    char raw[256]{};
    size_t outIdx = 0u;
    int coordIndex = 0;

    auto appendStr = [&](const char* s) -> bool {
        while (*s != '\0') {
            if (outIdx + 1u >= sizeof(raw)) return false;
            raw[outIdx++] = *s++;
        }
        return true;
    };

    for (size_t i = 0u; i < pattern.size(); ++i) {
        if (pattern[i] == '%' && (i + 1u) < pattern.size() && pattern[i + 1u] == 'd') {
            const char* num = (coordIndex == 0) ? numX : numZ;
            if (!appendStr(num)) return false;
            ++coordIndex;
            ++i;
            continue;
        }
        if (pattern[i] == '{' && (i + 2u) < pattern.size() && pattern[i + 2u] == '}') {
            if (pattern[i + 1u] == 'x' || pattern[i + 1u] == 'X') {
                if (!appendStr(numX)) return false;
                i += 2u;
                continue;
            }
            if (pattern[i + 1u] == 'z' || pattern[i + 1u] == 'Z') {
                if (!appendStr(numZ)) return false;
                i += 2u;
                continue;
            }
        }
        if (outIdx + 1u >= sizeof(raw)) return false;
        raw[outIdx++] = pattern[i];
    }

    raw[outIdx] = '\0';
    outPath = raw;
    return !outPath.empty();
}

} // namespace

uint32_t WorldChunkManager::ComputeCRC32(const uint8_t* data, size_t size) noexcept {
    if (!data || size == 0u) return 0u;

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0u; i < size; ++i) {
        crc ^= static_cast<uint32_t>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            const uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

size_t WorldChunkManager::ComputePackedSize(size_t payloadSize) noexcept {
    const size_t alignedPayload = (payloadSize + (WCHUNK_ALIGNMENT - 1u)) & ~(WCHUNK_ALIGNMENT - 1u);
    return sizeof(WorldChunkHeader) + alignedPayload;
}

bool WorldChunkManager::PackSceneTextToChunkBuffer(WorldChunkCoord coord,
                                                   float cellSize,
                                                   std::string_view wsceneText,
                                                   uint8_t* outBuf,
                                                   size_t outCapacity,
                                                   size_t* outWritten) noexcept {
    if (outWritten) *outWritten = 0u;
    if (!outBuf || wsceneText.empty()) return false;
    if (wsceneText.size() > 0x7FFFFFFFu) return false;

    const float safeCellSize = (cellSize > 1e-4f) ? cellSize : 64.0f;
    const size_t payloadSize = wsceneText.size();
    const size_t packedSize = ComputePackedSize(payloadSize);
    if (outCapacity < packedSize) return false;

    std::memset(outBuf, 0, sizeof(WorldChunkHeader));
    if (packedSize > sizeof(WorldChunkHeader) + payloadSize) {
        std::memset(outBuf + sizeof(WorldChunkHeader) + payloadSize,
                    0,
                    packedSize - (sizeof(WorldChunkHeader) + payloadSize));
    }

    const uint8_t* payloadBytes = reinterpret_cast<const uint8_t*>(wsceneText.data());
    std::memcpy(outBuf + sizeof(WorldChunkHeader), payloadBytes, payloadSize);

    const uint32_t crc32 = ComputeCRC32(payloadBytes, payloadSize);
    const uint32_t flags = WCHUNK_FLAG_WSCENE_TEXT | WCHUNK_FLAG_CRC32_VALID;
    const uint32_t entityHints = CountEntitySectionHints(wsceneText);

    outBuf[0] = 'W';
    outBuf[1] = 'C';
    outBuf[2] = 'H';
    outBuf[3] = 'K';
    WriteU32LE(outBuf + 4, WCHUNK_VERSION);
    WriteI32LE(outBuf + 8, coord.x);
    WriteI32LE(outBuf + 12, coord.z);
    WriteU32LE(outBuf + 16, flags);
    WriteU32LE(outBuf + 20, static_cast<uint32_t>(sizeof(WorldChunkHeader)));
    WriteU32LE(outBuf + 24, static_cast<uint32_t>(payloadSize));
    WriteU32LE(outBuf + 28, crc32);
    WriteF32LE(outBuf + 32, static_cast<float>(coord.x) * safeCellSize);
    WriteF32LE(outBuf + 36, 0.0f);
    WriteF32LE(outBuf + 40, static_cast<float>(coord.z) * safeCellSize);
    WriteF32LE(outBuf + 44, safeCellSize);
    WriteU32LE(outBuf + 48, entityHints);

    if (outWritten) *outWritten = packedSize;
    return true;
}

bool WorldChunkManager::ParseChunkHeader(const uint8_t* data,
                                         size_t size,
                                         WorldChunkHeader& outHeader) noexcept {
    outHeader = WorldChunkHeader{};
    if (!data || size < sizeof(WorldChunkHeader)) return false;

    if (data[0] != 'W' || data[1] != 'C' || data[2] != 'H' || data[3] != 'K') {
        return false;
    }

    outHeader.magic[0] = data[0];
    outHeader.magic[1] = data[1];
    outHeader.magic[2] = data[2];
    outHeader.magic[3] = data[3];
    outHeader.version = ReadU32LE(data + 4);
    outHeader.cellX = ReadI32LE(data + 8);
    outHeader.cellZ = ReadI32LE(data + 12);
    outHeader.flags = ReadU32LE(data + 16);
    outHeader.payloadOffset = ReadU32LE(data + 20);
    outHeader.payloadSize = ReadU32LE(data + 24);
    outHeader.payloadCrc32 = ReadU32LE(data + 28);
    outHeader.worldOriginX = ReadF32LE(data + 32);
    outHeader.worldOriginY = ReadF32LE(data + 36);
    outHeader.worldOriginZ = ReadF32LE(data + 40);
    outHeader.cellSize = ReadF32LE(data + 44);
    outHeader.entityHintCount = ReadU32LE(data + 48);

    if (outHeader.version != WCHUNK_VERSION) return false;
    if (outHeader.payloadOffset < sizeof(WorldChunkHeader)) return false;
    if ((outHeader.payloadOffset % WCHUNK_ALIGNMENT) != 0u) return false;
    if (outHeader.payloadSize == 0u) return false;
    return true;
}

bool WorldChunkManager::VerifyChunkBuffer(const uint8_t* data,
                                          size_t size,
                                          WorldChunkHeader& outHeader,
                                          std::string_view& outPayloadText) noexcept {
    outPayloadText = std::string_view{};
    if (!ParseChunkHeader(data, size, outHeader)) return false;

    const size_t offset = static_cast<size_t>(outHeader.payloadOffset);
    const size_t payloadSize = static_cast<size_t>(outHeader.payloadSize);
    if (offset > size || payloadSize > (size - offset)) return false;
    if ((outHeader.flags & WCHUNK_FLAG_WSCENE_TEXT) == 0u) return false;

    const uint8_t* payloadPtr = data + offset;
    if ((outHeader.flags & WCHUNK_FLAG_CRC32_VALID) != 0u) {
        if (ComputeCRC32(payloadPtr, payloadSize) != outHeader.payloadCrc32) {
            return false;
        }
    }

    outPayloadText = std::string_view(reinterpret_cast<const char*>(payloadPtr), payloadSize);
    return true;
}

bool WorldChunkManager::SaveChunkToVFS(std::string_view saveRelativePath,
                                       WorldChunkCoord coord,
                                       float cellSize,
                                       std::string_view wsceneText) noexcept {
    if (saveRelativePath.empty() || wsceneText.empty() || wsceneText.size() > 0x7FFFFFFFu) return false;
    const size_t packedSize = ComputePackedSize(wsceneText.size());
    void* mem = MemoryManager::Instance().AllocAligned(WCHUNK_ALIGNMENT,
                                                       packedSize,
                                                       MemoryTag::General,
                                                       "WChunkSave");
    if (!mem) return false;

    size_t written = 0u;
    const bool packed = PackSceneTextToChunkBuffer(coord,
                                                   cellSize,
                                                   wsceneText,
                                                   static_cast<uint8_t*>(mem),
                                                   packedSize,
                                                   &written);
    bool saved = false;
    if (packed && written == packedSize) {
        saved = StorageManager::SaveFileAtomic(saveRelativePath, mem, written);
    }
    MemoryManager::Instance().FreeAligned(mem);
    return saved;
}

void WorldChunkManager::Configure(const WorldChunkConfig& config) noexcept {
    m_config = config;
    if (!std::isfinite(m_config.cellSize) || m_config.cellSize <= 1e-4f) {
        m_config.cellSize = 64.0f;
    }
    m_config.loadRadius = std::clamp(m_config.loadRadius, 0, 8);
    m_config.unloadRadius = std::clamp(m_config.unloadRadius, m_config.loadRadius, 16);
}

int32_t WorldChunkManager::FindSlotIndex(WorldChunkCoord coord) const noexcept {
    for (size_t i = 0u; i < MAX_TRACKED_CHUNKS; ++i) {
        if (m_slots[i].occupied && m_slots[i].coord == coord) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

int32_t WorldChunkManager::FindFreeSlotIndex() const noexcept {
    for (size_t i = 0u; i < MAX_TRACKED_CHUNKS; ++i) {
        if (!m_slots[i].occupied) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool WorldChunkManager::RegisterChunk(WorldChunkCoord coord, std::string_view virtualPath) noexcept {
    if (virtualPath.empty() || virtualPath.size() >= 256u) return false;

    int32_t idx = FindSlotIndex(coord);
    if (idx < 0) {
        idx = FindFreeSlotIndex();
    }
    if (idx < 0) return false;

    ChunkSlot& slot = m_slots[static_cast<size_t>(idx)];
    if (slot.occupied && (slot.state == WorldChunkState::Loaded || slot.state == WorldChunkState::Loading)) {
        return false;
    }
    slot.coord = coord;
    slot.virtualPath.Format("%.*s", static_cast<int>(virtualPath.size()), virtualPath.data());
    slot.occupied = true;
    slot.registered = true;
    slot.state = WorldChunkState::Unloaded;
    return true;
}

void WorldChunkManager::UnloadSlot(ECSWorld& world, ChunkSlot& slot, bool countAsUnload) noexcept {
    if (slot.state == WorldChunkState::Loading && slot.vfsHandle.IsValid()) {
        VirtualFileSystem::Instance().ReleaseRequest(slot.vfsHandle);
    }
    slot.vfsHandle = VFSRequestHandle{};

    const bool wasLoaded = (slot.state == WorldChunkState::Loaded);
    for (size_t i = 0u; i < slot.entityCount; ++i) {
        if (world.IsAlive(slot.entities[i])) {
            world.DestroyEntity(slot.entities[i]);
        }
        slot.entities[i] = Entity::Null;
    }
    slot.entityCount = 0u;
    slot.state = WorldChunkState::Unloaded;

    if (wasLoaded && countAsUnload) {
        ++m_totalUnloads;
    }
    if (!slot.registered) {
        slot.occupied = false;
        slot.virtualPath.Clear();
    }
}

void WorldChunkManager::UnloadAll(ECSWorld& world) noexcept {
    for (auto& slot : m_slots) {
        if (!slot.occupied) continue;
        UnloadSlot(world, slot, false);
    }
}

void WorldChunkManager::ClearRegistry(ECSWorld& world) noexcept {
    UnloadAll(world);
    for (auto& slot : m_slots) {
        slot = ChunkSlot{};
    }
    m_totalMounts = 0u;
    m_totalUnloads = 0u;
    m_totalErrors = 0u;
}

WorldChunkCoord WorldChunkManager::WorldToCell(const Point3D& worldPos) const noexcept {
    const float safeSize = (std::isfinite(m_config.cellSize) && m_config.cellSize > 1e-4f)
                               ? m_config.cellSize
                               : 64.0f;
    return WorldChunkCoord{
        SafeFloorCellCoord(worldPos.x, safeSize),
        SafeFloorCellCoord(worldPos.z, safeSize)
    };
}

void WorldChunkManager::Update(ECSWorld& world, const Point3D& focusWorldPos) noexcept {
    m_focusCell = WorldToCell(focusWorldPos);
    const int32_t unloadRadius = (m_config.unloadRadius < m_config.loadRadius)
                                     ? m_config.loadRadius
                                     : m_config.unloadRadius;

    // 1. Descarga por histeresis espacial sin stalls en Core 1
    for (auto& slot : m_slots) {
        if (!slot.occupied) continue;
        const int64_t dist = ChebyshevCellDistance(slot.coord, m_focusCell);
        if (dist > static_cast<int64_t>(unloadRadius)) {
            if (slot.state == WorldChunkState::Loading) {
                // Evitar bloqueo sincrono (JobSystem::Wait) en Core 1 mientras Core 2 lee de disco:
                // solo descartar el resultado una vez que VFS ya haya terminado o fallado.
                const VFSRequestStatus reqStatus = VirtualFileSystem::Instance().GetRequestStatus(slot.vfsHandle);
                if (reqStatus == VFSRequestStatus::Pending) {
                    continue;
                }
                if (reqStatus == VFSRequestStatus::Completed) {
                    VFSAlignedBuffer discardBuf{};
                    if (VirtualFileSystem::Instance().TakeCompletedBuffer(slot.vfsHandle, discardBuf)) {
                        VirtualFileSystem::FreeAlignedBuffer(discardBuf);
                    }
                } else {
                    VirtualFileSystem::Instance().ReleaseRequest(slot.vfsHandle);
                }
                slot.vfsHandle = VFSRequestHandle{};
                slot.state = WorldChunkState::Unloaded;
                if (!slot.registered) {
                    slot.occupied = false;
                    slot.virtualPath.Clear();
                }
            } else if (slot.state == WorldChunkState::Loaded ||
                       slot.state == WorldChunkState::Failed) {
                UnloadSlot(world, slot, true);
            } else if (!slot.registered) {
                slot.occupied = false;
                slot.virtualPath.Clear();
            }
        }
    }

    // 2. Sondeo de buffers completados en Core 2 y montaje acotado por cuadro
    uint32_t mountsThisFrame = 0u;
    for (auto& slot : m_slots) {
        if (!slot.occupied || slot.state != WorldChunkState::Loading) continue;
        if (mountsThisFrame >= m_config.maxMountsPerFrame) break;
        if (ChebyshevCellDistance(slot.coord, m_focusCell) > static_cast<int64_t>(unloadRadius)) continue;

        const VFSRequestStatus reqStatus = VirtualFileSystem::Instance().GetRequestStatus(slot.vfsHandle);
        if (reqStatus == VFSRequestStatus::Completed) {
            VFSAlignedBuffer alignedBuf{};
            const bool took = VirtualFileSystem::Instance().TakeCompletedBuffer(slot.vfsHandle, alignedBuf);
            slot.vfsHandle = VFSRequestHandle{};

            bool mounted = false;
            if (took && alignedBuf.IsValid()) {
                WorldChunkHeader hdr{};
                std::string_view payloadText{};
                if (VerifyChunkBuffer(static_cast<const uint8_t*>(alignedBuf.data),
                                      alignedBuf.size,
                                      hdr,
                                      payloadText) &&
                    hdr.cellX == slot.coord.x &&
                    hdr.cellZ == slot.coord.z) {
                    SceneLoadResult loadRes{};
                    size_t createdCount = 0u;
                    const bool loadedOk = SceneSerializer::LoadFromText(
                        world,
                        payloadText,
                        &loadRes,
                        slot.entities.data(),
                        MAX_ENTITIES_PER_CHUNK,
                        &createdCount);
                    slot.entityCount = createdCount;
                    const bool withinBudget = !loadRes.entityBudgetExceeded &&
                                              (createdCount <= MAX_ENTITIES_PER_CHUNK) &&
                                              (loadRes.entitiesCreated == createdCount) &&
                                              (hdr.entityHintCount <= MAX_ENTITIES_PER_CHUNK);
                    if (loadedOk && loadRes.success && withinBudget) {
                        slot.state = WorldChunkState::Loaded;
                        ++m_totalMounts;
                        ++mountsThisFrame;
                        mounted = true;
                    } else {
                        for (size_t i = 0u; i < slot.entityCount; ++i) {
                            if (world.IsAlive(slot.entities[i])) {
                                world.DestroyEntity(slot.entities[i]);
                            }
                            slot.entities[i] = Entity::Null;
                        }
                        slot.entityCount = 0u;
                    }
                }
            }
            VirtualFileSystem::FreeAlignedBuffer(alignedBuf);

            if (!mounted) {
                slot.state = WorldChunkState::Failed;
                ++m_totalErrors;
            }
        } else if (reqStatus == VFSRequestStatus::Failed || reqStatus == VFSRequestStatus::Free) {
            VirtualFileSystem::Instance().ReleaseRequest(slot.vfsHandle);
            slot.vfsHandle = VFSRequestHandle{};
            slot.state = WorldChunkState::Failed;
            ++m_totalErrors;
        }
    }

    // 3. Auto-registro opcional de celdas por patron dentro de loadRadius
    if (m_config.autoResolvePattern && !m_config.pathPattern.empty()) {
        for (int32_t dz = -m_config.loadRadius; dz <= m_config.loadRadius; ++dz) {
            for (int32_t dx = -m_config.loadRadius; dx <= m_config.loadRadius; ++dx) {
                const WorldChunkCoord cell{m_focusCell.x + dx, m_focusCell.z + dz};
                if (FindSlotIndex(cell) >= 0) continue;

                const int32_t freeIdx = FindFreeSlotIndex();
                if (freeIdx < 0) break;

                StackString<256> resolved{};
                if (FormatChunkPattern(m_config.pathPattern.string_view(), cell, resolved)) {
                    ChunkSlot& slot = m_slots[static_cast<size_t>(freeIdx)];
                    slot.coord = cell;
                    slot.virtualPath = resolved;
                    slot.state = WorldChunkState::Unloaded;
                    slot.occupied = true;
                    slot.registered = false;
                    slot.vfsHandle = VFSRequestHandle{};
                    slot.entityCount = 0u;
                }
            }
        }
    }

    // 4. Despacho asincrono de nuevas cargas dentro de loadRadius (hasta maxConcurrentLoads)
    uint32_t activeLoading = 0u;
    for (const auto& slot : m_slots) {
        if (slot.occupied && slot.state == WorldChunkState::Loading) {
            ++activeLoading;
        }
    }

    for (auto& slot : m_slots) {
        if (activeLoading >= m_config.maxConcurrentLoads) break;
        if (!slot.occupied || slot.state != WorldChunkState::Unloaded) continue;
        if (ChebyshevCellDistance(slot.coord, m_focusCell) > static_cast<int64_t>(m_config.loadRadius)) {
            continue;
        }

        const VFSRequestHandle handle = VirtualFileSystem::Instance().ReadFileAsync(
            slot.virtualPath.string_view(),
            WCHUNK_ALIGNMENT,
            MemoryTag::General,
            "WChunk");
        if (handle.IsValid()) {
            slot.vfsHandle = handle;
            slot.state = WorldChunkState::Loading;
            ++activeLoading;
        }
    }
}

WorldChunkState WorldChunkManager::GetChunkState(WorldChunkCoord coord) const noexcept {
    const int32_t idx = FindSlotIndex(coord);
    if (idx < 0) return WorldChunkState::Unloaded;
    return m_slots[static_cast<size_t>(idx)].state;
}

WorldChunkStats WorldChunkManager::GetStats() const noexcept {
    WorldChunkStats stats{};
    stats.focusCell = m_focusCell;
    stats.totalMounts = m_totalMounts;
    stats.totalUnloads = m_totalUnloads;
    stats.totalErrors = m_totalErrors;

    for (const auto& slot : m_slots) {
        if (!slot.occupied) continue;
        ++stats.registeredChunkCount;
        switch (slot.state) {
            case WorldChunkState::Loading:
                ++stats.loadingChunkCount;
                break;
            case WorldChunkState::Loaded:
                ++stats.loadedChunkCount;
                stats.loadedEntityCount += static_cast<uint32_t>(slot.entityCount);
                break;
            case WorldChunkState::Failed:
                ++stats.failedChunkCount;
                break;
            case WorldChunkState::Unloaded:
            default:
                break;
        }
    }
    return stats;
}

} // namespace Neleo
