#pragma once

/**
 * @file SplineCurve.hpp
 * @ingroup engine_core
 * @brief Curvas paramétricas 3D (Catmull-Rom, Bézier cúbica, Hermite) con tabla de longitud de arco.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo::Core::Math {

/**
 * @brief Vector 3D autocontenido para curvas paramétricas en engine_core (sin dependencias Graphics/GPU).
 */
struct SplineVec3 {
    float x{0.0f}; ///< Componente X del vector.
    float y{0.0f}; ///< Componente Y del vector.
    float z{0.0f}; ///< Componente Z del vector.

    /// @brief Suma vectorial componente a componente.
    /// @param o Vector derecho de la suma.
    /// @return Vector resultante de la suma.
    constexpr SplineVec3 operator+(const SplineVec3& o) const noexcept { return {x + o.x, y + o.y, z + o.z}; }
    /// @brief Resta vectorial componente a componente.
    /// @param o Vector sustraendo.
    /// @return Vector resultante de la resta.
    constexpr SplineVec3 operator-(const SplineVec3& o) const noexcept { return {x - o.x, y - o.y, z - o.z}; }
    /// @brief Escalamiento por un factor escalar.
    /// @param s Factor escalar multiplicador.
    /// @return Vector escalado.
    constexpr SplineVec3 operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
};

/// @brief Producto escalar (dot product) entre dos vectores 3D.
/// @param a Primer vector.
/// @param b Segundo vector.
/// @return Producto escalar a · b.
[[nodiscard]] inline constexpr float SplineDot(const SplineVec3& a, const SplineVec3& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/// @brief Producto vectorial (cross product) entre dos vectores 3D.
/// @param a Primer vector.
/// @param b Segundo vector.
/// @return Producto cruz a × b.
[[nodiscard]] inline constexpr SplineVec3 SplineCross(const SplineVec3& a, const SplineVec3& b) noexcept {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

/// @brief Longitud al cuadrado de un vector 3D.
/// @param v Vector a medir.
/// @return Norma euclidiana al cuadrado.
[[nodiscard]] inline float SplineLengthSq(const SplineVec3& v) noexcept {
    return SplineDot(v, v);
}

/// @brief Longitud euclidiana de un vector 3D.
/// @param v Vector a medir.
/// @return Norma euclidiana del vector.
[[nodiscard]] inline float SplineLength(const SplineVec3& v) noexcept {
    return std::sqrt(SplineDot(v, v));
}

/**
 * @brief Normaliza un vector 3D o devuelve un vector de respaldo si su longitud es casi nula.
 * @param v Vector a normalizar.
 * @param fallback Vector devuelto si la longitud al cuadrado es <= 1e-10f.
 * @return Vector unitario resultante.
 */
[[nodiscard]] inline SplineVec3 SplineNormalized(const SplineVec3& v,
                                                 const SplineVec3& fallback = {0.0f, 0.0f, 1.0f}) noexcept {
    const float lenSq = SplineLengthSq(v);
    if (lenSq <= 1e-10f) {
        return fallback;
    }
    const float invLen = 1.0f / std::sqrt(lenSq);
    return v * invLen;
}

/**
 * @brief Tipo de spline paramétrica.
 */
enum class SplineType : uint8_t {
    CatmullRom = 0,  ///< Spline Catmull-Rom interpolante.
    CubicBezier = 1  ///< Spline de Bézier cúbica por tramos.
};

/**
 * @brief Curva paramétrica C1/C2 sin asignaciones dinámicas en tiempo de ejecución.
 *
 * Soporta Catmull-Rom y Bézier cúbica por tramos, tabla de longitud de arco
 * para recorrido a velocidad constante y marcos de transporte paralelo (Bishop frames).
 */
class SplineCurve {
public:
    static constexpr uint32_t MAX_CONTROL_POINTS = 32u; ///< Máximo de puntos de control soportados.
    static constexpr uint32_t ARC_TABLE_SAMPLES  = 64u; ///< Muestras de la tabla de longitud de arco.

    /// @brief Construye una curva vacía sin puntos de control.
    SplineCurve() noexcept = default;

    /// @brief Elimina todos los puntos de control y reinicia la tabla de longitud de arco.
    void Clear() noexcept {
        m_pointCount = 0u;
        m_totalLength = 0.0f;
        for (float& l : m_arcLengths) {
            l = 0.0f;
        }
    }

    /**
     * @brief Cambia el tipo de interpolación de la curva y reconstruye la tabla de arco.
     * @param type Tipo de spline a utilizar.
     */
    void SetType(SplineType type) noexcept {
        m_type = type;
        RebuildArcLengthTable();
    }

    /// @brief Devuelve el tipo de spline configurado actualmente.
    /// @return Tipo de curva paramétrica activo.
    [[nodiscard]] SplineType GetType() const noexcept { return m_type; }

    /**
     * @brief Añade un punto de control al final de la curva.
     * @param pt Posición 3D del punto de control.
     * @return true si se añadió; false si se alcanzó MAX_CONTROL_POINTS.
     */
    bool AddControlPoint(const SplineVec3& pt) noexcept {
        if (m_pointCount >= MAX_CONTROL_POINTS) {
            return false;
        }
        m_points[m_pointCount++] = pt;
        RebuildArcLengthTable();
        return true;
    }

    /**
     * @brief Reemplaza todos los puntos de control y el tipo de la curva.
     * @param pts Puntero al arreglo de puntos de control.
     * @param count Cantidad de puntos a copiar (truncada a MAX_CONTROL_POINTS).
     * @param type Tipo de spline.
     * @return true si se cargó al menos un punto válido.
     */
    bool SetControlPoints(const SplineVec3* pts, uint32_t count, SplineType type = SplineType::CatmullRom) noexcept {
        if (!pts || count == 0u) {
            Clear();
            m_type = type;
            return false;
        }
        m_type = type;
        m_pointCount = std::min(count, MAX_CONTROL_POINTS);
        for (uint32_t i = 0u; i < m_pointCount; ++i) {
            m_points[i] = pts[i];
        }
        RebuildArcLengthTable();
        return true;
    }

    /// @brief Devuelve el número actual de puntos de control.
    /// @return Cantidad de puntos de control cargados.
    [[nodiscard]] uint32_t GetControlPointCount() const noexcept { return m_pointCount; }

    /**
     * @brief Obtiene un punto de control por índice (sujetado al rango válido).
     * @param idx Índice del punto de control.
     * @return Referencia constante al punto de control.
     */
    [[nodiscard]] const SplineVec3& GetControlPoint(uint32_t idx) const noexcept {
        return m_points[std::min(idx, (m_pointCount > 0u) ? (m_pointCount - 1u) : 0u)];
    }

    /// @brief Devuelve la longitud total aproximada de la curva.
    /// @return Longitud de arco total en unidades de mundo.
    [[nodiscard]] float GetTotalLength() const noexcept { return m_totalLength; }

    /// @brief Indica si la curva tiene suficientes puntos de control para evaluarse.
    /// @return true si cumple el mínimo de puntos según el tipo de spline.
    [[nodiscard]] bool IsValid() const noexcept {
        return (m_type == SplineType::CubicBezier) ? (m_pointCount >= 4u) : (m_pointCount >= 2u);
    }

    /**
     * @brief Evalúa la posición 3D sobre la curva para el parámetro normalizado t en [0, 1].
     * @param t Parámetro normalizado.
     * @return Posición evaluada en la curva.
     */
    [[nodiscard]] SplineVec3 EvaluatePosition(float t) const noexcept {
        if (m_pointCount == 0u) return {};
        if (m_pointCount == 1u) return m_points[0];

        uint32_t seg = 0u;
        float u = 0.0f;
        if (!ResolveSegment(t, seg, u)) {
            return m_points[0];
        }
        if (m_type == SplineType::CubicBezier) {
            const uint32_t i0 = seg * 3u;
            return EvalCubicBezierPos(m_points[i0], m_points[i0 + 1u], m_points[i0 + 2u], m_points[i0 + 3u], u);
        }

        const SplineVec3 p0 = (seg > 0u) ? m_points[seg - 1u] : (m_points[0] * 2.0f - m_points[1]);
        const SplineVec3 p1 = m_points[seg];
        const SplineVec3 p2 = m_points[seg + 1u];
        const SplineVec3 p3 = (seg + 2u < m_pointCount)
            ? m_points[seg + 2u]
            : (m_points[m_pointCount - 1u] * 2.0f - m_points[m_pointCount - 2u]);
        return EvalCatmullRomPos(p0, p1, p2, p3, u);
    }

    /**
     * @brief Evalúa la tangente unitaria de la curva para el parámetro normalizado t en [0, 1].
     * @param t Parámetro normalizado.
     * @return Vector tangente normalizado.
     */
    [[nodiscard]] SplineVec3 EvaluateTangent(float t) const noexcept {
        if (m_pointCount < 2u) return {0.0f, 0.0f, 1.0f};

        uint32_t seg = 0u;
        float u = 0.0f;
        if (!ResolveSegment(t, seg, u)) {
            return SplineNormalized(m_points[m_pointCount - 1u] - m_points[0]);
        }
        if (m_type == SplineType::CubicBezier) {
            const uint32_t i0 = seg * 3u;
            const SplineVec3 deriv = EvalCubicBezierDeriv(
                m_points[i0], m_points[i0 + 1u], m_points[i0 + 2u], m_points[i0 + 3u], u);
            return SplineNormalized(deriv, SplineNormalized(m_points[i0 + 3u] - m_points[i0]));
        }

        const SplineVec3 p0 = (seg > 0u) ? m_points[seg - 1u] : (m_points[0] * 2.0f - m_points[1]);
        const SplineVec3 p1 = m_points[seg];
        const SplineVec3 p2 = m_points[seg + 1u];
        const SplineVec3 p3 = (seg + 2u < m_pointCount)
            ? m_points[seg + 2u]
            : (m_points[m_pointCount - 1u] * 2.0f - m_points[m_pointCount - 2u]);
        return SplineNormalized(EvalCatmullRomDeriv(p0, p1, p2, p3, u), SplineNormalized(p2 - p1));
    }

    /**
     * @brief Convierte una distancia recorrida a lo largo de la curva en parámetro normalizado t.
     * @param distance Distancia en unidades de mundo en [0, GetTotalLength()].
     * @return Parámetro normalizado t en [0, 1].
     */
    [[nodiscard]] float MapDistanceToParameter(float distance) const noexcept {
        if (m_totalLength <= 1e-6f || !std::isfinite(distance)) {
            return 0.0f;
        }
        const float clampedDist = std::clamp(distance, 0.0f, m_totalLength);
        const auto* beginIt = m_arcLengths;
        const auto* endIt = m_arcLengths + ARC_TABLE_SAMPLES + 1u;
        const auto* upper = std::upper_bound(beginIt, endIt, clampedDist);
        const uint32_t hiIdx = static_cast<uint32_t>(
            std::min<ptrdiff_t>(upper - beginIt, static_cast<ptrdiff_t>(ARC_TABLE_SAMPLES)));
        if (hiIdx == 0u) {
            return 0.0f;
        }
        const uint32_t loIdx = hiIdx - 1u;
        const float segLen = m_arcLengths[hiIdx] - m_arcLengths[loIdx];
        const float frac = (segLen > 1e-6f) ? ((clampedDist - m_arcLengths[loIdx]) / segLen) : 0.0f;
        return (static_cast<float>(loIdx) + frac) / static_cast<float>(ARC_TABLE_SAMPLES);
    }

    /**
     * @brief Evalúa la posición 3D a una distancia recorrida dada (velocidad constante).
     * @param distance Distancia en unidades de mundo.
     * @return Posición 3D sobre la curva.
     */
    [[nodiscard]] SplineVec3 EvaluateByDistance(float distance) const noexcept {
        return EvaluatePosition(MapDistanceToParameter(distance));
    }

    /**
     * @brief Inicializa un marco inicial ortonormal sin degeneración cuando T es paralelo al eje Y.
     * @param tangent Tangente inicial de la curva.
     * @param outNormal Normal inicial calculada.
     * @param outBinormal Binormal inicial calculada.
     */
    static void BuildInitialFrame(const SplineVec3& tangent,
                                  SplineVec3& outNormal,
                                  SplineVec3& outBinormal) noexcept {
        const SplineVec3 T = SplineNormalized(tangent);
        const SplineVec3 upRef = (std::fabs(T.y) < 0.92f) ? SplineVec3{0.0f, 1.0f, 0.0f} : SplineVec3{1.0f, 0.0f, 0.0f};
        outBinormal = SplineNormalized(SplineCross(upRef, T), {1.0f, 0.0f, 0.0f});
        outNormal   = SplineNormalized(SplineCross(T, outBinormal), {0.0f, 1.0f, 0.0f});
    }

    /**
     * @brief Avanza el marco de transporte paralelo (Bishop frame) de prevTangent a currTangent.
     * Minimiza el giro torsional acumulado alrededor de la tangente evitando giros bruscos.
     * @param prevTangent Tangente en el paso anterior.
     * @param currTangent Tangente en el paso actual.
     * @param inoutNormal Normal transportada y reortogonalizada.
     * @param outBinormal Binormal ortogonal resultante.
     */
    static void TransportParallelFrame(const SplineVec3& prevTangent,
                                       const SplineVec3& currTangent,
                                       SplineVec3& inoutNormal,
                                       SplineVec3& outBinormal) noexcept {
        const SplineVec3 T0 = SplineNormalized(prevTangent);
        const SplineVec3 T1 = SplineNormalized(currTangent);
        const SplineVec3 rotAxis = SplineCross(T0, T1);
        const float sinThetaSq = SplineLengthSq(rotAxis);
        SplineVec3 N = inoutNormal;
        if (sinThetaSq > 1e-8f) {
            const float cosTheta = std::clamp(SplineDot(T0, T1), -1.0f, 1.0f);
            const float sinTheta = std::sqrt(sinThetaSq);
            const SplineVec3 K = rotAxis * (1.0f / sinTheta);
            // Fórmula de rotación de Rodrigues: N' = N*cos + (K x N)*sin + K*(K.N)*(1 - cos)
            N = (N * cosTheta) + (SplineCross(K, N) * sinTheta) + (K * (SplineDot(K, N) * (1.0f - cosTheta)));
        }
        // Re-ortogonalizar N contra T1 para suprimir deriva numérica acumulada
        N = N - T1 * SplineDot(N, T1);
        inoutNormal = SplineNormalized(N, inoutNormal);
        outBinormal = SplineNormalized(SplineCross(inoutNormal, T1), {1.0f, 0.0f, 0.0f});
        inoutNormal = SplineNormalized(SplineCross(T1, outBinormal), inoutNormal);
    }

    /// @brief Reconstruye la tabla de muestreo de longitud de arco a partir de los puntos actuales.
    void RebuildArcLengthTable() noexcept {
        m_arcLengths[0] = 0.0f;
        if (!IsValid()) {
            m_totalLength = 0.0f;
            for (uint32_t i = 1u; i <= ARC_TABLE_SAMPLES; ++i) {
                m_arcLengths[i] = 0.0f;
            }
            return;
        }
        SplineVec3 prevPos = EvaluatePosition(0.0f);
        float accum = 0.0f;
        for (uint32_t i = 1u; i <= ARC_TABLE_SAMPLES; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(ARC_TABLE_SAMPLES);
            const SplineVec3 currPos = EvaluatePosition(t);
            accum += SplineLength(currPos - prevPos);
            m_arcLengths[i] = accum;
            prevPos = currPos;
        }
        m_totalLength = accum;
    }

private:
    bool ResolveSegment(float t, uint32_t& outSeg, float& outLocalU) const noexcept {
        if (!IsValid()) {
            return false;
        }
        const float safeT = std::isfinite(t) ? std::clamp(t, 0.0f, 1.0f) : 0.0f;
        const uint32_t segCount = (m_type == SplineType::CubicBezier)
            ? ((m_pointCount - 1u) / 3u)
            : (m_pointCount - 1u);
        if (segCount == 0u) {
            return false;
        }
        const float scaled = safeT * static_cast<float>(segCount);
        outSeg = std::min(static_cast<uint32_t>(scaled), segCount - 1u);
        outLocalU = scaled - static_cast<float>(outSeg);
        return true;
    }

    static SplineVec3 EvalCatmullRomPos(const SplineVec3& p0,
                                        const SplineVec3& p1,
                                        const SplineVec3& p2,
                                        const SplineVec3& p3,
                                        float u) noexcept {
        const float u2 = u * u;
        const float u3 = u2 * u;
        return ((p1 * 2.0f) +
                (p2 - p0) * u +
                ((p0 * 2.0f) - (p1 * 5.0f) + (p2 * 4.0f) - p3) * u2 +
                ((p0 * -1.0f) + (p1 * 3.0f) - (p2 * 3.0f) + p3) * u3) * 0.5f;
    }

    static SplineVec3 EvalCatmullRomDeriv(const SplineVec3& p0,
                                          const SplineVec3& p1,
                                          const SplineVec3& p2,
                                          const SplineVec3& p3,
                                          float u) noexcept {
        const float u2 = u * u;
        return ((p2 - p0) +
                ((p0 * 2.0f) - (p1 * 5.0f) + (p2 * 4.0f) - p3) * (2.0f * u) +
                ((p0 * -1.0f) + (p1 * 3.0f) - (p2 * 3.0f) + p3) * (3.0f * u2)) * 0.5f;
    }

    static SplineVec3 EvalCubicBezierPos(const SplineVec3& p0,
                                         const SplineVec3& p1,
                                         const SplineVec3& p2,
                                         const SplineVec3& p3,
                                         float u) noexcept {
        const float v = 1.0f - u;
        const float v2 = v * v;
        const float u2 = u * u;
        return p0 * (v2 * v) + p1 * (3.0f * v2 * u) + p2 * (3.0f * v * u2) + p3 * (u2 * u);
    }

    static SplineVec3 EvalCubicBezierDeriv(const SplineVec3& p0,
                                           const SplineVec3& p1,
                                           const SplineVec3& p2,
                                           const SplineVec3& p3,
                                           float u) noexcept {
        const float v = 1.0f - u;
        return (p1 - p0) * (3.0f * v * v) +
               (p2 - p1) * (6.0f * v * u) +
               (p3 - p2) * (3.0f * u * u);
    }

    SplineVec3 m_points[MAX_CONTROL_POINTS]{};
    float m_arcLengths[ARC_TABLE_SAMPLES + 1u]{};
    uint32_t m_pointCount{0u};
    SplineType m_type{SplineType::CatmullRom};
    float m_totalLength{0.0f};
};

} // namespace Neleo::Core::Math
