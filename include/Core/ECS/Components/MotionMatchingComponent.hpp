#pragma once

/**
 * @file MotionMatchingComponent.hpp
 * @ingroup engine_core
 * @brief Componente y vector de características Zero-Alloc para animación por Motion Matching.
 */

#include "Core/Math/SimdMath.hpp"
#include "Graphics/Animation/AnimationClip.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace Neleo {

/**
 * @brief Vector de características compacto (64 B, alineado a 32 B L1D).
 *
 * Agrupa 16 canales float (4 bloques SimdVec4):
 * - [0..5]   Trayectoria futura XZ a +0.2s, +0.4s, +0.6s
 * - [6..7]   Direccion frontal proyectada XZ
 * - [8..11]  Posicion relativa de pie izquierdo y pie derecho XZ
 * - [12..13] Velocidad de cadera XZ
 * - [14..15] Velocidad vertical de pie izquierdo y pie derecho
 */
struct alignas(32) MotionFeatureVector {
    static constexpr uint32_t CHANNEL_COUNT = 16u; ///< Número total de canales flotantes en el vector.

    static constexpr uint32_t TRAJ0_X = 0u;        ///< Canal X del punto de trayectoria +0.2s.
    static constexpr uint32_t TRAJ0_Z = 1u;        ///< Canal Z del punto de trayectoria +0.2s.
    static constexpr uint32_t TRAJ1_X = 2u;        ///< Canal X del punto de trayectoria +0.4s.
    static constexpr uint32_t TRAJ1_Z = 3u;        ///< Canal Z del punto de trayectoria +0.4s.
    static constexpr uint32_t TRAJ2_X = 4u;        ///< Canal X del punto de trayectoria +0.6s.
    static constexpr uint32_t TRAJ2_Z = 5u;        ///< Canal Z del punto de trayectoria +0.6s.
    static constexpr uint32_t TRAJ_DIR_X = 6u;     ///< Componente X de dirección frontal proyectada.
    static constexpr uint32_t TRAJ_DIR_Z = 7u;     ///< Componente Z de dirección frontal proyectada.
    static constexpr uint32_t LEFT_FOOT_X = 8u;    ///< Posición relativa X del pie izquierdo.
    static constexpr uint32_t LEFT_FOOT_Z = 9u;    ///< Posición relativa Z del pie izquierdo.
    static constexpr uint32_t RIGHT_FOOT_X = 10u;  ///< Posición relativa X del pie derecho.
    static constexpr uint32_t RIGHT_FOOT_Z = 11u;  ///< Posición relativa Z del pie derecho.
    static constexpr uint32_t HIP_VEL_X = 12u;     ///< Velocidad lineal X de cadera.
    static constexpr uint32_t HIP_VEL_Z = 13u;     ///< Velocidad lineal Z de cadera.
    static constexpr uint32_t LEFT_FOOT_VY = 14u;  ///< Velocidad vertical Y del pie izquierdo.
    static constexpr uint32_t RIGHT_FOOT_VY = 15u; ///< Velocidad vertical Y del pie derecho.

    float v[CHANNEL_COUNT]{}; ///< Arreglo contiguo de 16 canales de características.

    /**
     * @brief Crea un vector de pesos uniformes para todos los canales.
     * @param w Peso escalar aplicado a cada canal.
     * @return Vector de características con pesos uniformes.
     */
    [[nodiscard]] static constexpr MotionFeatureVector UniformWeights(float w = 1.0f) noexcept {
        MotionFeatureVector out{};
        for (uint32_t i = 0u; i < CHANNEL_COUNT; ++i) {
            out.v[i] = w;
        }
        return out;
    }

    /**
     * @brief Asigna un punto de trayectoria futura XZ.
     * @param idx Índice del punto [0..2].
     * @param x Coordenada X relativa.
     * @param z Coordenada Z relativa.
     */
    void SetTrajectoryPoint(uint32_t idx, float x, float z) noexcept {
        if (idx >= 3u) return;
        v[idx * 2u + 0u] = x;
        v[idx * 2u + 1u] = z;
    }

    /**
     * @brief Asigna la dirección frontal proyectada en el plano XZ.
     * @param dx Componente X de dirección.
     * @param dz Componente Z de dirección.
     */
    void SetTrajectoryDir(float dx, float dz) noexcept {
        v[TRAJ_DIR_X] = dx;
        v[TRAJ_DIR_Z] = dz;
    }

    /**
     * @brief Asigna las posiciones relativas XZ de ambos pies.
     * @param lx Posición X del pie izquierdo.
     * @param lz Posición Z del pie izquierdo.
     * @param rx Posición X del pie derecho.
     * @param rz Posición Z del pie derecho.
     */
    void SetFeetPosXZ(float lx, float lz, float rx, float rz) noexcept {
        v[LEFT_FOOT_X] = lx;
        v[LEFT_FOOT_Z] = lz;
        v[RIGHT_FOOT_X] = rx;
        v[RIGHT_FOOT_Z] = rz;
    }

    /**
     * @brief Asigna la velocidad lineal XZ de la cadera.
     * @param vx Velocidad en X.
     * @param vz Velocidad en Z.
     */
    void SetHipVelXZ(float vx, float vz) noexcept {
        v[HIP_VEL_X] = vx;
        v[HIP_VEL_Z] = vz;
    }

    /**
     * @brief Asigna las velocidades verticales de ambos pies.
     * @param lvy Velocidad Y del pie izquierdo.
     * @param rvy Velocidad Y del pie derecho.
     */
    void SetFeetVelY(float lvy, float rvy) noexcept {
        v[LEFT_FOOT_VY] = lvy;
        v[RIGHT_FOOT_VY] = rvy;
    }
};

static_assert(sizeof(MotionFeatureVector) == 64, "MotionFeatureVector must be 64 bytes");
static_assert(alignof(MotionFeatureVector) == 32, "MotionFeatureVector must be 32-byte aligned");

/**
 * @brief Referencia ligera a un fotograma indexado dentro de un clip de animacion.
 */
struct MotionPoseRef {
    uint16_t clipIndex{0u}; ///< Índice del clip de animación en la base de datos.
    uint16_t flags{0u};     ///< Banderas auxiliares de pose.
    float sampleTime{0.0f}; ///< Tiempo de muestreo dentro del clip en segundos.
};

/**
 * @brief Base de datos contigua Zero-Alloc para Motion Matching.
 *
 * Almacenamiento SoA acotado (2,048 frames x 64 B ~= 131 KB) residente en cache L2 de Espresso,
 * con pre-normalizacion Z-score y busqueda lineal SIMD mediante SimdVec4::Dot4.
 */
class MotionMatchingDatabase {
public:
    static constexpr uint32_t MAX_CLIPS = 16u;    ///< Número máximo de clips registrables.
    static constexpr uint32_t MAX_FRAMES = 2048u; ///< Número máximo de fotogramas indexables.

    /** @brief Constructor por defecto. */
    MotionMatchingDatabase() noexcept = default;
    /** @brief Destructor por defecto. */
    ~MotionMatchingDatabase() noexcept = default;

    MotionMatchingDatabase(const MotionMatchingDatabase&) = delete;
    MotionMatchingDatabase& operator=(const MotionMatchingDatabase&) = delete;
    MotionMatchingDatabase(MotionMatchingDatabase&&) = delete;
    MotionMatchingDatabase& operator=(MotionMatchingDatabase&&) = delete;

    /** @brief Reinicia la base de datos eliminando todos los clips y fotogramas. */
    void Clear() noexcept {
        m_clipCount = 0u;
        m_frameCount = 0u;
        m_normalized = false;
        for (auto& c : m_clips) c = nullptr;
        m_mean = MotionFeatureVector{};
        m_invStdDev = MotionFeatureVector::UniformWeights(1.0f);
    }

    /**
     * @brief Registra un clip de animación en la base de datos.
     * @param clip Puntero al clip de animación.
     * @return Índice asignado al clip, o 0xFFFF si falló o está llena.
     */
    [[nodiscard]] uint16_t AddClip(const AnimationClip* clip) noexcept {
        if (!clip || m_clipCount >= MAX_CLIPS) return 0xFFFFu;
        const uint16_t idx = static_cast<uint16_t>(m_clipCount++);
        m_clips[idx] = clip;
        return idx;
    }

    /**
     * @brief Añade un fotograma indexado con su vector de características.
     * @param clipIndex Índice del clip previamente registrado.
     * @param sampleTime Tiempo de muestreo en segundos.
     * @param features Vector de características del fotograma.
     * @return true si se añadió correctamente; false si excede capacidad o hay parámetros inválidos.
     */
    [[nodiscard]] bool AddFrame(uint16_t clipIndex,
                                float sampleTime,
                                const MotionFeatureVector& features) noexcept {
        if (clipIndex >= m_clipCount || m_frameCount >= MAX_FRAMES) return false;
        if (!std::isfinite(sampleTime) || sampleTime < 0.0f) return false;

        MotionFeatureVector clean{};
        for (uint32_t c = 0u; c < MotionFeatureVector::CHANNEL_COUNT; ++c) {
            clean.v[c] = std::isfinite(features.v[c]) ? features.v[c] : 0.0f;
        }

        const uint32_t idx = m_frameCount++;
        m_rawFeatures[idx] = clean;
        m_normFeatures[idx] = clean;
        m_poseRefs[idx] = MotionPoseRef{clipIndex, 0u, sampleTime};
        m_normalized = false;
        return true;
    }

    /** @brief Calcula media y desviación estándar por canal y normaliza todos los fotogramas (Z-score). */
    void ComputeNormalizationStats() noexcept {
        if (m_frameCount == 0u) {
            m_mean = MotionFeatureVector{};
            m_invStdDev = MotionFeatureVector::UniformWeights(1.0f);
            m_normalized = false;
            return;
        }

        double sum[MotionFeatureVector::CHANNEL_COUNT]{};
        double sumSq[MotionFeatureVector::CHANNEL_COUNT]{};
        const double invN = 1.0 / static_cast<double>(m_frameCount);

        for (uint32_t i = 0u; i < m_frameCount; ++i) {
            const MotionFeatureVector& fv = m_rawFeatures[i];
            for (uint32_t c = 0u; c < MotionFeatureVector::CHANNEL_COUNT; ++c) {
                const double val = static_cast<double>(fv.v[c]);
                sum[c] += val;
                sumSq[c] += val * val;
            }
        }

        for (uint32_t c = 0u; c < MotionFeatureVector::CHANNEL_COUNT; ++c) {
            const double mean = sum[c] * invN;
            const double var = std::max(0.0, (sumSq[c] * invN) - (mean * mean));
            const double sd = std::sqrt(var);
            m_mean.v[c] = static_cast<float>(mean);
            m_invStdDev.v[c] = (sd >= 1e-3) ? static_cast<float>(1.0 / sd) : 1.0f;
        }

        for (uint32_t i = 0u; i < m_frameCount; ++i) {
            const MotionFeatureVector& src = m_rawFeatures[i];
            MotionFeatureVector& dst = m_normFeatures[i];
            for (uint32_t c = 0u; c < MotionFeatureVector::CHANNEL_COUNT; ++c) {
                dst.v[c] = (src.v[c] - m_mean.v[c]) * m_invStdDev.v[c];
            }
        }

        m_normalized = true;
    }

    /**
     * @brief Evalúa el costo ponderado SIMD entre una consulta y una entrada normalizada.
     * @param entryIdx Índice del fotograma en la base de datos.
     * @param query Vector de consulta sin normalizar.
     * @param weights Pesos por canal.
     * @return Costo cuadrático ponderado, o float::max() si no está normalizada o fuera de rango.
     */
    [[nodiscard]] float EvaluateEntryCost(uint32_t entryIdx,
                                          const MotionFeatureVector& query,
                                          const MotionFeatureVector& weights) const noexcept {
        if (!m_normalized || entryIdx >= m_frameCount) {
            return std::numeric_limits<float>::max();
        }

        alignas(32) float qNorm[MotionFeatureVector::CHANNEL_COUNT]{};
        alignas(32) float wSafe[MotionFeatureVector::CHANNEL_COUNT]{};
        PrepareNormalizedQuery(query, weights, qNorm, wSafe);

        const SimdVec4 q0 = SimdVec4::LoadAligned(&qNorm[0]);
        const SimdVec4 q1 = SimdVec4::LoadAligned(&qNorm[4]);
        const SimdVec4 q2 = SimdVec4::LoadAligned(&qNorm[8]);
        const SimdVec4 q3 = SimdVec4::LoadAligned(&qNorm[12]);

        const SimdVec4 w0 = SimdVec4::LoadAligned(&wSafe[0]);
        const SimdVec4 w1 = SimdVec4::LoadAligned(&wSafe[4]);
        const SimdVec4 w2 = SimdVec4::LoadAligned(&wSafe[8]);
        const SimdVec4 w3 = SimdVec4::LoadAligned(&wSafe[12]);

        return ComputeEntryCostSIMD(m_normFeatures[entryIdx], q0, q1, q2, q3, w0, w1, w2, w3);
    }

    /**
     * @brief Busca linealmente mediante SIMD el fotograma con menor costo respecto a la consulta.
     * @param query Vector de características deseado.
     * @param weights Pesos por canal.
     * @param[out] outPoseRef Referencia al mejor fotograma encontrado.
     * @param[out] outBestIndex Puntero opcional para recibir el índice del mejor fotograma.
     * @param[out] outBestCost Puntero opcional para recibir el costo mínimo encontrado.
     * @return true si la búsqueda fue válida; false si la base de datos está vacía o sin normalizar.
     */
    [[nodiscard]] bool QueryBestMatch(const MotionFeatureVector& query,
                                      const MotionFeatureVector& weights,
                                      MotionPoseRef& outPoseRef,
                                      uint32_t* outBestIndex = nullptr,
                                      float* outBestCost = nullptr) const noexcept {
        if (outBestIndex) *outBestIndex = 0xFFFFFFFFu;
        if (outBestCost) *outBestCost = std::numeric_limits<float>::max();
        if (!m_normalized || m_frameCount == 0u) return false;

        alignas(32) float qNorm[MotionFeatureVector::CHANNEL_COUNT]{};
        alignas(32) float wSafe[MotionFeatureVector::CHANNEL_COUNT]{};
        PrepareNormalizedQuery(query, weights, qNorm, wSafe);

        const SimdVec4 q0 = SimdVec4::LoadAligned(&qNorm[0]);
        const SimdVec4 q1 = SimdVec4::LoadAligned(&qNorm[4]);
        const SimdVec4 q2 = SimdVec4::LoadAligned(&qNorm[8]);
        const SimdVec4 q3 = SimdVec4::LoadAligned(&qNorm[12]);

        const SimdVec4 w0 = SimdVec4::LoadAligned(&wSafe[0]);
        const SimdVec4 w1 = SimdVec4::LoadAligned(&wSafe[4]);
        const SimdVec4 w2 = SimdVec4::LoadAligned(&wSafe[8]);
        const SimdVec4 w3 = SimdVec4::LoadAligned(&wSafe[12]);

        uint32_t bestIdx = 0u;
        float bestCost = std::numeric_limits<float>::max();
        for (uint32_t i = 0u; i < m_frameCount; ++i) {
            const float cost = ComputeEntryCostSIMD(m_normFeatures[i], q0, q1, q2, q3, w0, w1, w2, w3);
            if (cost < bestCost) {
                bestCost = cost;
                bestIdx = i;
            }
        }

        outPoseRef = m_poseRefs[bestIdx];
        if (outBestIndex) *outBestIndex = bestIdx;
        if (outBestCost) *outBestCost = bestCost;
        return true;
    }

    /**
     * @brief Obtiene el puntero al clip de animación por su índice.
     * @param clipIndex Índice del clip.
     * @return Puntero al clip o nullptr si está fuera de rango.
     */
    [[nodiscard]] const AnimationClip* GetClip(uint16_t clipIndex) const noexcept {
        return (clipIndex < m_clipCount) ? m_clips[clipIndex] : nullptr;
    }

    /**
     * @brief Retorna la cantidad de fotogramas indexados.
     * @return Número total de fotogramas en la base de datos.
     */
    [[nodiscard]] uint32_t GetFrameCount() const noexcept { return m_frameCount; }
    /**
     * @brief Retorna la cantidad de clips registrados.
     * @return Número total de clips en la base de datos.
     */
    [[nodiscard]] uint32_t GetClipCount() const noexcept { return m_clipCount; }
    /**
     * @brief Indica si las estadísticas de normalización Z-score están actualizadas.
     * @return true si la base de datos está normalizada.
     */
    [[nodiscard]] bool IsNormalized() const noexcept { return m_normalized; }

private:
    void PrepareNormalizedQuery(const MotionFeatureVector& query,
                                const MotionFeatureVector& weights,
                                float outNorm[MotionFeatureVector::CHANNEL_COUNT],
                                float outWeights[MotionFeatureVector::CHANNEL_COUNT]) const noexcept {
        for (uint32_t c = 0u; c < MotionFeatureVector::CHANNEL_COUNT; ++c) {
            const float qv = std::isfinite(query.v[c]) ? query.v[c] : m_mean.v[c];
            const float wv = (std::isfinite(weights.v[c]) && weights.v[c] > 0.0f) ? weights.v[c] : 0.0f;
            outNorm[c] = (qv - m_mean.v[c]) * m_invStdDev.v[c];
            outWeights[c] = wv;
        }
    }

    [[nodiscard]] static float ComputeEntryCostSIMD(const MotionFeatureVector& entry,
                                                    const SimdVec4& q0,
                                                    const SimdVec4& q1,
                                                    const SimdVec4& q2,
                                                    const SimdVec4& q3,
                                                    const SimdVec4& w0,
                                                    const SimdVec4& w1,
                                                    const SimdVec4& w2,
                                                    const SimdVec4& w3) noexcept {
        const SimdVec4 d0 = q0 - SimdVec4::LoadAligned(&entry.v[0]);
        const SimdVec4 d1 = q1 - SimdVec4::LoadAligned(&entry.v[4]);
        const SimdVec4 d2 = q2 - SimdVec4::LoadAligned(&entry.v[8]);
        const SimdVec4 d3 = q3 - SimdVec4::LoadAligned(&entry.v[12]);

        return SimdVec4::Dot4(d0, d0 * w0) +
               SimdVec4::Dot4(d1, d1 * w1) +
               SimdVec4::Dot4(d2, d2 * w2) +
               SimdVec4::Dot4(d3, d3 * w3);
    }

    alignas(32) std::array<MotionFeatureVector, MAX_FRAMES> m_rawFeatures{};
    alignas(32) std::array<MotionFeatureVector, MAX_FRAMES> m_normFeatures{};
    std::array<MotionPoseRef, MAX_FRAMES> m_poseRefs{};
    std::array<const AnimationClip*, MAX_CLIPS> m_clips{};
    alignas(32) MotionFeatureVector m_mean{};
    alignas(32) MotionFeatureVector m_invStdDev{MotionFeatureVector::UniformWeights(1.0f)};
    uint32_t m_clipCount{0u};
    uint32_t m_frameCount{0u};
    bool m_normalized{false};
};

/**
 * @brief Componente ECS de Motion Matching conectado a AnimatorComponent.
 */
struct MotionMatchingComponent {
    const MotionMatchingDatabase* database{nullptr}; ///< Base de datos de poses y características.
    MotionFeatureVector desiredQuery{};               ///< Vector de consulta deseado en el frame actual.
    MotionFeatureVector featureWeights{MotionFeatureVector::UniformWeights(1.0f)}; ///< Pesos por canal.
    float searchInterval{0.10f};                      ///< Intervalo entre búsquedas en segundos.
    float timeSinceSearch{0.0f};                     ///< Tiempo acumulado desde la última búsqueda.
    float blendDuration{0.18f};                       ///< Duración de transición al cambiar de pose.
    float minCostImprovement{0.05f};                  ///< Mejora mínima de costo requerida para cambiar de clip.
    uint32_t currentEntryIndex{0xFFFFFFFFu};          ///< Índice de la entrada actualmente activa.
    float lastMatchCost{0.0f};                        ///< Costo de la última coincidencia seleccionada.
    bool enabled{false};                              ///< true si Motion Matching está activo.

    /**
     * @brief Configura el componente de Motion Matching con una base de datos y parámetros de búsqueda.
     * @param db Puntero a la base de datos de poses.
     * @param interval Intervalo entre búsquedas en segundos.
     * @param blend Duración de mezcla entre transiciones en segundos.
     * @param improvement Mejora mínima de costo para aceptar un cambio.
     */
    void Configure(const MotionMatchingDatabase* db,
                   float interval = 0.10f,
                   float blend = 0.18f,
                   float improvement = 0.05f) noexcept {
        database = db;
        searchInterval = (std::isfinite(interval) && interval >= 0.0f) ? interval : 0.10f;
        blendDuration = (std::isfinite(blend) && blend >= 0.0f) ? blend : 0.18f;
        minCostImprovement = (std::isfinite(improvement) && improvement >= 0.0f) ? improvement : 0.05f;
        timeSinceSearch = searchInterval;
        currentEntryIndex = 0xFFFFFFFFu;
        lastMatchCost = 0.0f;
        enabled = (db != nullptr);
    }
};

} // namespace Neleo
