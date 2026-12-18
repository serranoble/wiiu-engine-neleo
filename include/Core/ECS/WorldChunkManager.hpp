#pragma once

/**
 * @file WorldChunkManager.hpp
 * @ingroup engine_core
 * @brief Gestor de streaming espacial de celdas `.wchunk` por proximidad para mundos abiertos.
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
    uint8_t magic[4]{'W', 'C', 'H', 'K'}; ///< Firma mágica `"WCHK"`.
    uint32_t version{1u}; ///< Versión del formato `.wchunk`.
    int32_t cellX{0}; ///< Coordenada X de la celda.
    int32_t cellZ{0}; ///< Coordenada Z de la celda.
    uint32_t flags{0u}; ///< Banderas de formato (`WCHUNK_FLAG_*`).
    uint32_t payloadOffset{256u}; ///< Desplazamiento del payload en bytes.
    uint32_t payloadSize{0u}; ///< Tamaño del payload en bytes.
    uint32_t payloadCrc32{0u}; ///< Checksum CRC-32 del payload.
    float worldOriginX{0.0f}; ///< Origen X en espacio de mundo.
    float worldOriginY{0.0f}; ///< Origen Y en espacio de mundo.
    float worldOriginZ{0.0f}; ///< Origen Z en espacio de mundo.
    float cellSize{64.0f}; ///< Tamaño de la celda en metros.
    uint32_t entityHintCount{0u}; ///< Número estimado de entidades en la celda.
    uint8_t reserved[204]{}; ///< Relleno reservado para alinear a 256 bytes.
};

static_assert(sizeof(WorldChunkHeader) == 256, "WorldChunkHeader must be 256 bytes");

/**
 * @brief Coordenada entera (X, Z) de una celda espacial en la grilla del mundo.
 */
struct WorldChunkCoord {
    int32_t x{0}; ///< Índice de celda en el eje X.
    int32_t z{0}; ///< Índice de celda en el eje Z.

    /**
     * @brief Operador de igualdad por defecto.
     * @return true si ambas coordenadas coinciden en X y Z.
     */
    [[nodiscard]] bool operator==(const WorldChunkCoord&) const noexcept = default;
};

/**
 * @brief Ciclo de vida de streaming para una celda de mundo.
 */
enum class WorldChunkState : uint8_t {
    Unloaded = 0, ///< Celda descargada.
    Loading,      ///< Lectura asíncrona VFS en curso.
    Loaded,       ///< Celda montada en el `ECSWorld`.
    Failed        ///< Error de lectura o CRC-32.
};

/**
 * @brief Configuración de radios, presupuesto por cuadro y patrón de rutas para `WorldChunkManager`.
 */
struct WorldChunkConfig {
    float cellSize{64.0f}; ///< Tamaño de cada celda en metros.
    int32_t loadRadius{1}; ///< Radio de carga en celdas alrededor del foco.
    int32_t unloadRadius{2}; ///< Radio de descarga (histéresis >= `loadRadius`).
    uint32_t maxConcurrentLoads{4}; ///< Máximo de lecturas VFS simultáneas.
    uint32_t maxMountsPerFrame{1}; ///< Máximo de celdas montadas por fotograma.
    bool autoResolvePattern{false}; ///< Resuelve rutas automáticamente usando `pathPattern`.
    StackString<128> pathPattern{"content:/chunks/chunk_%d_%d.wchunk"}; ///< Patrón de ruta virtual.
};

/**
 * @brief Telemetría Zero-Alloc del estado actual de streaming de celdas.
 */
struct WorldChunkStats {
    uint32_t registeredChunkCount{0}; ///< Total de celdas registradas.
    uint32_t loadedChunkCount{0}; ///< Celdas actualmente montadas.
    uint32_t loadingChunkCount{0}; ///< Celdas con lectura asíncrona en curso.
    uint32_t failedChunkCount{0}; ///< Celdas en estado de error.
    uint32_t loadedEntityCount{0}; ///< Entidades activas pertenecientes a celdas.
    uint32_t totalMounts{0}; ///< Acumulado de montajes realizados.
    uint32_t totalUnloads{0}; ///< Acumulado de descargas realizadas.
    uint32_t totalErrors{0}; ///< Acumulado de errores detectados.
    WorldChunkCoord focusCell{0, 0}; ///< Celda actual bajo la posición de foco.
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
    static constexpr uint32_t WCHUNK_MAGIC = 0x4B484357u;       ///< Firma mágica "WCHK" en Little-Endian.
    static constexpr uint32_t WCHUNK_VERSION = 1u;              ///< Versión actual del formato binario `.wchunk`.
    static constexpr size_t WCHUNK_ALIGNMENT = 256u;            ///< Alineamiento requerido en bytes para lecturas Zero-Copy.
    static constexpr uint32_t WCHUNK_FLAG_WSCENE_TEXT = 1u << 0; ///< Bandera que indica payload textual `.wscene`.
    static constexpr uint32_t WCHUNK_FLAG_CRC32_VALID = 1u << 1; ///< Bandera que indica checksum CRC-32 válido en cabecera.

    static constexpr size_t MAX_TRACKED_CHUNKS = 32;            ///< Máximo de celdas rastreadas simultáneamente.
    static constexpr size_t MAX_ENTITIES_PER_CHUNK = 64;        ///< Máximo de entidades asociadas por celda.

    /** @brief Constructor por defecto. */
    WorldChunkManager() noexcept = default;
    /// @note El propietario debe invocar ClearRegistry(world) o UnloadAll(world) antes de destruir
    ///       WorldChunkManager para liberar entidades y solicitudes VFS pendientes de forma explicita.
    ~WorldChunkManager() noexcept = default;

    WorldChunkManager(const WorldChunkManager&) = delete;
    WorldChunkManager& operator=(const WorldChunkManager&) = delete;
    WorldChunkManager(WorldChunkManager&&) = delete;
    WorldChunkManager& operator=(WorldChunkManager&&) = delete;

    /**
     * @brief Configura los radios de carga/descarga, presupuestos y patrón de rutas.
     * @param config Configuración de streaming de celdas.
     */
    void Configure(const WorldChunkConfig& config) noexcept;
    /**
     * @brief Registra una celda con su ruta virtual asociada.
     * @param coord Coordenada entera de la celda.
     * @param virtualPath Ruta virtual del archivo `.wchunk`.
     * @return true si se registró correctamente; false si el registro está lleno.
     */
    [[nodiscard]] bool RegisterChunk(WorldChunkCoord coord, std::string_view virtualPath) noexcept;
    /**
     * @brief Descarga todas las celdas y limpia el registro completo.
     * @param world Mundo ECS donde se encuentran las entidades montadas.
     */
    void ClearRegistry(ECSWorld& world) noexcept;

    /**
     * @brief Actualiza el streaming de celdas según la posición de foco en mundo.
     * @param world Mundo ECS donde se montan o desmontan las celdas.
     * @param focusWorldPos Posición actual de foco (cámara o jugador) en espacio de mundo.
     */
    void Update(ECSWorld& world, const Point3D& focusWorldPos) noexcept;
    /**
     * @brief Descarga todas las celdas montadas en `world`.
     * @param world Mundo ECS donde se encuentran las entidades montadas.
     */
    void UnloadAll(ECSWorld& world) noexcept;

    /**
     * @brief Convierte una posición en mundo a coordenada entera de celda.
     * @param worldPos Posición en espacio de mundo.
     * @return Coordenada entera de celda correspondiente.
     */
    [[nodiscard]] WorldChunkCoord WorldToCell(const Point3D& worldPos) const noexcept;
    /**
     * @brief Consulta el estado actual de una celda.
     * @param coord Coordenada de la celda a consultar.
     * @return Estado de streaming de la celda.
     */
    [[nodiscard]] WorldChunkState GetChunkState(WorldChunkCoord coord) const noexcept;
    /**
     * @brief Devuelve la telemetría actual de streaming.
     * @return Estructura WorldChunkStats con los contadores actuales.
     */
    [[nodiscard]] WorldChunkStats GetStats() const noexcept;

    /**
     * @brief Calcula el checksum CRC-32 de un búfer en memoria.
     * @param data Puntero al búfer de datos.
     * @param size Tamaño del búfer en bytes.
     * @return Valor CRC-32 calculado.
     */
    [[nodiscard]] static uint32_t ComputeCRC32(const uint8_t* data, size_t size) noexcept;
    /**
     * @brief Calcula el tamaño total empaquetado (cabecera 256 B + payload).
     * @param payloadSize Tamaño del payload en bytes.
     * @return Tamaño total empaquetado en bytes.
     */
    [[nodiscard]] static size_t ComputePackedSize(size_t payloadSize) noexcept;

    /**
     * @brief Empaqueta texto `.wscene` en un búfer `.wchunk` alineado con CRC-32.
     * @param coord Coordenada de la celda.
     * @param cellSize Tamaño de la celda en metros.
     * @param wsceneText Texto de escena `.wscene` a empaquetar.
     * @param outBuf Búfer de salida pre-alocado.
     * @param outCapacity Capacidad del búfer de salida en bytes.
     * @param outWritten Puntero opcional para recibir la cantidad de bytes escritos.
     * @return true si el empaquetado fue exitoso.
     */
    [[nodiscard]] static bool PackSceneTextToChunkBuffer(WorldChunkCoord coord,
                                                         float cellSize,
                                                         std::string_view wsceneText,
                                                         uint8_t* outBuf,
                                                         size_t outCapacity,
                                                         size_t* outWritten = nullptr) noexcept;

    /**
     * @brief Parsea y valida la cabecera de 256 bytes de un búfer `.wchunk`.
     * @param data Puntero al búfer `.wchunk`.
     * @param size Tamaño del búfer en bytes.
     * @param outHeader Estructura donde se almacena la cabecera validada.
     * @return true si la cabecera es válida.
     */
    [[nodiscard]] static bool ParseChunkHeader(const uint8_t* data,
                                               size_t size,
                                               WorldChunkHeader& outHeader) noexcept;

    /**
     * @brief Verifica la cabecera y el CRC-32 de un búfer `.wchunk` y extrae el payload.
     * @param data Puntero al búfer `.wchunk`.
     * @param size Tamaño del búfer en bytes.
     * @param outHeader Estructura donde se almacena la cabecera validada.
     * @param outPayloadText Vista al texto de escena extraído.
     * @return true si el búfer es íntegro y válido.
     */
    [[nodiscard]] static bool VerifyChunkBuffer(const uint8_t* data,
                                                size_t size,
                                                WorldChunkHeader& outHeader,
                                                std::string_view& outPayloadText) noexcept;

    /**
     * @brief Serializa y guarda una celda `.wchunk` a través del VFS.
     * @param saveRelativePath Ruta relativa de guardado en el VFS.
     * @param coord Coordenada de la celda.
     * @param cellSize Tamaño de la celda en metros.
     * @param wsceneText Texto de escena `.wscene` a serializar.
     * @return true si la celda se guardó correctamente.
     */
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
