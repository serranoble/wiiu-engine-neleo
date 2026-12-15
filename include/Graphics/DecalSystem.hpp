#pragma once

/**
 * @file DecalSystem.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de DecalSystem.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief [RTR4 Ola 4 - Cap. 20.2] Proyección volumétrica de decal mediante OBB unitario [-0.5, +0.5]^3.
 *        Alineado a 32 bytes (línea de caché L1D PowerPC 750CL) para barrido contiguo Zero-Alloc.
 */
struct alignas(32) ProjectedDecal {
    Matrix4x4 modelMatrix{};
    Matrix4x4 invModelMatrix{};
    float tint[4]{1.0f, 1.0f, 1.0f, 1.0f};
    GX2Texture* texture{nullptr};
    float lifetime{0.0f};
    float maxLifetime{0.0f};     // <= 0.0f significa permanente
    float fadeOutDuration{1.0f};
    bool active{false};
};

/**
 * @brief [RTR4 Ola 4 - Cap. 20.2] Pool fijo Zero-Alloc de Projected Box Decals (capacidad 64 slots).
 *        Precalcula modelMatrix e invModelMatrix al insertar; cuando el pool se llena sobrescribe
 *        el slot más antiguo en anillo determinista.
 */
class DecalSystem {
public:
    static constexpr uint32_t MAX_DECALS = 64u;

    DecalSystem() noexcept = default;

    void Clear() noexcept;

    /**
     * @brief Registra un nuevo decal OBB orientado (rotationEulerRad en XYZ, halfExtents = semilados en metros).
     *        Escala la caja unitaria [-0.5, +0.5]^3 por (2 * halfExtents) para que el espacio local coincida
     *        con [-0.5, +0.5]^3 del shader de proyección.
     */
    bool AddDecal(const Point3D& position,
                  const Point3D& rotationEulerRad,
                  const Point3D& halfExtents,
                  const float tintRGBA[4] = nullptr,
                  GX2Texture* texture = nullptr,
                  float lifetimeSec = 0.0f,
                  float fadeOutSec = 1.0f) noexcept;

    /**
     * @brief Avanza tiempos de vida y desactiva decals expirados (Zero-Alloc).
     */
    void Update(float dt) noexcept;

    [[nodiscard]] uint32_t GetActiveCount() const noexcept { return m_activeCount; }
    [[nodiscard]] const ProjectedDecal& GetDecal(uint32_t index) const noexcept;
    [[nodiscard]] const ProjectedDecal* GetPool() const noexcept { return m_decals; }
    [[nodiscard]] static constexpr uint32_t GetCapacity() noexcept { return MAX_DECALS; }
    [[nodiscard]] float ComputeEffectiveAlpha(uint32_t index) const noexcept;

    /**
     * @brief Inversión 4x4 column-major exacta por cofactores (autocontenida para matrices de decal y ViewProj).
     */
    [[nodiscard]] static bool InvertMatrix4x4(const Matrix4x4& inMat, Matrix4x4& outInv) noexcept;

private:
    ProjectedDecal m_decals[MAX_DECALS]{};
    uint32_t m_activeCount{0u};
    uint32_t m_ringCursor{0u};
};

} // namespace Neleo
