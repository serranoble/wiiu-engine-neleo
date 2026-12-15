#pragma once

/**
 * @file MotionMatchingComponent.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de MotionMatchingComponent.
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
 * @brief [GEA 4a Ed. Cap. 13.12] Vector de caracteristicas compacto (64 B, alineado a 32 B L1D).
 *
 * Agrupa 16 canales float (4 bloques SimdVec4):
 * - [0..5]   Trayectoria futura XZ a +0.2s, +0.4s, +0.6s
 * - [6..7]   Direccion frontal proyectada XZ
 * - [8..11]  Posicion relativa de pie izquierdo y pie derecho XZ
 * - [12..13] Velocidad de cadera XZ
 * - [14..15] Velocidad vertical de pie izquierdo y pie derecho
 */
struct alignas(32) MotionFeatureVector {
    static constexpr uint32_t CHANNEL_COUNT = 16u;

    static constexpr uint32_t TRAJ0_X = 0u;
    static constexpr uint32_t TRAJ0_Z = 1u;
    static constexpr uint32_t TRAJ1_X = 2u;
    static constexpr uint32_t TRAJ1_Z = 3u;
    static constexpr uint32_t TRAJ2_X = 4u;
    static constexpr uint32_t TRAJ2_Z = 5u;
    static constexpr uint32_t TRAJ_DIR_X = 6u;
    static constexpr uint32_t TRAJ_DIR_Z = 7u;
    static constexpr uint32_t LEFT_FOOT_X = 8u;
    static constexpr uint32_t LEFT_FOOT_Z = 9u;
    static constexpr uint32_t RIGHT_FOOT_X = 10u;
    static constexpr uint32_t RIGHT_FOOT_Z = 11u;
    static constexpr uint32_t HIP_VEL_X = 12u;
    static constexpr uint32_t HIP_VEL_Z = 13u;
    static constexpr uint32_t LEFT_FOOT_VY = 14u;
    static constexpr uint32_t RIGHT_FOOT_VY = 15u;

    float v[CHANNEL_COUNT]{};

    [[nodiscard]] static constexpr MotionFeatureVector UniformWeights(float w = 1.0f) noexcept {
        MotionFeatureVector out{};
        for (uint32_t i = 0u; i < CHANNEL_COUNT; ++i) {
            out.v[i] = w;
        }
        return out;
    }

    void SetTrajectoryPoint(uint32_t idx, float x, float z) noexcept {
        if (idx >= 3u) return;
        v[idx * 2u + 0u] = x;
        v[idx * 2u + 1u] = z;
    }

    void SetTrajectoryDir(float dx, float dz) noexcept {
        v[TRAJ_DIR_X] = dx;
        v[TRAJ_DIR_Z] = dz;
    }

    void SetFeetPosXZ(float lx, float lz, float rx, float rz) noexcept {
        v[LEFT_FOOT_X] = lx;
        v[LEFT_FOOT_Z] = lz;
        v[RIGHT_FOOT_X] = rx;
        v[RIGHT_FOOT_Z] = rz;
    }

    void SetHipVelXZ(float vx, float vz) noexcept {
        v[HIP_VEL_X] = vx;
        v[HIP_VEL_Z] = vz;
    }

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
    uint16_t clipIndex{0u};
    uint16_t flags{0u};
    float sampleTime{0.0f};
};

/**
 * @brief [GEA 4a Ed. Cap. 13.12] Base de datos contigua Zero-Alloc para Motion Matching.
 *
 * Almacenamiento SoA acotado (2,048 frames x 64 B ~= 131 KB) residente en cache L2 de Espresso,
 * con pre-normalizacion Z-score y busqueda lineal SIMD mediante SimdVec4::Dot4.
 */
class MotionMatchingDatabase {
public:
    static constexpr uint32_t MAX_CLIPS = 16u;
    static constexpr uint32_t MAX_FRAMES = 2048u;

    MotionMatchingDatabase() noexcept = default;
    ~MotionMatchingDatabase() noexcept = default;

    MotionMatchingDatabase(const MotionMatchingDatabase&) = delete;
    MotionMatchingDatabase& operator=(const MotionMatchingDatabase&) = delete;
    MotionMatchingDatabase(MotionMatchingDatabase&&) = delete;
    MotionMatchingDatabase& operator=(MotionMatchingDatabase&&) = delete;

    void Clear() noexcept {
        m_clipCount = 0u;
        m_frameCount = 0u;
        m_normalized = false;
        for (auto& c : m_clips) c = nullptr;
        m_mean = MotionFeatureVector{};
        m_invStdDev = MotionFeatureVector::UniformWeights(1.0f);
    }

    [[nodiscard]] uint16_t AddClip(const AnimationClip* clip) noexcept {
        if (!clip || m_clipCount >= MAX_CLIPS) return 0xFFFFu;
        const uint16_t idx = static_cast<uint16_t>(m_clipCount++);
        m_clips[idx] = clip;
        return idx;
    }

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

    [[nodiscard]] const AnimationClip* GetClip(uint16_t clipIndex) const noexcept {
        return (clipIndex < m_clipCount) ? m_clips[clipIndex] : nullptr;
    }

    [[nodiscard]] uint32_t GetFrameCount() const noexcept { return m_frameCount; }
    [[nodiscard]] uint32_t GetClipCount() const noexcept { return m_clipCount; }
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
 * @brief [GEA 4a Ed. Cap. 13.12] Componente ECS de Motion Matching conectado a AnimatorComponent.
 */
struct MotionMatchingComponent {
    const MotionMatchingDatabase* database{nullptr};
    MotionFeatureVector desiredQuery{};
    MotionFeatureVector featureWeights{MotionFeatureVector::UniformWeights(1.0f)};
    float searchInterval{0.10f};
    float timeSinceSearch{0.0f};
    float blendDuration{0.18f};
    float minCostImprovement{0.05f};
    uint32_t currentEntryIndex{0xFFFFFFFFu};
    float lastMatchCost{0.0f};
    bool enabled{false};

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
