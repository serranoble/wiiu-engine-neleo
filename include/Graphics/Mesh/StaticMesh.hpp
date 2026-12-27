#pragma once

/**
 * @file StaticMesh.hpp
 * @ingroup engine_graphics
 * @brief Malla estática 3D cargada desde formato .wmesh o generada en memoria.
 */

#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Graphics/Math3D.hpp"
#include "Core/ECS/Components/MeshComponent.hpp"
#include "Core/ECS/Components/BoundingVolumeComponent.hpp"
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2r/buffer.h>
#include <gx2/enum.h>
#else
/**
 * @brief Representación portable de un búfer de GPU GX2R para compilación en PC/OpenGL.
 */
struct GX2RBuffer {
    uint32_t glBufferId{0u}; ///< Identificador del búfer OpenGL.
    uint32_t elemSize{0u};   ///< Tamaño de cada elemento en bytes.
    uint32_t elemCount{0u};  ///< Número total de elementos en el búfer.
};
#endif

namespace Neleo {

/**
 * @brief Gestor de mallas estáticas en silicio para Nintendo Wii U y OpenGL.
 *
 * Cumple con la arquitectura orientada a datos del motor:
 * 1. Carga O(1) directa de archivos cocinados .wmesh en VRAM sin alocaciones en caliente.
 * 2. Cero byte-swapping en runtime gracias a la serialización PowerPC Big-Endian offline.
 * 3. Alineación nativa a 256 bytes para el VBO en GPU AMD Latte y 32 bytes para el IBO en CPU Espresso.
 * 4. Población instantánea de componentes ECS (MeshComponent y BoundingVolumeComponent).
 * 5. Reutilizable para cualquier juego 3D del motor (arquitectura compartida entre múltiples entidades).
 */
class StaticMesh {
public:
    /// Constructor por defecto.
    StaticMesh() noexcept = default;
    /// Destructor que libera los búferes de hardware si siguen activos.
    ~StaticMesh() { Destroy(); }

    StaticMesh(const StaticMesh&) = delete;
    StaticMesh& operator=(const StaticMesh&) = delete;

    /**
     * @brief Constructor por movimiento.
     * @param other Malla origen cuyos recursos se transfieren.
     */
    StaticMesh(StaticMesh&& other) noexcept;

    /**
     * @brief Operador de asignación por movimiento.
     * @param other Malla origen cuyos recursos se transfieren.
     * @return Referencia a esta instancia.
     */
    StaticMesh& operator=(StaticMesh&& other) noexcept;

    /**
     * @brief Carga una malla cocinada desde un archivo .wmesh en el sistema de archivos de Wii U.
     * @param filepath Ruta al archivo .wmesh (e.g. "models/pillar.wmesh").
     * @return true si la carga y subida a VRAM fue exitosa.
     */
    bool LoadFromFile(std::string_view filepath);

    /**
     * @brief Carga una malla cocinada directamente desde un búfer en memoria.
     * @param data Puntero al inicio del binario .wmesh.
     * @param size Tamaño en bytes del búfer.
     * @return true si la cabecera es válida y los búferes de hardware se crearon con éxito.
     */
    bool LoadFromMemory(const uint8_t* data, size_t size);

    /**
     * @brief Genera y sube a GPU una malla a partir de vértices e índices en memoria.
     * @param vertices Vector de vértices de entrada.
     * @param indices Vector de índices de entrada.
     * @return true si la malla se creó y subió a GPU correctamente.
     */
    bool CreateFromVertices(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices);

    /**
     * @brief Actualiza una malla dinámica reutilizando los búferes GPU existentes cuando su capacidad alcanza.
     * @param vertices Vector de vértices de entrada.
     * @param indices Vector de índices de entrada.
     * @return true si los datos se actualizaron correctamente.
     * @note En hardware GX2, evite sobrescribir en el mismo frame un búfer aún en vuelo (use doble búfer).
     */
    bool UpdateDynamicVertices(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices);

    /** @brief Capacidad actual reservada del VBO en bytes. @return Capacidad en bytes. */
    [[nodiscard]] uint32_t GetVBOCapacityBytes() const noexcept { return m_vboCapacityBytes; }
    /** @brief Capacidad actual reservada del IBO en bytes. @return Capacidad en bytes. */
    [[nodiscard]] uint32_t GetIBOCapacityBytes() const noexcept { return m_iboCapacityBytes; }

    /**
     * @brief Libera los búferes de hardware en VRAM y reinicializa el estado.
     */
    void Destroy() noexcept;

    /**
     * @brief Llena un MeshComponent de ECS con los punteros a los búferes de hardware y recuentos.
     * @param outMesh Componente de malla destino a poblar.
     */
    void PopulateMeshComponent(MeshComponent& outMesh) const noexcept;

    /**
     * @brief Llena un BoundingVolumeComponent de ECS con la esfera envolvente precalculada en el cooker.
     * @param outBounds Componente de volumen envolvente destino a poblar.
     */
    void PopulateBoundingComponent(BoundingVolumeComponent& outBounds) const noexcept;

    /** @brief Indica si la malla está cargada y lista para renderizar. @return true si está cargada. */
    [[nodiscard]] bool IsLoaded() const noexcept { return m_loaded; }
    /** @brief Devuelve la cabecera binaria de la malla. @return Referencia constante a MeshHeader. */
    [[nodiscard]] const MeshHeader& GetHeader() const noexcept { return m_header; }
    /** @brief Devuelve el número de vértices de la malla. @return Cantidad de vértices. */
    [[nodiscard]] uint32_t GetVertexCount() const noexcept { return m_header.vertexCount; }
    /** @brief Devuelve el número de índices de la malla. @return Cantidad de índices. */
    [[nodiscard]] uint32_t GetIndexCount() const noexcept { return m_header.indexCount; }
    /** @brief Devuelve el centro de la esfera envolvente en espacio local. @return Punto 3D del centro. */
    [[nodiscard]] Point3D GetBoundingCenter() const noexcept {
        return Point3D{m_header.boundingSphere[0], m_header.boundingSphere[1], m_header.boundingSphere[2]};
    }
    /** @brief Devuelve el radio de la esfera envolvente en espacio local. @return Radio en unidades de mundo. */
    [[nodiscard]] float GetBoundingRadius() const noexcept {
        return m_header.boundingSphere[3];
    }

    /** @brief Devuelve el búfer de vértices (VBO). @return Puntero mutable a GX2RBuffer. */
    [[nodiscard]] GX2RBuffer* GetVBO() noexcept { return &m_vbo; }
    /** @brief Devuelve el búfer de índices (IBO). @return Puntero mutable a GX2RBuffer. */
    [[nodiscard]] GX2RBuffer* GetIBO() noexcept { return &m_ibo; }
    /** @brief Devuelve el búfer de vértices (VBO) de solo lectura. @return Puntero constante a GX2RBuffer. */
    [[nodiscard]] const GX2RBuffer* GetVBO() const noexcept { return &m_vbo; }
    /** @brief Devuelve el búfer de índices (IBO) de solo lectura. @return Puntero constante a GX2RBuffer. */
    [[nodiscard]] const GX2RBuffer* GetIBO() const noexcept { return &m_ibo; }

    /**
     * @brief Adjunta un stream secundario UV2 opcional (8 B/vértice) para Baked Lightmaps.
     * @param uv2Pairs Puntero al arreglo de pares (u, v).
     * @param vertexCount Número de vértices (debe coincidir con la malla base).
     * @return true si se subió el stream UV2 correctamente.
     */
    bool SetLightmapUV2(const float* uv2Pairs, uint32_t vertexCount);
    /** @brief Indica si la malla posee un stream secundario UV2. @return true si tiene UV2. */
    [[nodiscard]] bool HasLightmapUV2() const noexcept { return m_hasUv2; }
    /** @brief Devuelve el VBO secundario de coordenadas UV2. @return Puntero a GX2RBuffer o nullptr. */
    [[nodiscard]] GX2RBuffer* GetUV2VBO() noexcept { return m_hasUv2 ? &m_uv2Vbo : nullptr; }
    /** @brief Devuelve el VBO secundario de coordenadas UV2 de solo lectura. @return Puntero constante a GX2RBuffer o nullptr. */
    [[nodiscard]] const GX2RBuffer* GetUV2VBO() const noexcept { return m_hasUv2 ? &m_uv2Vbo : nullptr; }

    /**
     * @brief Serializa vértices e índices en binario .wmesh v2 compacto (24 B/vértice, Big-Endian).
     * @param vertices Vector de vértices de entrada.
     * @param indices Vector de índices de entrada.
     * @param outBytes Búfer de salida con los bytes serializados.
     * @return true si la serialización tuvo éxito.
     */
    [[nodiscard]] static bool SerializeCompactV2(const std::vector<MeshVertex>& vertices,
                                                 const std::vector<uint32_t>& indices,
                                                 std::vector<uint8_t>& outBytes);

    /**
     * @brief Suite de autodiagnóstico en tiempo de arranque para validar la integridad del subsistema de mallas.
     * @return true si todas las comprobaciones de integridad pasan.
     */
    [[nodiscard]] static bool VerifyMeshIntegrity();

private:
    bool UploadToGPU(const uint8_t* vboData, uint32_t vboSize,
                     const uint8_t* iboData, uint32_t iboSize);
    void DestroyUV2() noexcept;

    MeshHeader m_header{};
    bool m_loaded{false};
    bool m_hasUv2{false};
    uint32_t m_vboCapacityBytes{0u};
    uint32_t m_iboCapacityBytes{0u};

    GX2RBuffer m_vbo{};
    GX2RBuffer m_ibo{};
    GX2RBuffer m_uv2Vbo{};
};

} // namespace Neleo
