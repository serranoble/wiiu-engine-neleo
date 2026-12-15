#pragma once

/**
 * @file WorldChunkManager.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de WorldChunkManager.
 */

#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Entity.hpp"
#include "Core/StackString.hpp"
#include "Core/Storage/VirtualFileSystem.hpp"
#include "Graphics/Math3D.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 17.3–17.4] Cabecera binaria de celda `.wchunk` alineada a 256 bytes.
 *
 * Todos los campos multi-byte se serializan en disco en formato Little-Endian explicito para
 * portabilidad bit a bit entre Nintendo Wii U (PowerPC Big-Endian) y PC Windows x64.
 */
struct alignas(16) WorldChunkHeader {
    uint8_t magic[4]{'W', 'C', 'H', 'K'};
    uint32_t version{1u};
    int32_t cellX{0};
    int32_t cellZ{0};
    uint32_t flags{0u};
    uint32_t payloadOffset{256u};
    uint32_t payloadSize{0u};
    uint32_t payloadCrc32{0u};
    float worldOriginX{0.0f};
    float worldOriginY{0.0f};
    float worldOriginZ{0.0f};
    float cellSize{64.0f};
    uint32_t entityHintCount{0u};
    uint8_t reserved[204]{};
};

static_assert(sizeof(WorldChunkHeader) == 256, "WorldChunkHeader must be 256 bytes");

/**
 * @brief Coordenada entera (X, Z) de una celda espacial en la grilla del mundo.
 */
struct WorldChunkCoord {
    int32_t x{0};
    int32_t z{0};

    [[nodiscard]] bool operator==(const WorldChunkCoord&) const noexcept = default;
};

/**
 * @brief Ciclo de vida de streaming para una celda de mundo.
 */
enum class WorldChunkState : uint8_t {
    Unloaded = 0,
    Loading,
    Loaded,
    Failed
};

/**
 * @brief Configuracion de radios, presupuesto por cuadro y patron de rutas para WorldChunkManager.
 */
struct WorldChunkConfig {
    float cellSize{64.0f};
    int32_t loadRadius{1};
    int32_t unloadRadius{2};
    uint32_t maxConcurrentLoads{4};
    uint32_t maxMountsPerFrame{1};
    bool autoResolvePattern{false};
    StackString<128> pathPattern{"content:/chunks/chunk_%d_%d.wchunk"};
};

/**
 * @brief Telemetria Zero-Alloc del estado actual de streaming de celdas.
 */
struct WorldChunkStats {
    uint32_t registeredChunkCount{0};
    uint32_t loadedChunkCount{0};
    uint32_t loadingChunkCount{0};
    uint32_t failedChunkCount{0};
    uint32_t loadedEntityCount{0};
    uint32_t totalMounts{0};
    uint32_t totalUnloads{0};
    uint32_t totalErrors{0};
    WorldChunkCoord focusCell{0, 0};
};

/**
 * @brief [GEA 4a Ed. Cap. 17.3–17.4] Gestor de Streaming de Celdas de Mundo (World Chunks).
 *
 * Opera 100% Zero-Alloc en el bucle caliente de 60 FPS:
 * - Pool fijo de MAX_TRACKED_CHUNKS celdas y hasta MAX_ENTITIES_PER_CHUNK entidades por celda.
 * - Lectura asincrona Zero-Copy en Core 2 alineada a 256 B via VirtualFileSystem (DCFlushRange en Wii U).
 * - Histeresis espacial (unloadRadius >= loadRadius) para evitar thrashing en bordes de celda.
 * - Presupuesto de montaje por cuadro (maxMountsPerFrame) y validacion de integridad CRC-32.
 */
class WorldChunkManager {
public:
    static constexpr uint32_t WCHUNK_MAGIC = 0x4B484357u; // "WCHK" en Little-Endian
    static constexpr uint32_t WCHUNK_VERSION = 1u;
    static constexpr size_t WCHUNK_ALIGNMENT = 256u;
    static constexpr uint32_t WCHUNK_FLAG_WSCENE_TEXT = 1u << 0;
    static constexpr uint32_t WCHUNK_FLAG_CRC32_VALID = 1u << 1;

    static constexpr size_t MAX_TRACKED_CHUNKS = 32;
    static constexpr size_t MAX_ENTITIES_PER_CHUNK = 64;

    WorldChunkManager() noexcept = default;
    /// @note El propietario debe invocar ClearRegistry(world) o UnloadAll(world) antes de destruir
    ///       WorldChunkManager para liberar entidades y solicitudes VFS pendientes de forma explicita.
    ~WorldChunkManager() noexcept = default;

    WorldChunkManager(const WorldChunkManager&) = delete;
    WorldChunkManager& operator=(const WorldChunkManager&) = delete;
    WorldChunkManager(WorldChunkManager&&) = delete;
    WorldChunkManager& operator=(WorldChunkManager&&) = delete;

    void Configure(const WorldChunkConfig& config) noexcept;
    [[nodiscard]] bool RegisterChunk(WorldChunkCoord coord, std::string_view virtualPath) noexcept;
    void ClearRegistry(ECSWorld& world) noexcept;

    void Update(ECSWorld& world, const Point3D& focusWorldPos) noexcept;
    void UnloadAll(ECSWorld& world) noexcept;

    [[nodiscard]] WorldChunkCoord WorldToCell(const Point3D& worldPos) const noexcept;
    [[nodiscard]] WorldChunkState GetChunkState(WorldChunkCoord coord) const noexcept;
    [[nodiscard]] WorldChunkStats GetStats() const noexcept;

    [[nodiscard]] static uint32_t ComputeCRC32(const uint8_t* data, size_t size) noexcept;
    [[nodiscard]] static size_t ComputePackedSize(size_t payloadSize) noexcept;

    [[nodiscard]] static bool PackSceneTextToChunkBuffer(WorldChunkCoord coord,
                                                         float cellSize,
                                                         std::string_view wsceneText,
                                                         uint8_t* outBuf,
                                                         size_t outCapacity,
                                                         size_t* outWritten = nullptr) noexcept;

    [[nodiscard]] static bool ParseChunkHeader(const uint8_t* data,
                                               size_t size,
                                               WorldChunkHeader& outHeader) noexcept;

    [[nodiscard]] static bool VerifyChunkBuffer(const uint8_t* data,
                                                size_t size,
                                                WorldChunkHeader& outHeader,
                                                std::string_view& outPayloadText) noexcept;

    [[nodiscard]] static bool SaveChunkToVFS(std::string_view saveRelativePath,
                                             WorldChunkCoord coord,
                                             float cellSize,
                                             std::string_view wsceneText) noexcept;

private:
    struct ChunkSlot {
        WorldChunkCoord coord{0, 0};
        StackString<256> virtualPath{};
        WorldChunkState state{WorldChunkState::Unloaded};
        bool occupied{false};
        bool registered{false};
        VFSRequestHandle vfsHandle{};
        std::array<Entity, MAX_ENTITIES_PER_CHUNK> entities{};
        size_t entityCount{0};
    };

    [[nodiscard]] int32_t FindSlotIndex(WorldChunkCoord coord) const noexcept;
    [[nodiscard]] int32_t FindFreeSlotIndex() const noexcept;
    void UnloadSlot(ECSWorld& world, ChunkSlot& slot, bool countAsUnload) noexcept;

    WorldChunkConfig m_config{};
    std::array<ChunkSlot, MAX_TRACKED_CHUNKS> m_slots{};
    WorldChunkCoord m_focusCell{0, 0};
    uint32_t m_totalMounts{0};
    uint32_t m_totalUnloads{0};
    uint32_t m_totalErrors{0};
};

} // namespace Neleo
