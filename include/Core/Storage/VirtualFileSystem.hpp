#pragma once

/**
 * @file VirtualFileSystem.hpp
 * @ingroup engine_core
 * @brief Sistema de archivos virtual (VFS) con lectura alineada síncrona y asíncrona en Core 2.
 */

#include "Core/MemoryManager.hpp"
#include "Core/StackString.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Estado de una solicitud de lectura VFS asíncrona.
 */
enum class VFSRequestStatus : uint8_t {
    Free = 0,  ///< Ranura libre disponible.
    Pending,   ///< Lectura en curso o encolada en trabajador.
    Completed, ///< Lectura completada con éxito.
    Failed     ///< Error durante la resolución o lectura del archivo.
};

/**
 * @brief Bloque alineado a 256 bytes para carga Zero-Copy en MEM2 o superficies GPU GX2.
 */
struct VFSAlignedBuffer {
    void* data{nullptr};                ///< Puntero al bloque de memoria alineado.
    size_t size{0};                     ///< Tamaño útil de los datos en bytes.
    size_t alignment{256};              ///< Alineación aplicada al bloque en bytes.
    MemoryTag tag{MemoryTag::General};  ///< Categoría de memoria registrada.

    /// @brief Indica si el búfer contiene memoria válida asignada.
    /// @return true si data != nullptr y size > 0.
    [[nodiscard]] bool IsValid() const noexcept { return data != nullptr && size > 0; }
};

/**
 * @brief Handle generacional ligero para solicitudes de E/S asíncrona en Core 2.
 */
struct VFSRequestHandle {
    uint16_t slot{0xFFFFu};   ///< Índice de ranura en el pool de solicitudes.
    uint16_t generation{0};   ///< Contador de generación para evitar colisiones.

    /// @brief Indica si el handle referencia una ranura válida.
    /// @return true si slot != 0xFFFFu.
    [[nodiscard]] bool IsValid() const noexcept { return slot != 0xFFFFu; }
};

/**
 * @brief Virtual File System (VFS) asíncrono Zero-Copy.
 *
 * Unifica los puntos de montaje lógicos del motor:
 * - `"content:/"` -> Assets empaquetados (resueltos vía AssetManager con caché O(1))
 * - `"save:/"`    -> Espacio de guardado persistente (resuelto vía StorageManager)
 *
 * Permite streaming asíncrono en Core 2 (vía JobSystem) directamente hacia memoria
 * alineada a 256 bytes (`MemoryManager::AllocAligned`), evitando copias intermedias
 * y bloqueos del hilo principal (Core 1) a 60 FPS.
 */
class VirtualFileSystem {
public:
    static constexpr size_t MAX_ASYNC_REQUESTS = 16;          ///< Máximo de solicitudes asíncronas simultáneas.
    static constexpr size_t DEFAULT_ALIGNMENT  = 256;         ///< Alineación por defecto en bytes (256 B).
    static constexpr size_t STREAM_CHUNK_SIZE  = 256 * 1024;  ///< Tamaño de ráfaga de lectura en bytes (256 KB).

    /// @brief Obtiene la instancia singleton del sistema de archivos virtual.
    /// @return Referencia a la instancia única de VirtualFileSystem.
    static VirtualFileSystem& Instance() noexcept;

    VirtualFileSystem(const VirtualFileSystem&) = delete;
    VirtualFileSystem& operator=(const VirtualFileSystem&) = delete;
    VirtualFileSystem(VirtualFileSystem&&) = delete;
    VirtualFileSystem& operator=(VirtualFileSystem&&) = delete;

    /// @brief Inicializa el pool de solicitudes asíncronas del VFS.
    void Initialize() noexcept;

    /// @brief Espera o cancela solicitudes pendientes y finaliza el VFS.
    void Shutdown() noexcept;

    /**
     * @brief Resuelve una ruta virtual ("content:/...", "save:/...") hacia un bufer de salida fijo.
     * @param virtualPath Ruta virtual de entrada.
     * @param outPath Búfer de salida para la ruta física resuelta.
     * @param maxLen Tamaño máximo de `outPath` en bytes.
     * @param outFileSize Puntero opcional para recibir el tamaño del archivo si se conoce.
     * @return true si la ruta virtual se resolvió correctamente.
     * @note Para rutas "save:/" opera 100% en pila; para "content:/" delega en AssetManager con proteccion noexcept.
     */
    static bool ResolveVirtualPath(std::string_view virtualPath, char* outPath, size_t maxLen,
                                   int64_t* outFileSize = nullptr) noexcept;

    /**
     * @brief Lectura sincrona Zero-Copy directamente hacia un bufer alineado a 256B.
     * @param virtualPath Ruta virtual del archivo a leer.
     * @param outBuffer Búfer alineado de salida que recibe los datos leídos.
     * @param alignment Alineación requerida en bytes (por defecto DEFAULT_ALIGNMENT).
     * @param tag Etiqueta de memoria para auditoría.
     * @param label Etiqueta descriptiva de la asignación.
     * @return true si el archivo se leyó completamente.
     */
    static bool ReadFileAligned(std::string_view virtualPath, VFSAlignedBuffer& outBuffer,
                                size_t alignment = DEFAULT_ALIGNMENT,
                                MemoryTag tag = MemoryTag::General,
                                const char* label = "VFS_Aligned") noexcept;

    /**
     * @brief Libera de forma simetrica un bufer asignado por VirtualFileSystem.
     * @param buffer Búfer alineado a liberar.
     */
    static void FreeAlignedBuffer(VFSAlignedBuffer& buffer) noexcept;

    /**
     * @brief Despacha una lectura asincrona Zero-Copy en Core 2 mediante JobSystem.
     * @param virtualPath Ruta virtual del archivo a leer.
     * @param alignment Alineación requerida en bytes.
     * @param tag Etiqueta de memoria para auditoría.
     * @param label Etiqueta descriptiva de la asignación.
     * @return Manejador de la solicitud asíncrona (inválido si la cola está llena).
     */
    [[nodiscard]] VFSRequestHandle ReadFileAsync(std::string_view virtualPath,
                                                 size_t alignment = DEFAULT_ALIGNMENT,
                                                 MemoryTag tag = MemoryTag::General,
                                                 const char* label = "VFS_Async") noexcept;

    /**
     * @brief Consulta el estado actual de una solicitud de lectura asíncrona.
     * @param handle Manejador de la solicitud.
     * @return Estado de la solicitud.
     */
    [[nodiscard]] VFSRequestStatus GetRequestStatus(VFSRequestHandle handle) const noexcept;

    /**
     * @brief Transfiere la propiedad del bufer alineado cuando el estado es Completed y libera la ranura.
     * @param handle Manejador de la solicitud completada.
     * @param outBuffer Búfer de salida que recibe la propiedad de los datos.
     * @return true si el búfer fue transferido con éxito.
     */
    bool TakeCompletedBuffer(VFSRequestHandle handle, VFSAlignedBuffer& outBuffer) noexcept;

    /**
     * @brief Cancela o descarta una solicitud completada/fallida liberando su memoria si no fue tomada.
     * @param handle Manejador de la solicitud a liberar.
     */
    void ReleaseRequest(VFSRequestHandle handle) noexcept;

    /**
     * @brief Espera a que finalicen todas las solicitudes en vuelo (ej. al cerrar escena o motor).
     */
    void WaitAll() noexcept;

    /**
     * @brief Retorna el número de solicitudes asíncronas actualmente en vuelo.
     * @return Cantidad de solicitudes activas.
     */
    [[nodiscard]] uint32_t GetActiveRequestCount() const noexcept;

private:
    VirtualFileSystem() noexcept = default;
    ~VirtualFileSystem() noexcept;

    struct alignas(32) AsyncSlot {
        StackString<256> virtualPath{};
        VFSAlignedBuffer buffer{};
        size_t alignment{DEFAULT_ALIGNMENT};
        MemoryTag tag{MemoryTag::General};
        const char* label{"VFS_Async"};
        std::atomic<uint8_t> status{static_cast<uint8_t>(VFSRequestStatus::Free)};
        std::atomic<uint16_t> generation{1};
        std::atomic<uint32_t> jobCounter{0};
    };

    static void AsyncReadJobEntry(void* userData);

    std::array<AsyncSlot, MAX_ASYNC_REQUESTS> m_slots{};
    std::atomic_flag m_allocLock = ATOMIC_FLAG_INIT;
    std::atomic<bool> m_initialized{false};
};

} // namespace Neleo
