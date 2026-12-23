#pragma once

/**
 * @file LowPolyMeshBuilder.hpp
 * @ingroup engine_graphics
 * @brief Constructor procedural de mallas low-poly facetadas estilizadas AAA con normales planas y AO horneado.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/MeshBinaryFormat.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include <cstdint>
#include <vector>

namespace Neleo::Graphics {

/**
 * @brief Acumulador de geometría low-poly facetada en tiempo de carga (CPU) para construir `StaticMesh`.
 *
 * Permite componer vehículos esculpidos, arquitectura de biomas, follaje estilizado, nubes facetadas,
 * ruedas cilíndricas y extrusiones continuas sobre spline con normales planas exactas y colores de vértice.
 */
class LowPolyMeshBuilder {
public:
    /** @brief Constructor por defecto. */
    LowPolyMeshBuilder() noexcept = default;

    /**
     * @brief Reserva capacidad anticipada para evitar reasignaciones durante la construcción.
     * @param vertexCount Número estimado de vértices.
     * @param indexCount Número estimado de índices.
     */
    void Reserve(size_t vertexCount, size_t indexCount);

    /** @brief Limpia toda la geometría acumulada y reinicia la transformación local. */
    void Clear() noexcept;

    /**
     * @brief Establece una matriz de transformación local aplicada a las primitivas subsecuentes.
     * @param transform Matriz 4x4 local.
     */
    void SetTransform(const Matrix4x4& transform) noexcept;

    /** @brief Reinicia la transformación local a la matriz identidad. */
    void ResetTransform() noexcept;

    /**
     * @brief Agrega un triángulo con normal plana calculada automáticamente.
     * @param p0 Primer vértice.
     * @param p1 Segundo vértice.
     * @param p2 Tercer vértice.
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param a Componente alfa [0..1].
     */
    void AppendTriangle(const Point3D& p0, const Point3D& p1, const Point3D& p2,
                        float r, float g, float b, float a = 1.0f);

    /**
     * @brief Agrega un cuadrilátero dividido en dos triángulos facetados.
     * @param p0 Vértice inferior izquierdo.
     * @param p1 Vértice inferior derecho.
     * @param p2 Vértice superior derecho.
     * @param p3 Vértice superior izquierdo.
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param a Componente alfa [0..1].
     */
    void AppendQuad(const Point3D& p0, const Point3D& p1, const Point3D& p2, const Point3D& p3,
                    float r, float g, float b, float a = 1.0f);

    /**
     * @brief Agrega una caja alineada a los ejes locales.
     * @param center Centro de la caja.
     * @param halfExtents Semiejes (ancho/2, alto/2, largo/2).
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param a Componente alfa [0..1].
     */
    void AppendBox(const Point3D& center, const Point3D& halfExtents,
                   float r, float g, float b, float a = 1.0f);

    /**
     * @brief Agrega una caja transformada por una matriz adicional local.
     * @param localTransform Transformación adicional de la caja.
     * @param halfExtents Semiejes (x, y, z).
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param a Componente alfa [0..1].
     */
    void AppendOrientedBox(const Matrix4x4& localTransform, const Point3D& halfExtents,
                           float r, float g, float b, float a = 1.0f);

    /**
     * @brief Agrega un prisma trapezoidal (ideal para carrocerías, cabinas, techos y pilares).
     * @param baseCenter Centro de la base inferior.
     * @param topCenter Centro de la cara superior.
     * @param baseHalfX Semiancho X de la base.
     * @param baseHalfZ Semilargo Z de la base.
     * @param topHalfX Semiancho X de la parte superior.
     * @param topHalfZ Semilargo Z de la parte superior.
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param a Componente alfa [0..1].
     */
    void AppendTaperedBox(const Point3D& baseCenter, const Point3D& topCenter,
                          float baseHalfX, float baseHalfZ,
                          float topHalfX, float topHalfZ,
                          float r, float g, float b, float a = 1.0f);

    /**
     * @brief Agrega un cilindro facetado entre dos puntos extremos.
     * @param baseCenter Centro de la base inferior.
     * @param topCenter Centro de la base superior.
     * @param radius Radio del cilindro.
     * @param segments Número de lados radiales (>= 3).
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param capBottom true para cerrar la base inferior.
     * @param capTop true para cerrar la base superior.
     */
    void AppendCylinder(const Point3D& baseCenter, const Point3D& topCenter,
                        float radius, uint32_t segments,
                        float r, float g, float b,
                        bool capBottom = true, bool capTop = true);

    /**
     * @brief Agrega un tronco de cono o pirámide radial (pinos, silos, troncos, faros).
     * @param baseCenter Centro de la base inferior.
     * @param topCenter Centro de la cara superior.
     * @param bottomRadius Radio inferior.
     * @param topRadius Radio superior (0 para cono en punta).
     * @param segments Número de lados radiales (>= 3).
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     * @param capBottom true para cerrar la base inferior.
     * @param capTop true para cerrar la cara superior si topRadius > 0.
     */
    void AppendConeFrustum(const Point3D& baseCenter, const Point3D& topCenter,
                           float bottomRadius, float topRadius, uint32_t segments,
                           float r, float g, float b,
                           bool capBottom = true, bool capTop = true);

    /**
     * @brief Agrega una rueda cilíndrica esculpida con neumático, flancos biselados y llanta de aleación.
     * @param center Centro de la rueda en espacio local (eje de giro en X).
     * @param radius Radio total del neumático en metros.
     * @param width Ancho del neumático en metros.
     * @param segments Segmentos radiales (>= 8).
     * @param tireR Rojo del neumático.
     * @param tireG Verde del neumático.
     * @param tireB Azul del neumático.
     * @param rimR Rojo de la llanta metálica.
     * @param rimG Verde de la llanta metálica.
     * @param rimB Azul de la llanta metálica.
     */
    void AppendWheel(const Point3D& center, float radius, float width, uint32_t segments,
                     float tireR, float tireG, float tireB,
                     float rimR, float rimG, float rimB);

    /**
     * @brief Agrega una icosaedro/esfera low-poly facetada con perturbación determinista opcional.
     * @param center Centro de la esfera.
     * @param radius Radio base.
     * @param scaleX Factor de escala X.
     * @param scaleY Factor de escala Y.
     * @param scaleZ Factor de escala Z.
     * @param jitterAmplitude Amplitud de variación orgánica por vértice [0..0.4].
     * @param seed Semilla determinista para la perturbación.
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     */
    void AppendIcosphere(const Point3D& center, float radius,
                         float scaleX, float scaleY, float scaleZ,
                         float jitterAmplitude, uint32_t seed,
                         float r, float g, float b);

    /**
     * @brief Extruye un perfil 2D (en plano lateral X/Y local) a lo largo de una curva spline 3D.
     * @param pathPoints Puntos guía 3D de la trayectoria.
     * @param pointCount Cantidad de puntos guía (>= 2).
     * @param profileX Coordenadas X (lateral respecto al camino) del perfil.
     * @param profileY Coordenadas Y (vertical) del perfil.
     * @param profileCount Cantidad de vértices en el perfil (>= 2).
     * @param closedProfile true si el último punto del perfil se conecta con el primero.
     * @param r Componente rojo [0..1].
     * @param g Componente verde [0..1].
     * @param b Componente azul [0..1].
     */
    void AppendSplineExtrusion(const Point3D* pathPoints, uint32_t pointCount,
                               const float* profileX, const float* profileY, uint32_t profileCount,
                               bool closedProfile,
                               float r, float g, float b);

    /**
     * @brief Hornea oclusión ambiental vertical en los colores de vértice cerca del suelo.
     * @param minY Cota Y de mayor sombra.
     * @param maxY Cota Y sin atenuación.
     * @param minFactor Multiplicador mínimo en `minY` [0..1].
     */
    void BakeGroundAO(float minY, float maxY, float minFactor = 0.55f) noexcept;

    /**
     * @brief Sube la geometría acumulada a un `StaticMesh` de GPU.
     * @param outMesh Malla destino.
     * @return true si la creación de la malla en GPU fue exitosa.
     */
    [[nodiscard]] bool BuildStaticMesh(StaticMesh& outMesh) const;

    /** @brief Obtiene el número de vértices acumulados. @return Cantidad de vértices. */
    [[nodiscard]] size_t GetVertexCount() const noexcept { return m_vertices.size(); }
    /** @brief Obtiene el número de índices acumulados. @return Cantidad de índices. */
    [[nodiscard]] size_t GetIndexCount() const noexcept { return m_indices.size(); }
    /** @brief Acceso de solo lectura a los vértices acumulados. @return Vector constante de MeshVertex. */
    [[nodiscard]] const std::vector<MeshVertex>& GetVertices() const noexcept { return m_vertices; }
    /** @brief Acceso de solo lectura a los índices acumulados. @return Vector constante de uint32_t. */
    [[nodiscard]] const std::vector<uint32_t>& GetIndices() const noexcept { return m_indices; }

private:
    Point3D TransformPoint(const Point3D& p) const noexcept;
    static Point3D TransformPointBy(const Matrix4x4& m, const Point3D& p) noexcept;
    static float HashFloat(uint32_t x) noexcept;

    std::vector<MeshVertex> m_vertices{};
    std::vector<uint32_t> m_indices{};
    Matrix4x4 m_transform{Matrix4x4::Identity()};
    bool m_hasTransform{false};
};

} // namespace Neleo::Graphics
