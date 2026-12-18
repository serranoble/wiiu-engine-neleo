#pragma once

/**
 * @file MemoryManager.hpp
 * @ingroup engine_core
 * @brief Gestor de memoria por etiquetas, arenas lineales y seguimiento de presupuesto.
 */

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <utility>
#include <mutex>
#include <vector>
#include <algorithm>
#include "Core/ResourceHandle.hpp"
#include "Core/ArenaVector.hpp"

namespace Neleo {

/**
 * @brief Categorías de memoria para auditoría, rastreo y diagnóstico en silicio Wii U.
 */
enum class MemoryTag : uint8_t {
    General = 0,   ///< Asignaciones generales del motor.
    Scene,         ///< Datos propios de la escena activa.
    ShaderProgram, ///< Memoria de instrucciones de shader alineada a 256 bytes.
    VertexBuffer,  ///< Búferes de vértices (VBOs en MEM1/MEM2).
    IndexBuffer,   ///< Búferes de índices (IBOs).
    Texture,       ///< Texturas y superficies de color.
    SurfaceDepth,  ///< Búfer de profundidad / Z-Buffer en eDRAM.
    ContextState,  ///< Estados de contexto de hardware GX2.
    Audio,         ///< Streaming y decodificación de audio.
    UI,            ///< Primitivas de interfaz de usuario.
    Count          ///< Número total de categorías.
};

/**
 * @brief Obtiene el nombre textual de una categoría de memoria.
 * @param tag Categoría de memoria.
 * @return Cadena constante con el nombre de la categoría.
 */
inline const char* GetMemoryTagName(MemoryTag tag) noexcept {
    switch (tag) {
        case MemoryTag::General:       return "GENERAL";
        case MemoryTag::Scene:         return "ESCENA";
        case MemoryTag::ShaderProgram: return "SHADER_PGM";
        case MemoryTag::VertexBuffer:  return "VBO";
        case MemoryTag::IndexBuffer:   return "IBO";
        case MemoryTag::Texture:       return "TEXTURA";
        case MemoryTag::SurfaceDepth:  return "EDRAM_DEPTH";
        case MemoryTag::ContextState:  return "CONTEXT_STATE";
        case MemoryTag::Audio:         return "AUDIO";
        case MemoryTag::UI:            return "UI_2D";
        default:                       return "DESCONOCIDO";
    }
}

/**
 * @brief Registro individual de una alocación activa en el motor.
 */
struct MemoryRecord {
    void* address{nullptr};            ///< Dirección base del bloque asignado.
    size_t size{0};                    ///< Tamaño en bytes del bloque.
    MemoryTag tag{MemoryTag::General}; ///< Categoría de memoria asociada.
    const char* label{nullptr};        ///< Etiqueta descriptiva opcional.
    bool isAligned{false};             ///< Indica si fue asignado con alineación explícita.
};

/**
 * @brief Arena lineal de cuadro (Transient Linear Frame Scratchpad).
 *
 * Permite realizar microasignaciones temporales de altísima velocidad durante el fotograma
 * activo mediante un puntero bump, garantizando cero llamadas a malloc/free en el hot path.
 * Se limpia automáticamente al inicio de cada fotograma.
 */
class LinearFrameArena {
public:
    using Marker = size_t;                                 ///< Marcador de desplazamiento para rollback parcial.
    static constexpr size_t DEFAULT_CAPACITY = 128 * 1024; ///< Capacidad por defecto en bytes (128 KB).

    /**
     * @brief Construye la arena lineal de cuadro.
     * @param capacity Capacidad total en bytes.
     */
    explicit LinearFrameArena(size_t capacity = DEFAULT_CAPACITY);

    /// @brief Destruye la arena y libera su bloque de respaldo.
    ~LinearFrameArena();

    LinearFrameArena(const LinearFrameArena&) = delete;
    LinearFrameArena& operator=(const LinearFrameArena&) = delete;
    LinearFrameArena(LinearFrameArena&&) = delete;
    LinearFrameArena& operator=(LinearFrameArena&&) = delete;

    /**
     * @brief Asigna un bloque de memoria alineado desde la arena.
     * @param bytes Tamaño solicitado en bytes.
     * @param alignment Alineación requerida en bytes (potencia de 2).
     * @return Puntero al bloque asignado, o nullptr si no hay espacio suficiente.
     */
    void* Alloc(size_t bytes, size_t alignment = 8) noexcept;

    /**
     * @brief Asigna y construye un objeto de tipo T dentro de la arena.
     * @tparam T Tipo del objeto a construir.
     * @tparam Args Tipos de los argumentos del constructor.
     * @param args Argumentos reenviados al constructor de T.
     * @return Puntero al objeto construido, o nullptr si no hay espacio.
     */
    template<typename T, typename... Args>
    T* Create(Args&&... args) {
        void* mem = Alloc(sizeof(T), alignof(T));
        if (!mem) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }

    /**
     * @brief Obtiene el marcador actual de desplazamiento.
     * @return Desplazamiento actual en bytes.
     */
    [[nodiscard]] Marker GetMarker() const noexcept { return m_offset; }

    /**
     * @brief Restaura el puntero de asignación a un marcador previo.
     * @param marker Marcador obtenido previamente con GetMarker().
     */
    void FreeToMarker(Marker marker) noexcept {
        if (marker <= m_offset) {
            m_offset = marker;
        }
    }

    /// @brief Reinicia la arena a cero bytes usados en O(1).
    void Reset() noexcept;

    /// @brief Devuelve los bytes actualmente utilizados.
    /// @return Bytes ocupados.
    [[nodiscard]] size_t GetUsedBytes() const noexcept { return m_offset; }

    /// @brief Devuelve la capacidad total de la arena en bytes.
    /// @return Capacidad total.
    [[nodiscard]] size_t GetCapacity() const noexcept { return m_capacity; }

    /// @brief Devuelve el pico máximo de bytes utilizados.
    /// @return Pico histórico en bytes.
    [[nodiscard]] size_t GetPeakUsedBytes() const noexcept { return m_peakUsed; }

private:
    uint8_t* m_buffer{nullptr};
    size_t m_capacity{0};
    size_t m_offset{0};
    size_t m_peakUsed{0};
};

/**
 * @brief Arena de escena o nivel (Scoped Level Arena).
 *
 * Bloque de memoria continua dedicado a la escena activa (2 MB por defecto).
 * Permite que cualquier recurso, geometría procedimental, búferes de colisión o
 * estructuras de nivel se asignen a máxima velocidad sin fragmentar el heap.
 * Al descargarse la escena, se reinicia en O(1). Soporta marcadores jerárquicos.
 */
class SceneArena {
public:
    using Marker = size_t;                                     ///< Marcador de desplazamiento para rollback jerárquico.
    static constexpr size_t DEFAULT_CAPACITY = 2 * 1024 * 1024; ///< Capacidad por defecto en bytes (2 MB).

    /**
     * @brief Construye la arena de escena.
     * @param capacity Capacidad total en bytes.
     */
    explicit SceneArena(size_t capacity = DEFAULT_CAPACITY);

    /// @brief Destruye la arena de escena y libera su bloque de respaldo.
    ~SceneArena();

    SceneArena(const SceneArena&) = delete;
    SceneArena& operator=(const SceneArena&) = delete;
    SceneArena(SceneArena&&) = delete;
    SceneArena& operator=(SceneArena&&) = delete;

    /**
     * @brief Asigna un bloque de memoria alineado desde la arena de escena.
     * @param bytes Tamaño solicitado en bytes.
     * @param alignment Alineación requerida en bytes (potencia de 2).
     * @return Puntero al bloque asignado, o nullptr si no hay espacio suficiente.
     */
    void* Alloc(size_t bytes, size_t alignment = 32) noexcept;

    /**
     * @brief Asigna y construye un objeto de tipo T dentro de la arena de escena.
     * @tparam T Tipo del objeto a construir.
     * @tparam Args Tipos de los argumentos del constructor.
     * @param args Argumentos reenviados al constructor de T.
     * @return Puntero al objeto construido, o nullptr si no hay espacio.
     */
    template<typename T, typename... Args>
    T* Create(Args&&... args) {
        void* mem = Alloc(sizeof(T), alignof(T));
        if (!mem) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }

    /**
     * @brief Obtiene el marcador actual de desplazamiento.
     * @return Desplazamiento actual en bytes.
     */
    [[nodiscard]] Marker GetMarker() const noexcept { return m_offset; }

    /**
     * @brief Restaura el puntero de asignación a un marcador previo.
     * @param marker Marcador obtenido previamente con GetMarker().
     */
    void FreeToMarker(Marker marker) noexcept {
        if (marker <= m_offset) {
            m_offset = marker;
        }
    }

    /// @brief Reinicia la arena de escena a cero bytes usados en O(1).
    void Reset() noexcept;

    /// @brief Devuelve los bytes actualmente utilizados.
    /// @return Bytes ocupados.
    [[nodiscard]] size_t GetUsedBytes() const noexcept { return m_offset; }

    /// @brief Devuelve la capacidad total de la arena en bytes.
    /// @return Capacidad total.
    [[nodiscard]] size_t GetCapacity() const noexcept { return m_capacity; }

    /// @brief Devuelve el pico máximo de bytes utilizados.
    /// @return Pico histórico en bytes.
    [[nodiscard]] size_t GetPeakUsedBytes() const noexcept { return m_peakUsed; }

private:
    uint8_t* m_buffer{nullptr};
    size_t m_capacity{0};
    size_t m_offset{0};
    size_t m_peakUsed{0};
};

/**
 * @brief Gestor central de memoria, ciclo de vida y erradicación de fugas (MemoryManager).
 * 
 * Implementa:
 * 1. Asignaciones regulares y alineadas (256B para shaders, GX2_CONTEXT_STATE_ALIGNMENT).
 * 2. Supresión absoluta de punteros sueltos (*Anti-Dangling Pointer Guarantee*):
 *    las funciones de liberación aceptan referencias a puntero (`T*& ptr`) y los ponen a `nullptr`.
 * 3. Auditoría en tiempo real de bytes consumidos por categoría, conteo de bloques activos y pico.
 * 4. Verificación determinista de descarga de escena (`AuditSceneTeardown`), asegurando
 *    que al retornar al menú o cambiar de demo no queden fugas de recursos en Cafe OS.
 * 5. Acceso al LinearFrameArena (cuadro) y SceneArena (nivel).
 */
class MemoryManager {
public:
    /**
     * @brief Obtiene la instancia singleton del gestor de memoria.
     * @return Referencia a la instancia única de MemoryManager.
     */
    static MemoryManager& Instance() {
        static MemoryManager instance;
        return instance;
    }

    /**
     * @brief Asigna un bloque de memoria en el heap y lo registra en la auditoría.
     * @param size Tamaño en bytes.
     * @param tag Categoría de memoria.
     * @param label Etiqueta descriptiva opcional.
     * @return Puntero al bloque asignado, o nullptr si falla.
     */
    void* Alloc(size_t size, MemoryTag tag = MemoryTag::General, const char* label = nullptr);

    /**
     * @brief Libera un bloque asignado con Alloc() y anula el puntero por referencia.
     * @param ptr Referencia al puntero a liberar (queda en nullptr).
     */
    void Free(void*& ptr);

    /**
     * @brief Asigna un bloque de memoria con alineación explícita.
     * @param alignment Alineación en bytes (p. ej. 256 para shaders o GX2ContextState).
     * @param size Tamaño en bytes.
     * @param tag Categoría de memoria.
     * @param label Etiqueta descriptiva opcional.
     * @return Puntero alineado, o nullptr si falla.
     */
    void* AllocAligned(size_t alignment, size_t size, MemoryTag tag = MemoryTag::General, const char* label = nullptr);

    /**
     * @brief Libera un bloque asignado con AllocAligned() y anula el puntero por referencia.
     * @param ptr Referencia al puntero alineado a liberar (queda en nullptr).
     */
    void FreeAligned(void*& ptr);

    /**
     * @brief Asigna y construye un objeto tipado en el heap con seguimiento de memoria.
     * @tparam T Tipo del objeto a construir.
     * @tparam Args Tipos de los argumentos del constructor.
     * @param tag Categoría de memoria.
     * @param label Etiqueta descriptiva.
     * @param args Argumentos reenviados al constructor de T.
     * @return Puntero al objeto construido, o nullptr si falla.
     */
    template<typename T, typename... Args>
    T* New(MemoryTag tag, const char* label, Args&&... args) {
        void* mem = Alloc(sizeof(T), tag, label);
        if (!mem) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }

    /**
     * @brief Destruye un objeto tipado, libera su memoria y anula el puntero.
     * @tparam T Tipo del objeto.
     * @param ptr Referencia al puntero del objeto (queda en nullptr).
     */
    template<typename T>
    void Delete(T*& ptr) {
        if (!ptr) return;
        ptr->~T();
        void* raw = static_cast<void*>(ptr);
        Free(raw);
        ptr = nullptr;
    }

    /**
     * @brief Registra un recurso de hardware GX2 para telemetría de memoria.
     * @param handle Puntero o identificador único del recurso.
     * @param bytes Tamaño en bytes del recurso.
     * @param tag Categoría de memoria asociada.
     * @param label Etiqueta descriptiva.
     */
    void RegisterGX2Resource(const void* handle, size_t bytes, MemoryTag tag, const char* label);

    /**
     * @brief Elimina el registro de telemetría de un recurso de hardware GX2.
     * @param handle Puntero o identificador del recurso a desregistrar.
     */
    void UnregisterGX2Resource(const void* handle);

    /// @brief Devuelve el número de asignaciones activas registradas.
    /// @return Conteo de bloques activos.
    [[nodiscard]] size_t GetActiveAllocationCount() const noexcept;

    /// @brief Devuelve el total de bytes asignados actualmente.
    /// @return Bytes activos totales.
    [[nodiscard]] size_t GetTotalAllocatedBytes() const noexcept;

    /// @brief Devuelve el pico máximo histórico de bytes asignados.
    /// @return Pico en bytes.
    [[nodiscard]] size_t GetPeakAllocatedBytes() const noexcept;

    /**
     * @brief Devuelve los bytes asignados actualmente para una categoría específica.
     * @param tag Categoría de memoria a consultar.
     * @return Bytes activos en esa categoría.
     */
    [[nodiscard]] size_t GetAllocatedBytesByTag(MemoryTag tag) const noexcept;

    /**
     * @brief Audita y reporta la liberación de recursos al descargar una escena.
     * @param sceneName Nombre de la escena descargada.
     */
    void AuditSceneTeardown(const char* sceneName);

    /// @brief Verifica al apagar el motor que no existan fugas de memoria activas.
    void AssertNoLeaks() const;

    /**
     * @brief Ejecuta un autodiagnóstico de la arquitectura de memoria.
     * @return true si todas las pruebas de integridad pasan.
     */
    [[nodiscard]] bool VerifyMemoryIntegrity();

    /// @brief Obtiene una referencia a la arena lineal de cuadro.
    /// @return Referencia a LinearFrameArena.
    [[nodiscard]] LinearFrameArena& GetFrameArena() noexcept { return m_frameArena; }

    /// @brief Obtiene una referencia a la arena de escena.
    /// @return Referencia a SceneArena.
    [[nodiscard]] SceneArena& GetSceneArena() noexcept { return m_sceneArena; }

private:
    MemoryManager();
    ~MemoryManager();

    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;
    MemoryManager(MemoryManager&&) = delete;
    MemoryManager& operator=(MemoryManager&&) = delete;

    mutable std::mutex m_mutex;
    std::vector<MemoryRecord> m_records;
    std::atomic<size_t> m_activeAllocationCount{0};
    std::atomic<size_t> m_totalAllocatedBytes{0};
    std::atomic<size_t> m_peakAllocatedBytes{0};
    std::atomic<size_t> m_bytesByTag[static_cast<size_t>(MemoryTag::Count)]{};

    LinearFrameArena m_frameArena;
    SceneArena m_sceneArena;
};

} // namespace Neleo
