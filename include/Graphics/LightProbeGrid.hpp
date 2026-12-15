#pragma once

/**
 * @file LightProbeGrid.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de LightProbeGrid.
 */

#include "Core/Math/PRNG.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief [OPT-482 / Fase 6 GEA 4a Ed.] Bloque uniforme compacto SH L2 (Sloan, 2002)
 *        alineado a 256 bytes para constante KC2 en AMD Latte GX2 y UBO std140 en OpenGL 3.3 Core.
 *
 * Los primeros 7 vec4 (shAr..shC, 28 floats) se envian directamente a los shaders PBR
 * opacos; los 9 vec4 restantes almacenan metadatos espaciales de grilla y relleno de 256 B.
 */
struct alignas(256) SHProbeUniformBlock {
    float shAr[4]{};        // k1*c3, k1*c1, k1*c2, k0*c0 - k2b*c6 (Canal Rojo)
    float shAg[4]{};        // Canal Verde
    float shAb[4]{};        // Canal Azul
    float shBr[4]{};        // k2a*c4, k2a*c5, 3*k2b*c6, k2a*c7 (Canal Rojo)
    float shBg[4]{};        // Canal Verde
    float shBb[4]{};        // Canal Azul
    float shC[4]{};         // rgb = k2c*c8 (x^2 - y^2), w = blendWeight [0..1] (0 = desactivado)
    float gridMin[4]{};     // xyz = boundsMin, w = reserved
    float gridInvSize[4]{}; // xyz = 1 / boundsSize, w = reserved
    float gridMeta[4]{};    // xyz = dimX, dimY, dimZ; w = activeProbeCount
    float reserved[24]{};   // Completa exactamente 64 floats (256 bytes)
};

static_assert(sizeof(SHProbeUniformBlock) == 256u,
              "SHProbeUniformBlock debe medir exactamente 256 bytes para Latte GX2 / GL3.3");
static_assert(alignof(SHProbeUniformBlock) == 256u,
              "SHProbeUniformBlock debe alinearse a 256 bytes para registros constantes GX2");

/**
 * @brief Sonda de irradiancia difusa mediante Armonicos Esfericos reales de orden L2 (9 bandas x RGB).
 *
 * Representa irradiancia difusa convolucionada por coseno normalizada:
 * si la radiancia entrante es uniforme L=1 en toda la esfera, EvaluateIrradiance(N) == 1.
 */
struct SHProbeL2 {
    static constexpr uint32_t NUM_COEFFS = 9u;

    float coeffs[NUM_COEFFS][3]{};
    uint32_t sampleCount{0u};

    void Clear() noexcept;

    /**
     * @brief Proyecta una muestra direccional de radiancia en los 9 armonicos esfericos reales.
     * @param dir Vector direccion unitario saliente desde la sonda hacia el entorno.
     * @param radiance Radiancia RGB lineal incidente desde `dir`.
     * @param weight Peso de cuadratura (p.ej. 4*PI / N para integracion Monte Carlo uniforme).
     */
    void AccumulateRadianceSample(const Point3D& dir, const Point3D& radiance, float weight = 1.0f) noexcept;

    /**
     * @brief Evalua la irradiancia RGB difusa en la direccion normal N (suma analitica 9 bandas).
     */
    [[nodiscard]] Point3D EvaluateIrradiance(const Point3D& normal) const noexcept;

    /**
     * @brief Empaqueta los 9 coeficientes SH L2 al formato polinomial de Sloan (7 vec4s).
     */
    void PackToUniformBlock(SHProbeUniformBlock& outBlock, float blendWeight = 1.0f) const noexcept;

    /**
     * @brief Evalua el bloque compacto SHProbeUniformBlock en CPU (paridad exacta con el shader GPU).
     */
    [[nodiscard]] static Point3D EvaluatePackedBlock(const SHProbeUniformBlock& block,
                                                     const Point3D& normal) noexcept;
};

/**
 * @brief [OPT-482 / Fase 6 GEA 4a Ed.] Grilla 3D Zero-Alloc de Light Probes SH L2
 *        con muestreo estocastico progresivo en CPU (1 sonda/frame via BVH + PCG32) e interpolacion trilineal.
 */
class LightProbeGrid {
public:
    static constexpr uint32_t MAX_PROBES = 64u;
    static constexpr uint32_t MAX_RAYS_PER_STEP = 128u;
    static constexpr uint32_t SERIAL_MAGIC = 0x4C504731u; // "LPG1"
    static constexpr uint32_t SERIAL_VERSION = 1u;

    LightProbeGrid() noexcept = default;

    /**
     * @brief Configura el volumen AABB y dimensiones de la grilla (dimX * dimY * dimZ <= 64).
     */
    bool Configure(const Point3D& boundsMin,
                   const Point3D& boundsMax,
                   uint32_t dimX,
                   uint32_t dimY,
                   uint32_t dimZ) noexcept;

    void ClearProbes() noexcept;

    [[nodiscard]] bool IsConfigured() const noexcept { return m_probeCount > 0u; }
    [[nodiscard]] uint32_t GetProbeCount() const noexcept { return m_probeCount; }
    [[nodiscard]] uint32_t GetDimX() const noexcept { return m_dimX; }
    [[nodiscard]] uint32_t GetDimY() const noexcept { return m_dimY; }
    [[nodiscard]] uint32_t GetDimZ() const noexcept { return m_dimZ; }
    [[nodiscard]] const Point3D& GetBoundsMin() const noexcept { return m_boundsMin; }
    [[nodiscard]] const Point3D& GetBoundsMax() const noexcept { return m_boundsMax; }
    [[nodiscard]] uint32_t GetNextBakeProbeIndex() const noexcept { return m_nextBakeProbe; }

    [[nodiscard]] Point3D GetProbeWorldPosition(uint32_t probeIndex) const noexcept;
    [[nodiscard]] const SHProbeL2* GetProbe(uint32_t probeIndex) const noexcept;
    void SetProbe(uint32_t probeIndex, const SHProbeL2& probe) noexcept;

    /**
     * @brief Interpola trilinealmente la grilla SH L2 en `worldPos` (clamped a los limites).
     */
    [[nodiscard]] bool SampleTrilinear(const Point3D& worldPos, SHProbeL2& outProbe) const noexcept;

    /**
     * @brief Interpola trilinealmente en `worldPos` y empaqueta directamente en UBO de 256 B.
     */
    [[nodiscard]] bool SampleTrilinearBlock(const Point3D& worldPos,
                                            SHProbeUniformBlock& outBlock,
                                            float blendWeight = 1.0f) const noexcept;

    /**
     * @brief Hornea progresivamente 1 sonda por llamada (round-robin) usando rayos esfericos
     *        uniformes PCG32 contra un StacklessBVHBuilder::BuildResult en memoria sin heap allocs.
     * @return Indice de la sonda actualizada en este paso (o 0 si no esta configurada).
     */
    uint32_t StepStochasticBake(const StacklessBVHBuilder::BuildResult& bvh,
                                const Point3D& skyColor,
                                const Point3D& groundColor,
                                const Point3D& sunDir,
                                const Point3D& sunColor,
                                PRNG& rng,
                                uint32_t raysPerProbe = 32u) noexcept;

    /**
     * @brief Serializa la grilla cocinada en formato compacto Little-Endian (para .wscene / .wchunk).
     */
    [[nodiscard]] bool SerializeToBuffer(uint8_t* dst, size_t dstBytes, size_t& outWritten) const noexcept;

    /**
     * @brief Restaura una grilla desde un buffer binario Little-Endian generado por SerializeToBuffer.
     */
    [[nodiscard]] bool DeserializeFromBuffer(const uint8_t* src, size_t srcBytes) noexcept;

private:
    [[nodiscard]] uint32_t ProbeIndex(uint32_t x, uint32_t y, uint32_t z) const noexcept {
        return (z * m_dimY + y) * m_dimX + x;
    }

    std::array<SHProbeL2, MAX_PROBES> m_probes{};
    Point3D m_boundsMin{0.0f, 0.0f, 0.0f};
    Point3D m_boundsMax{1.0f, 1.0f, 1.0f};
    uint32_t m_dimX{0u};
    uint32_t m_dimY{0u};
    uint32_t m_dimZ{0u};
    uint32_t m_probeCount{0u};
    uint32_t m_nextBakeProbe{0u};
};

} // namespace Neleo
