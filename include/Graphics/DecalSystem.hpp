#pragma once

/**
 * @file DecalSystem.hpp
 * @ingroup engine_graphics
 * @brief Sistema de decals volumétricos proyectados (OBB) con pool fijo sin asignaciones.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Proyección volumétrica de decal mediante OBB unitario `[-0.5, +0.5]^3`.
 *        Alineado a 32 bytes (línea de caché L1D PowerPC 750CL) para barrido contiguo sin asignaciones.
 */
struct alignas(32) ProjectedDecal {
    Matrix4x4 modelMatrix{};              ///< Matriz de transformación de caja unitaria a espacio mundo.
    Matrix4x4 invModelMatrix{};           ///< Matriz inversa para proyectar coordenadas de mundo al espacio local del decal.
    float tint[4]{1.0f, 1.0f, 1.0f, 1.0f}; ///< Color y opacidad multiplicativa RGBA.
    GX2Texture* texture{nullptr};         ///< Textura proyectada del decal (puede ser nullptr).
    float lifetime{0.0f};                 ///< Tiempo transcurrido desde la creación en segundos.
    float maxLifetime{0.0f};              ///< Duración máxima en segundos (menor o igual a 0 significa permanente).
    float fadeOutDuration{1.0f};          ///< Duración del desvanecimiento final en segundos.
    bool active{false};                   ///< Indica si el slot del decal está activo.
};

/**
 * @brief Pool fijo sin asignaciones dinámicas de Projected Box Decals (capacidad de 64 slots).
 *        Precalcula `modelMatrix` e `invModelMatrix` al insertar; cuando el pool se llena sobrescribe
 *        el slot más antiguo en anillo determinista.
 */
class DecalSystem {
public:
    static constexpr uint32_t MAX_DECALS = 64u; ///< Capacidad máxima de decals simultáneos en el pool.

    /** @brief Constructor por defecto. */
    DecalSystem() noexcept = default;

    /**
     * @brief Desactiva y limpia todos los decals del pool.
     */
    void Clear() noexcept;

    /**
     * @brief Registra un nuevo decal OBB orientado.
     *
     * Escala la caja unitaria `[-0.5, +0.5]^3` por `2 * halfExtents` para que el espacio local
     * coincida con `[-0.5, +0.5]^3` del shader de proyección.
     * @param position Centro del decal en espacio mundo.
     * @param rotationEulerRad Rotación Euler en radianes (XYZ).
     * @param halfExtents Semilados de la caja orientada en metros.
     * @param tintRGBA Color RGBA opcional de 4 componentes.
     * @param texture Textura GX2 opcional a proyectar.
     * @param lifetimeSec Tiempo de vida en segundos (menor o igual a 0 para permanente).
     * @param fadeOutSec Duración del desvanecimiento final en segundos.
     * @return true si el decal se registró correctamente; false si los parámetros son inválidos.
     */
    bool AddDecal(const Point3D& position,
                  const Point3D& rotationEulerRad,
                  const Point3D& halfExtents,
                  const float tintRGBA[4] = nullptr,
                  GX2Texture* texture = nullptr,
                  float lifetimeSec = 0.0f,
                  float fadeOutSec = 1.0f) noexcept;

    /**
     * @brief Avanza tiempos de vida y desactiva decals expirados sin asignaciones dinámicas.
     * @param dt Tiempo transcurrido desde el último cuadro en segundos.
     */
    void Update(float dt) noexcept;

    /**
     * @brief Obtiene el número de decals activos actualmente en el pool.
     * @return Cantidad de decals activos.
     */
    [[nodiscard]] uint32_t GetActiveCount() const noexcept { return m_activeCount; }

    /**
     * @brief Obtiene una referencia constante al decal en el índice indicado.
     * @param index Índice del slot en el rango [0, MAX_DECALS).
     * @return Referencia constante a ProjectedDecal.
     */
    [[nodiscard]] const ProjectedDecal& GetDecal(uint32_t index) const noexcept;

    /**
     * @brief Obtiene el puntero base al arreglo contiguo de decals.
     * @return Puntero constante al inicio del pool.
     */
    [[nodiscard]] const ProjectedDecal* GetPool() const noexcept { return m_decals; }

    /**
     * @brief Obtiene la capacidad máxima del pool de decals.
     * @return Capacidad total (MAX_DECALS).
     */
    [[nodiscard]] static constexpr uint32_t GetCapacity() noexcept { return MAX_DECALS; }

    /**
     * @brief Calcula la opacidad efectiva de un decal considerando su desvanecimiento.
     * @param index Índice del slot consultado.
     * @return Factor alfa efectivo en el rango [0, 1].
     */
    [[nodiscard]] float ComputeEffectiveAlpha(uint32_t index) const noexcept;

    /**
     * @brief Inversión 4x4 column-major exacta por cofactores para matrices de decal y ViewProj.
     * @param inMat Matriz de entrada 4x4.
     * @param outInv Matriz inversa resultante.
     * @return true si la matriz es invertible; false si el determinante es cercano a cero.
     */
    [[nodiscard]] static bool InvertMatrix4x4(const Matrix4x4& inMat, Matrix4x4& outInv) noexcept;

private:
    ProjectedDecal m_decals[MAX_DECALS]{};
    uint32_t m_activeCount{0u};
    uint32_t m_ringCursor{0u};
};

} // namespace Neleo
