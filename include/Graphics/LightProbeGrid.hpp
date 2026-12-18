#pragma once

/**
 * @file LightProbeGrid.hpp
 * @ingroup engine_graphics
 * @brief Grilla de sondas de iluminación difusa con Armónicos Esféricos (SH L2).
 */

#include "Core/Math/PRNG.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief Bloque uniforme compacto SH L2 (Sloan, 2002)
 *        alineado a 256 bytes para constante KC2 en AMD Latte GX2 y UBO std140 en OpenGL 3.3 Core.
 *
 * Los primeros 7 vec4 (`shAr..shC`, 28 floats) se envían directamente a los shaders PBR
 * opacos; los 9 vec4 restantes almacenan metadatos espaciales de grilla y relleno de 256 B.
 */
struct alignas(256) SHProbeUniformBlock {
    float shAr[4]{};        ///< Coeficientes SH lineales/constantes del canal rojo.
    float shAg[4]{};        ///< Coeficientes SH lineales/constantes del canal verde.
    float shAb[4]{};        ///< Coeficientes SH lineales/constantes del canal azul.
    float shBr[4]{};        ///< Coeficientes SH cuadráticos del canal rojo.
    float shBg[4]{};        ///< Coeficientes SH cuadráticos del canal verde.
    float shBb[4]{};        ///< Coeficientes SH cuadráticos del canal azul.
    float shC[4]{};         ///< Término cuadrático final RGB y peso de mezcla en W (`[0..1]`, 0 = desactivado).
    float gridMin[4]{};     ///< Coordenadas mínimas de la grilla en XYZ.
    float gridInvSize[4]{}; ///< Inverso del tamaño de la grilla en XYZ.
    float gridMeta[4]{};    ///< Dimensiones de la grilla (dimX, dimY, dimZ) y cantidad de sondas activas en W.
    float reserved[24]{};   ///< Relleno hasta completar exactamente 64 floats (256 bytes).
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
    static constexpr uint32_t NUM_COEFFS = 9u; ///< Número de bandas armónicas esféricas por canal RGB.

    float coeffs[NUM_COEFFS][3]{}; ///< Coeficientes SH L2 para los canales RGB.
    uint32_t sampleCount{0u};      ///< Cantidad de muestras acumuladas en la sonda.

    /** @brief Reinicia a cero los coeficientes y el contador de muestras. */
    void Clear() noexcept;

    /**
     * @brief Proyecta una muestra direccional de radiancia en los 9 armonicos esfericos reales.
     * @param dir Vector direccion unitario saliente desde la sonda hacia el entorno.
     * @param radiance Radiancia RGB lineal incidente desde `dir`.
     * @param weight Peso de cuadratura (p.ej. 4*PI / N para integracion Monte Carlo uniforme).
     */
    void AccumulateRadianceSample(const Point3D& dir, const Point3D& radiance, float weight = 1.0f) noexcept;

    /**
     * @brief Evalúa la irradiancia RGB difusa en la dirección normal N (suma analítica de 9 bandas).
     * @param normal Vector normal unitario de la superficie.
     * @return Irradiancia RGB lineal evaluada.
     */
    [[nodiscard]] Point3D EvaluateIrradiance(const Point3D& normal) const noexcept;

    /**
     * @brief Empaqueta los 9 coeficientes SH L2 al formato polinomial de Sloan (7 vec4s).
     * @param outBlock Bloque uniforme de salida de 256 bytes.
     * @param blendWeight Peso de mezcla en el rango [0, 1].
     */
    void PackToUniformBlock(SHProbeUniformBlock& outBlock, float blendWeight = 1.0f) const noexcept;

    /**
     * @brief Evalúa el bloque compacto `SHProbeUniformBlock` en CPU con paridad exacta respecto al shader GPU.
     * @param block Bloque uniforme empaquetado.
     * @param normal Vector normal unitario de la superficie.
     * @return Irradiancia RGB lineal evaluada.
     */
    [[nodiscard]] static Point3D EvaluatePackedBlock(const SHProbeUniformBlock& block,
                                                     const Point3D& normal) noexcept;
};

/**
 * @brief Grilla 3D sin asignaciones dinámicas de Light Probes SH L2
 *        con muestreo estocástico progresivo en CPU e interpolación trilineal.
 */
class LightProbeGrid {
public:
    static constexpr uint32_t MAX_PROBES = 64u;         ///< Capacidad máxima de sondas en la grilla.
    static constexpr uint32_t MAX_RAYS_PER_STEP = 128u; ///< Máximo de rayos por paso de horneado estocástico.
    static constexpr uint32_t SERIAL_MAGIC = 0x4C504731u; ///< Firma mágica binaria `"LPG1"`.
    static constexpr uint32_t SERIAL_VERSION = 1u;      ///< Versión del formato de serialización binaria.

    /** @brief Constructor por defecto. */
    LightProbeGrid() noexcept = default;

    /**
     * @brief Configura el volumen AABB y dimensiones de la grilla (`dimX * dimY * dimZ <= 64`).
     * @param boundsMin Esquina mínima del volumen en espacio mundo.
     * @param boundsMax Esquina máxima del volumen en espacio mundo.
     * @param dimX Número de sondas en el eje X.
     * @param dimY Número de sondas en el eje Y.
     * @param dimZ Número de sondas en el eje Z.
     * @return true si la configuración es válida; false en caso contrario.
     */
    bool Configure(const Point3D& boundsMin,
                   const Point3D& boundsMax,
                   uint32_t dimX,
                   uint32_t dimY,
                   uint32_t dimZ) noexcept;

    /** @brief Limpia los datos de todas las sondas manteniendo la geometría de la grilla. */
    void ClearProbes() noexcept;

    /** @brief Indica si la grilla ha sido configurada. @return true si tiene sondas activas. */
    [[nodiscard]] bool IsConfigured() const noexcept { return m_probeCount > 0u; }
    /** @brief Obtiene el número total de sondas configuradas. @return Cantidad de sondas. */
    [[nodiscard]] uint32_t GetProbeCount() const noexcept { return m_probeCount; }
    /** @brief Obtiene la dimensión en el eje X. @return Número de sondas en X. */
    [[nodiscard]] uint32_t GetDimX() const noexcept { return m_dimX; }
    /** @brief Obtiene la dimensión en el eje Y. @return Número de sondas en Y. */
    [[nodiscard]] uint32_t GetDimY() const noexcept { return m_dimY; }
    /** @brief Obtiene la dimensión en el eje Z. @return Número de sondas en Z. */
    [[nodiscard]] uint32_t GetDimZ() const noexcept { return m_dimZ; }
    /** @brief Obtiene la esquina mínima del volumen de la grilla. @return Referencia constante a Point3D. */
    [[nodiscard]] const Point3D& GetBoundsMin() const noexcept { return m_boundsMin; }
    /** @brief Obtiene la esquina máxima del volumen de la grilla. @return Referencia constante a Point3D. */
    [[nodiscard]] const Point3D& GetBoundsMax() const noexcept { return m_boundsMax; }
    /** @brief Obtiene el índice de la siguiente sonda a hornear en round-robin. @return Índice de sonda. */
    [[nodiscard]] uint32_t GetNextBakeProbeIndex() const noexcept { return m_nextBakeProbe; }

    /**
     * @brief Calcula la posición en espacio mundo de una sonda por su índice lineal.
     * @param probeIndex Índice lineal de la sonda.
     * @return Posición 3D de la sonda.
     */
    [[nodiscard]] Point3D GetProbeWorldPosition(uint32_t probeIndex) const noexcept;

    /**
     * @brief Obtiene un puntero constante a la sonda en el índice indicado.
     * @param probeIndex Índice lineal de la sonda.
     * @return Puntero a SHProbeL2 o nullptr si está fuera de rango.
     */
    [[nodiscard]] const SHProbeL2* GetProbe(uint32_t probeIndex) const noexcept;

    /**
     * @brief Asigna manualmente los datos de una sonda en el índice indicado.
     * @param probeIndex Índice lineal de la sonda.
     * @param probe Datos de la sonda SH L2 a copiar.
     */
    void SetProbe(uint32_t probeIndex, const SHProbeL2& probe) noexcept;

    /**
     * @brief Interpola trilinealmente la grilla SH L2 en `worldPos` (clamped a los limites).
     * @param worldPos Posicion en espacio mundo donde muestrear la grilla.
     * @param outProbe Sonda SH L2 resultante de la interpolacion trilineal.
     * @return `true` si la grilla esta configurada y el muestreo fue valido.
     */
    [[nodiscard]] bool SampleTrilinear(const Point3D& worldPos, SHProbeL2& outProbe) const noexcept;

    /**
     * @brief Interpola trilinealmente en `worldPos` y empaqueta directamente en UBO de 256 B.
     * @param worldPos Posicion en espacio mundo donde muestrear la grilla.
     * @param outBlock Bloque uniforme de 256 bytes listo para GPU.
     * @param blendWeight Peso de mezcla aplicado al bloque resultante.
     * @return `true` si la grilla esta configurada y el empaquetado fue valido.
     */
    [[nodiscard]] bool SampleTrilinearBlock(const Point3D& worldPos,
                                            SHProbeUniformBlock& outBlock,
                                            float blendWeight = 1.0f) const noexcept;

    /**
     * @brief Hornea progresivamente 1 sonda por llamada (round-robin) usando rayos esfericos
     *        uniformes PCG32 contra un StacklessBVHBuilder::BuildResult en memoria sin heap allocs.
     * @param bvh Estructura BVH de la escena contra la cual trazar los rayos.
     * @param skyColor Color de radiancia del cielo para rayos sin interseccion superior.
     * @param groundColor Color de radiancia del suelo para rayos sin interseccion inferior.
     * @param sunDir Direccion normalizada hacia el sol.
     * @param sunColor Color e intensidad de la luz solar directa.
     * @param rng Generador pseudoaleatorio PCG32 para muestreo esferico.
     * @param raysPerProbe Cantidad de rayos esfericos a trazar para la sonda actual.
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
     * @param dst Buffer de destino donde escribir los bytes serializados.
     * @param dstBytes Capacidad total en bytes del buffer `dst`.
     * @param outWritten Cantidad de bytes escritos efectivamente en `dst`.
     * @return `true` si la serializacion se completo dentro de `dstBytes`.
     */
    [[nodiscard]] bool SerializeToBuffer(uint8_t* dst, size_t dstBytes, size_t& outWritten) const noexcept;

    /**
     * @brief Restaura una grilla desde un buffer binario Little-Endian generado por SerializeToBuffer.
     * @param src Buffer de origen con los datos serializados.
     * @param srcBytes Tamano en bytes del buffer `src`.
     * @return `true` si la cabecera y los datos son validos y se restauraron correctamente.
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
