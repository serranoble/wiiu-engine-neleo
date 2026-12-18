#pragma once

/**
 * @file AnimationClip.hpp
 * @ingroup engine_graphics
 * @brief Clips de animación esquelética, poses aditivas y compresión Smallest-Three.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Animation/Skeleton.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Neleo {

constexpr uint32_t MAX_KEYFRAMES_PER_TRACK = 64; ///< Máximo de fotogramas clave por pista de articulación.

/**
 * @brief Fotograma clave para una articulación específica.
 */
struct JointKeyframe {
    float time{0.0f};                              ///< Marca de tiempo del fotograma clave en segundos.
    Point3D translation{0.0f, 0.0f, 0.0f};         ///< Traslación local.
    Quaternion rotation{Quaternion::Identity()};   ///< Rotación local en cuaternión.
    Point3D scale{1.0f, 1.0f, 1.0f};               ///< Escala local.
};

/**
 * @brief Pose local SQT (Scale-Quaternion-Translation) sin conversión prematura a matriz 4x4.
 * Ref: Jason Gregory, Game Engine Architecture (3rd Ed., Cap. 12.2 & 12.4).
 */
struct JointTransform {
    Point3D translation{0.0f, 0.0f, 0.0f};         ///< Traslación local.
    Quaternion rotation{Quaternion::Identity()};   ///< Rotación local en cuaternión.
    Point3D scale{1.0f, 1.0f, 1.0f};               ///< Escala local.

    /** @brief Convierte la pose SQT a una matriz de transformación 4x4. @return Matriz TRS resultante. */
    [[nodiscard]] Matrix4x4 ToMatrix() const noexcept {
        return Matrix4x4::FromTRS(translation, rotation, scale);
    }

    /**
     * @brief Interpola linealmente dos poses SQT (LERP para T/S y SLERP para R).
     * @param a Pose inicial.
     * @param b Pose final.
     * @param alpha Factor de mezcla en [0, 1].
     * @return Pose interpolada.
     */
    static JointTransform Blend(const JointTransform& a, const JointTransform& b, float alpha) noexcept {
        const float w = std::clamp(alpha, 0.0f, 1.0f);
        if (w <= 0.0001f) return a;
        if (w >= 0.9999f) return b;
        return JointTransform{
            Point3D{
                a.translation.x + (b.translation.x - a.translation.x) * w,
                a.translation.y + (b.translation.y - a.translation.y) * w,
                a.translation.z + (b.translation.z - a.translation.z) * w
            },
            Quaternion::Slerp(a.rotation, b.rotation, w),
            Point3D{
                a.scale.x + (b.scale.x - a.scale.x) * w,
                a.scale.y + (b.scale.y - a.scale.y) * w,
                a.scale.z + (b.scale.z - a.scale.z) * w
            }
        };
    }

    /**
     * @brief Calcula la pose diferencial aditiva D = sourcePose - refPose en espacio SQT.
     * Ref: Jason Gregory, Game Engine Architecture (3rd Ed., Cap. 12.6).
     * @param sourcePose Pose de origen de la animacion aditiva.
     * @param refPose Pose de referencia base a sustraer.
     * @return Transformacion diferencial aditiva en espacio SQT.
     */
    [[nodiscard]] static JointTransform ComputeAdditiveDelta(const JointTransform& sourcePose,
                                                               const JointTransform& refPose) noexcept {
        const Point3D deltaT = sourcePose.translation - refPose.translation;

        Quaternion qSrc = sourcePose.rotation.Normalized();
        const Quaternion qRef = refPose.rotation.Normalized();
        if (Quaternion::Dot(qSrc, qRef) < 0.0f) {
            qSrc = Quaternion{-qSrc.x, -qSrc.y, -qSrc.z, -qSrc.w};
        }
        Quaternion qDelta = (qSrc * qRef.Conjugate()).Normalized();
        if (qDelta.w < 0.0f) {
            qDelta = Quaternion{-qDelta.x, -qDelta.y, -qDelta.z, -qDelta.w};
        }

        const Point3D deltaS = sourcePose.scale - refPose.scale;
        return JointTransform{deltaT, qDelta, deltaS};
    }

    /**
     * @brief Aplica un delta aditivo precalculado sobre basePose ponderado por weight in [0, 1].
     * Ref: Jason Gregory, Game Engine Architecture (3rd Ed., Cap. 12.6).
     * @param basePose Pose base sobre la que se acumula el delta.
     * @param deltaPose Transformacion diferencial aditiva precalculada.
     * @param weight Peso de mezcla aditiva en el rango [0, 1].
     * @return Pose resultante tras aplicar el delta aditivo ponderado.
     */
    [[nodiscard]] static JointTransform ApplyAdditiveDelta(const JointTransform& basePose,
                                                             const JointTransform& deltaPose,
                                                             float weight) noexcept {
        if (!std::isfinite(weight)) return basePose;
        const float w = std::clamp(weight, 0.0f, 1.0f);
        if (w <= 0.0001f) return basePose;

        const Point3D outT = basePose.translation + (deltaPose.translation * w);

        Quaternion qDelta = deltaPose.rotation.Normalized();
        if (qDelta.w < 0.0f) {
            qDelta = Quaternion{-qDelta.x, -qDelta.y, -qDelta.z, -qDelta.w};
        }
        const Quaternion qScaled = Quaternion::Slerp(Quaternion::Identity(), qDelta, w);
        const Quaternion qOut = (qScaled * basePose.rotation.Normalized()).Normalized();

        const Point3D outS{
            std::max(0.001f, basePose.scale.x + deltaPose.scale.x * w),
            std::max(0.001f, basePose.scale.y + deltaPose.scale.y * w),
            std::max(0.001f, basePose.scale.z + deltaPose.scale.z * w)
        };

        return JointTransform{outT, qOut, outS};
    }

    /**
     * @brief Calcula y aplica pose aditiva en un paso: basePose + w * (additivePose - refPose).
     * Ref: Jason Gregory, Game Engine Architecture (3rd Ed., Cap. 12.6).
     * @param basePose Pose base sobre la que se aplica el desplazamiento aditivo.
     * @param refPose Pose de referencia neutra.
     * @param additivePose Pose aditiva de entrada.
     * @param weight Factor de mezcla aditiva.
     * @return Transformación resultante combinada.
     */
    [[nodiscard]] static JointTransform ApplyAdditive(const JointTransform& basePose,
                                                        const JointTransform& refPose,
                                                        const JointTransform& additivePose,
                                                        float weight) noexcept {
        if (!std::isfinite(weight) || weight <= 0.0001f) return basePose;
        const JointTransform delta = ComputeAdditiveDelta(additivePose, refPose);
        return ApplyAdditiveDelta(basePose, delta, weight);
    }
};

/**
 * @brief Pista de animación con curvas temporales muestreadas para un hueso.
 */
struct JointTrack {
    uint32_t keyframeCount{0};                            ///< Número de fotogramas clave válidos.
    JointKeyframe keyframes[MAX_KEYFRAMES_PER_TRACK]{};   ///< Arreglo de fotogramas clave ordenados por tiempo.

    /**
     * @brief Muestrea la pista en un instante de tiempo dado mediante LERP/SLERP.
     * @param time Tiempo de muestreo en segundos.
     * @param outTrans Traslación interpolada de salida.
     * @param outRot Rotación interpolada de salida.
     * @param outScale Escala interpolada de salida.
     */
    void Sample(float time, Point3D& outTrans, Quaternion& outRot, Point3D& outScale) const noexcept {
        if (keyframeCount == 0) {
            outTrans = Point3D{0.0f, 0.0f, 0.0f};
            outRot = Quaternion::Identity();
            outScale = Point3D{1.0f, 1.0f, 1.0f};
            return;
        }

        if (keyframeCount == 1 || time <= keyframes[0].time) {
            outTrans = keyframes[0].translation;
            outRot = keyframes[0].rotation;
            outScale = keyframes[0].scale;
            return;
        }

        if (time >= keyframes[keyframeCount - 1].time) {
            outTrans = keyframes[keyframeCount - 1].translation;
            outRot = keyframes[keyframeCount - 1].rotation;
            outScale = keyframes[keyframeCount - 1].scale;
            return;
        }

        // Búsqueda lineal O(K) optimizada en cache L1 (K <= 64)
        uint32_t nextIdx = 1;
        while (nextIdx < keyframeCount && keyframes[nextIdx].time < time) {
            ++nextIdx;
        }
        uint32_t prevIdx = nextIdx - 1;

        const auto& kf0 = keyframes[prevIdx];
        const auto& kf1 = keyframes[nextIdx];
        float dt = kf1.time - kf0.time;
        float factor = (dt > 1e-5f) ? ((time - kf0.time) / dt) : 0.0f;
        factor = std::clamp(factor, 0.0f, 1.0f);

        // Interpolación LERP para traslación y escala
        outTrans = Point3D{
            kf0.translation.x + (kf1.translation.x - kf0.translation.x) * factor,
            kf0.translation.y + (kf1.translation.y - kf0.translation.y) * factor,
            kf0.translation.z + (kf1.translation.z - kf0.translation.z) * factor
        };
        outScale = Point3D{
            kf0.scale.x + (kf1.scale.x - kf0.scale.x) * factor,
            kf0.scale.y + (kf1.scale.y - kf0.scale.y) * factor,
            kf0.scale.z + (kf1.scale.z - kf0.scale.z) * factor
        };

        // Interpolación SLERP para rotación en SO(3)
        outRot = Quaternion::Slerp(kf0.rotation, kf1.rotation, factor);
    }
};

/**
 * @brief Clip de animación esquelética con pistas multihueso.
 *
 * Basado en Jason Gregory (Game Engine Architecture, 3rd Ed., Cap. 11.3).
 */
struct AnimationClip {
    char name[32]{};                                ///< Nombre identificador del clip.
    float duration{1.0f};                           ///< Duración total del clip en segundos.
    float frameRate{30.0f};                         ///< Tasa de fotogramas de referencia (FPS).
    bool isLooping{true};                           ///< Indica si el clip se repite cíclicamente.
    uint32_t jointCount{0};                         ///< Número de articulaciones con pista.
    JointTrack tracks[MAX_SKELETON_JOINTS]{};       ///< Pistas de animación por articulación.

    /**
     * @brief Resuelve el tiempo efectivo de muestreo aplicando bucle o acotamiento.
     * @param time Tiempo de entrada en segundos.
     * @return Tiempo normalizado dentro de [0, duration].
     */
    [[nodiscard]] float ResolveSampleTime(float time) const noexcept {
        if (!std::isfinite(time)) return 0.0f;
        if (isLooping && duration > 0.0f) {
            float animTime = std::fmod(time, duration);
            return (animTime < 0.0f) ? (animTime + duration) : animTime;
        }
        return std::clamp(time, 0.0f, duration);
    }

    /**
     * @brief Muestrea la pose completa del clip en formato SQT.
     * @param time Tiempo de evaluación en segundos.
     * @param outPoses Arreglo de salida de poses SQT.
     * @param maxPoses Capacidad máxima del arreglo de salida.
     */
    void SampleSQTPose(float time, JointTransform* outPoses, uint32_t maxPoses) const noexcept {
        if (!outPoses || maxPoses == 0) return;

        const float animTime = ResolveSampleTime(time);
        const uint32_t count = std::min(jointCount, maxPoses);
        for (uint32_t i = 0; i < count; ++i) {
            tracks[i].Sample(animTime, outPoses[i].translation, outPoses[i].rotation, outPoses[i].scale);
        }
    }

    /**
     * @brief Muestrea la pose completa del clip como matrices locales 4x4.
     * @param time Tiempo de evaluación en segundos.
     * @param outLocalPoses Arreglo de salida de matrices locales.
     * @param maxPoses Capacidad máxima del arreglo de salida.
     */
    void SamplePose(float time, Matrix4x4* outLocalPoses, uint32_t maxPoses) const noexcept {
        if (!outLocalPoses || maxPoses == 0) return;

        const float animTime = ResolveSampleTime(time);
        const uint32_t count = std::min(jointCount, maxPoses);
        for (uint32_t i = 0; i < count; ++i) {
            Point3D t;
            Quaternion r;
            Point3D s;
            tracks[i].Sample(animTime, t, r, s);
            outLocalPoses[i] = Matrix4x4::FromTRS(t, r, s);
        }
    }
};

/**
 * @brief Cuantiza un cuaternion unitario en 32 bits (Smallest-Three: 2 + 3x10 bits).
 * @param qIn Cuaternion de entrada a cuantizar.
 * @return Entero de 32 bits con el cuaternion empaquetado.
 */
[[nodiscard]] inline uint32_t PackSmallestThreeQuat(const Quaternion& qIn) noexcept {
    Quaternion q = qIn;
    if (!std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z) || !std::isfinite(q.w)) {
        q = Quaternion::Identity();
    } else {
        q = q.Normalized();
    }

    const float c[4] = {q.x, q.y, q.z, q.w};
    uint32_t largestIdx = 0u;
    float maxAbs = std::fabs(c[0]);
    for (uint32_t i = 1u; i < 4u; ++i) {
        const float a = std::fabs(c[i]);
        if (a > maxAbs) {
            maxAbs = a;
            largestIdx = i;
        }
    }

    const float sign = (c[largestIdx] < 0.0f) ? -1.0f : 1.0f;
    constexpr float kInvSqrt2 = 0.7071067811865475244f;
    uint32_t packed = (largestIdx << 30u);
    uint32_t shift = 20u;
    for (uint32_t i = 0u; i < 4u; ++i) {
        if (i == largestIdx) continue;
        const float v = std::clamp((c[i] * sign) / kInvSqrt2, -1.0f, 1.0f);
        const float norm = (v + 1.0f) * 0.5f;
        const uint32_t qVal = static_cast<uint32_t>(std::clamp(std::lround(norm * 1023.0f), 0L, 1023L));
        packed |= (qVal << shift);
        shift -= 10u;
    }
    return packed;
}

/**
 * @brief Reconstruye un cuaternion unitario desde 32 bits Smallest-Three.
 * @param packed Entero de 32 bits empaquetado con PackSmallestThreeQuat.
 * @return Cuaternion unitario reconstruido.
 */
[[nodiscard]] inline Quaternion UnpackSmallestThreeQuat(uint32_t packed) noexcept {
    const uint32_t largestIdx = (packed >> 30u) & 0x3u;
    constexpr float kInvSqrt2 = 0.7071067811865475244f;

    float c[4]{};
    float sumSq = 0.0f;
    uint32_t shift = 20u;
    for (uint32_t i = 0u; i < 4u; ++i) {
        if (i == largestIdx) continue;
        const uint32_t qVal = (packed >> shift) & 0x3FFu;
        const float norm = static_cast<float>(qVal) / 1023.0f;
        const float val = (norm * 2.0f - 1.0f) * kInvSqrt2;
        c[i] = val;
        sumSq += val * val;
        shift -= 10u;
    }

    c[largestIdx] = std::sqrt(std::max(0.0f, 1.0f - sumSq));
    return Quaternion{c[0], c[1], c[2], c[3]}.Normalized();
}

/**
 * @brief Keyframe comprimido de 20 B: rotacion Smallest-Three (4 B) + tiempo y canales 16-bit.
 */
struct CompressedJointKeyframe {
    uint32_t rotSmallestThree{0u}; ///< Cuaternión empaquetado en formato Smallest-Three (4 bytes).
    uint16_t timeNorm{0u};         ///< Tiempo normalizado de 16 bits respecto a la duración del clip.
    uint16_t trans[3]{0u, 0u, 0u}; ///< Traslación cuantizada en 16 bits por eje.
    uint16_t scale[3]{0u, 0u, 0u}; ///< Escala cuantizada en 16 bits por eje.
    uint16_t flags{0u};            ///< Banderas reservadas del keyframe.
};

static_assert(sizeof(CompressedJointKeyframe) == 20, "CompressedJointKeyframe must be 20 bytes");

/**
 * @brief Pista comprimida por hueso con rangos [min, extent] de traslacion y escala.
 */
struct CompressedJointTrack {
    Point3D transMin{0.0f, 0.0f, 0.0f};      ///< Valor mínimo de traslación por eje.
    Point3D transExtent{0.0f, 0.0f, 0.0f};   ///< Rango (extensión) de traslación por eje.
    Point3D scaleMin{1.0f, 1.0f, 1.0f};      ///< Valor mínimo de escala por eje.
    Point3D scaleExtent{0.0f, 0.0f, 0.0f};   ///< Rango (extensión) de escala por eje.
    uint16_t keyframeCount{0u};              ///< Número de keyframes válidos en la pista.
    uint16_t reserved{0u};                   ///< Campo de relleno reservado para alineación.
    CompressedJointKeyframe keyframes[MAX_KEYFRAMES_PER_TRACK]{}; ///< Arreglo de keyframes comprimidos.

    /** @brief Decuantiza un entero de 16 bits al rango [minVal, minVal + extent]. @param q Valor cuantizado. @param minVal Valor mínimo. @param extent Extensión del rango. @return Valor flotante decuantizado. */
    [[nodiscard]] static float Dequant16(uint16_t q, float minVal, float extent) noexcept {
        return minVal + (static_cast<float>(q) / 65535.0f) * extent;
    }

    /** @brief Cuantiza un valor flotante a 16 bits dentro del rango [minVal, minVal + extent]. @param val Valor de entrada. @param minVal Valor mínimo. @param extent Extensión del rango. @return Entero cuantizado de 16 bits. */
    [[nodiscard]] static uint16_t Quant16(float val, float minVal, float extent) noexcept {
        if (!std::isfinite(val) || !std::isfinite(minVal) || !std::isfinite(extent) || extent <= 1e-6f) {
            return 0u;
        }
        const float norm = std::clamp((val - minVal) / extent, 0.0f, 1.0f);
        return static_cast<uint16_t>(std::clamp(std::lround(norm * 65535.0f), 0L, 65535L));
    }

    /**
     * @brief Decodifica un keyframe comprimido a su tiempo y transformada SQT.
     * @param idx Índice del keyframe.
     * @param clipDuration Duración total del clip en segundos.
     * @param outTime Tiempo decodificado en segundos.
     * @param outTrans Traslación decodificada.
     * @param outRot Rotación decodificada.
     * @param outScale Escala decodificada.
     */
    void DecodeKeyframe(uint32_t idx,
                        float clipDuration,
                        float& outTime,
                        Point3D& outTrans,
                        Quaternion& outRot,
                        Point3D& outScale) const noexcept {
        const CompressedJointKeyframe& kf = keyframes[idx];
        const float safeDur = (clipDuration > 1e-5f) ? clipDuration : 1.0f;
        outTime = (static_cast<float>(kf.timeNorm) / 65535.0f) * safeDur;
        outTrans = Point3D{
            Dequant16(kf.trans[0], transMin.x, transExtent.x),
            Dequant16(kf.trans[1], transMin.y, transExtent.y),
            Dequant16(kf.trans[2], transMin.z, transExtent.z)
        };
        outScale = Point3D{
            Dequant16(kf.scale[0], scaleMin.x, scaleExtent.x),
            Dequant16(kf.scale[1], scaleMin.y, scaleExtent.y),
            Dequant16(kf.scale[2], scaleMin.z, scaleExtent.z)
        };
        outRot = UnpackSmallestThreeQuat(kf.rotSmallestThree);
    }

    /**
     * @brief Muestrea e interpola la pista comprimida en el tiempo especificado.
     * @param time Tiempo de evaluación en segundos.
     * @param clipDuration Duración total del clip en segundos.
     * @param outTrans Traslación interpolada de salida.
     * @param outRot Rotación interpolada de salida.
     * @param outScale Escala interpolada de salida.
     */
    void Sample(float time, float clipDuration, Point3D& outTrans, Quaternion& outRot, Point3D& outScale) const noexcept {
        if (keyframeCount == 0u) {
            outTrans = Point3D{0.0f, 0.0f, 0.0f};
            outRot = Quaternion::Identity();
            outScale = Point3D{1.0f, 1.0f, 1.0f};
            return;
        }

        float t0 = 0.0f;
        DecodeKeyframe(0u, clipDuration, t0, outTrans, outRot, outScale);
        if (keyframeCount == 1u || time <= t0) {
            return;
        }

        const uint32_t lastIdx = static_cast<uint32_t>(keyframeCount - 1u);
        float tLast = 0.0f;
        Point3D lastT{};
        Quaternion lastR{};
        Point3D lastS{};
        DecodeKeyframe(lastIdx, clipDuration, tLast, lastT, lastR, lastS);
        if (time >= tLast) {
            outTrans = lastT;
            outRot = lastR;
            outScale = lastS;
            return;
        }

        const float safeDur = (clipDuration > 1e-5f) ? clipDuration : 1.0f;
        uint32_t nextIdx = 1u;
        while (nextIdx < keyframeCount) {
            const float kt = (static_cast<float>(keyframes[nextIdx].timeNorm) / 65535.0f) * safeDur;
            if (kt >= time) break;
            ++nextIdx;
        }
        if (nextIdx >= keyframeCount) {
            nextIdx = lastIdx;
        }
        const uint32_t prevIdx = nextIdx - 1u;

        float prevTime = 0.0f;
        Point3D prevT{};
        Quaternion prevR{};
        Point3D prevS{};
        DecodeKeyframe(prevIdx, clipDuration, prevTime, prevT, prevR, prevS);

        float nextTime = 0.0f;
        Point3D nextT{};
        Quaternion nextR{};
        Point3D nextS{};
        DecodeKeyframe(nextIdx, clipDuration, nextTime, nextT, nextR, nextS);

        const float span = nextTime - prevTime;
        const float factor = (span > 1e-5f) ? std::clamp((time - prevTime) / span, 0.0f, 1.0f) : 0.0f;

        outTrans = Point3D{
            prevT.x + (nextT.x - prevT.x) * factor,
            prevT.y + (nextT.y - prevT.y) * factor,
            prevT.z + (nextT.z - prevT.z) * factor
        };
        outScale = Point3D{
            prevS.x + (nextS.x - prevS.x) * factor,
            prevS.y + (nextS.y - prevS.y) * factor,
            prevS.z + (nextS.z - prevS.z) * factor
        };
        outRot = Quaternion::Slerp(prevR, nextR, factor);
    }
};

/**
 * @brief [GEA 4a Ed. Cap. 13.8] Clip de Animacion Comprimido Zero-Alloc.
 *
 * Combina decimacion de keyframes redundantes, rotaciones Smallest-Three (4 B)
 * y cuantizacion 16-bit normalizada por pista.
 */
struct CompressedAnimationClip {
    char name[32]{};                                   ///< Nombre identificador del clip.
    float duration{1.0f};                              ///< Duración total en segundos.
    float frameRate{30.0f};                            ///< Tasa de cuadros de referencia (FPS).
    bool isLooping{true};                              ///< Indica si el clip se reproduce en bucle.
    uint32_t jointCount{0u};                           ///< Número de articulaciones activas.
    CompressedJointTrack tracks[MAX_SKELETON_JOINTS]{}; ///< Pistas comprimidas por articulación.

    /**
     * @brief Ajusta un tiempo de evaluación según si el clip es cíclico o acotado.
     * @param time Tiempo solicitado en segundos.
     * @return Tiempo resuelto dentro de [0, duration].
     */
    [[nodiscard]] float ResolveSampleTime(float time) const noexcept {
        if (!std::isfinite(time)) return 0.0f;
        if (isLooping && duration > 0.0f) {
            float animTime = std::fmod(time, duration);
            return (animTime < 0.0f) ? (animTime + duration) : animTime;
        }
        return std::clamp(time, 0.0f, duration);
    }

    /**
     * @brief Muestrea la pose completa del clip en formato SQT.
     * @param time Tiempo de evaluación en segundos.
     * @param outPoses Arreglo de salida de poses SQT.
     * @param maxPoses Capacidad máxima del arreglo de salida.
     */
    void SampleSQTPose(float time, JointTransform* outPoses, uint32_t maxPoses) const noexcept {
        if (!outPoses || maxPoses == 0u) return;
        const float animTime = ResolveSampleTime(time);
        const uint32_t count = std::min(jointCount, maxPoses);
        for (uint32_t i = 0u; i < count; ++i) {
            tracks[i].Sample(animTime, duration, outPoses[i].translation, outPoses[i].rotation, outPoses[i].scale);
        }
    }

    /**
     * @brief Comprime un AnimationClip sin comprimir usando decimación y cuantización por pista.
     * @param src Clip de animación origen.
     * @param posTolerance Tolerancia máxima de error en traslación.
     * @param rotToleranceRad Tolerancia máxima de error angular en radianes.
     * @param scaleTolerance Tolerancia máxima de error en escala.
     */
    void CompressFrom(const AnimationClip& src,
                      float posTolerance = 1e-3f,
                      float rotToleranceRad = 2e-3f,
                      float scaleTolerance = 1e-3f) noexcept {
        std::memcpy(name, src.name, sizeof(name));
        duration = (src.duration > 1e-5f) ? src.duration : 1.0f;
        frameRate = src.frameRate;
        isLooping = src.isLooping;
        jointCount = std::min(src.jointCount, MAX_SKELETON_JOINTS);

        const float pTol = std::max(0.0f, posTolerance);
        const float rTol = std::max(0.0f, rotToleranceRad);
        const float sTol = std::max(0.0f, scaleTolerance);

        for (uint32_t j = 0u; j < jointCount; ++j) {
            const JointTrack& srcTrack = src.tracks[j];
            CompressedJointTrack& dstTrack = tracks[j];
            dstTrack = CompressedJointTrack{};

            const uint32_t srcCount = std::min(srcTrack.keyframeCount, MAX_KEYFRAMES_PER_TRACK);
            if (srcCount == 0u) continue;

            uint32_t keptIndices[MAX_KEYFRAMES_PER_TRACK]{};
            uint32_t keptCount = 0u;
            keptIndices[keptCount++] = 0u;

            uint32_t lastKept = 0u;
            for (uint32_t k = 1u; k + 1u < srcCount; ++k) {
                const JointKeyframe& kfA = srcTrack.keyframes[lastKept];
                const JointKeyframe& kfB = srcTrack.keyframes[k + 1u];
                const float span = kfB.time - kfA.time;

                bool spanValid = true;
                for (uint32_t m = lastKept + 1u; m <= k; ++m) {
                    const JointKeyframe& kfM = srcTrack.keyframes[m];
                    const float alpha = (span > 1e-5f) ? std::clamp((kfM.time - kfA.time) / span, 0.0f, 1.0f) : 0.0f;

                    const Point3D interpT{
                        kfA.translation.x + (kfB.translation.x - kfA.translation.x) * alpha,
                        kfA.translation.y + (kfB.translation.y - kfA.translation.y) * alpha,
                        kfA.translation.z + (kfB.translation.z - kfA.translation.z) * alpha
                    };
                    const Point3D interpS{
                        kfA.scale.x + (kfB.scale.x - kfA.scale.x) * alpha,
                        kfA.scale.y + (kfB.scale.y - kfA.scale.y) * alpha,
                        kfA.scale.z + (kfB.scale.z - kfA.scale.z) * alpha
                    };
                    const Quaternion interpR = Quaternion::Slerp(kfA.rotation, kfB.rotation, alpha);

                    const float errT = std::max({
                        std::fabs(interpT.x - kfM.translation.x),
                        std::fabs(interpT.y - kfM.translation.y),
                        std::fabs(interpT.z - kfM.translation.z)
                    });
                    const float errS = std::max({
                        std::fabs(interpS.x - kfM.scale.x),
                        std::fabs(interpS.y - kfM.scale.y),
                        std::fabs(interpS.z - kfM.scale.z)
                    });
                    const float dotR = std::clamp(std::fabs(Quaternion::Dot(interpR, kfM.rotation.Normalized())), 0.0f, 1.0f);
                    const float errR = 2.0f * std::acos(dotR);

                    if (errT > pTol || errS > sTol || errR > rTol) {
                        spanValid = false;
                        break;
                    }
                }

                if (!spanValid) {
                    keptIndices[keptCount++] = k;
                    lastKept = k;
                }
            }

            if (srcCount > 1u) {
                keptIndices[keptCount++] = srcCount - 1u;
            }

            Point3D tMin = srcTrack.keyframes[keptIndices[0]].translation;
            Point3D tMax = tMin;
            Point3D sMin = srcTrack.keyframes[keptIndices[0]].scale;
            Point3D sMax = sMin;

            for (uint32_t i = 1u; i < keptCount; ++i) {
                const JointKeyframe& kf = srcTrack.keyframes[keptIndices[i]];
                tMin.x = std::min(tMin.x, kf.translation.x);
                tMin.y = std::min(tMin.y, kf.translation.y);
                tMin.z = std::min(tMin.z, kf.translation.z);
                tMax.x = std::max(tMax.x, kf.translation.x);
                tMax.y = std::max(tMax.y, kf.translation.y);
                tMax.z = std::max(tMax.z, kf.translation.z);

                sMin.x = std::min(sMin.x, kf.scale.x);
                sMin.y = std::min(sMin.y, kf.scale.y);
                sMin.z = std::min(sMin.z, kf.scale.z);
                sMax.x = std::max(sMax.x, kf.scale.x);
                sMax.y = std::max(sMax.y, kf.scale.y);
                sMax.z = std::max(sMax.z, kf.scale.z);
            }

            dstTrack.transMin = tMin;
            dstTrack.transExtent = tMax - tMin;
            dstTrack.scaleMin = sMin;
            dstTrack.scaleExtent = sMax - sMin;
            dstTrack.keyframeCount = static_cast<uint16_t>(keptCount);

            for (uint32_t i = 0u; i < keptCount; ++i) {
                const JointKeyframe& kf = srcTrack.keyframes[keptIndices[i]];
                CompressedJointKeyframe& outKf = dstTrack.keyframes[i];
                const float safeTime = std::isfinite(kf.time) ? kf.time : 0.0f;
                const float timeNorm = std::clamp(safeTime / duration, 0.0f, 1.0f);
                outKf.timeNorm = static_cast<uint16_t>(std::clamp(std::lround(timeNorm * 65535.0f), 0L, 65535L));
                outKf.trans[0] = CompressedJointTrack::Quant16(kf.translation.x, dstTrack.transMin.x, dstTrack.transExtent.x);
                outKf.trans[1] = CompressedJointTrack::Quant16(kf.translation.y, dstTrack.transMin.y, dstTrack.transExtent.y);
                outKf.trans[2] = CompressedJointTrack::Quant16(kf.translation.z, dstTrack.transMin.z, dstTrack.transExtent.z);
                outKf.scale[0] = CompressedJointTrack::Quant16(kf.scale.x, dstTrack.scaleMin.x, dstTrack.scaleExtent.x);
                outKf.scale[1] = CompressedJointTrack::Quant16(kf.scale.y, dstTrack.scaleMin.y, dstTrack.scaleExtent.y);
                outKf.scale[2] = CompressedJointTrack::Quant16(kf.scale.z, dstTrack.scaleMin.z, dstTrack.scaleExtent.z);
                outKf.rotSmallestThree = PackSmallestThreeQuat(kf.rotation);
                outKf.flags = 0u;
            }
        }
    }

    /**
     * @brief Calcula el número total de keyframes almacenados en todas las pistas.
     * @return Cantidad total de keyframes comprimidos.
     */
    [[nodiscard]] uint32_t GetTotalKeyframeCount() const noexcept {
        uint32_t total = 0u;
        const uint32_t count = std::min(jointCount, MAX_SKELETON_JOINTS);
        for (uint32_t j = 0u; j < count; ++j) {
            total += tracks[j].keyframeCount;
        }
        return total;
    }

    /**
     * @brief Calcula la razón de compresión en bytes respecto al clip origen.
     * @param src Clip de animación original sin comprimir.
     * @return Factor de compresión (tamaño original / tamaño comprimido).
     */
    [[nodiscard]] float GetCompressionRatio(const AnimationClip& src) const noexcept {
        uint32_t srcTotal = 0u;
        const uint32_t srcJoints = std::min(src.jointCount, MAX_SKELETON_JOINTS);
        for (uint32_t j = 0u; j < srcJoints; ++j) {
            srcTotal += std::min(src.tracks[j].keyframeCount, MAX_KEYFRAMES_PER_TRACK);
        }
        const uint32_t dstTotal = GetTotalKeyframeCount();
        if (srcTotal == 0u || dstTotal == 0u) return 1.0f;
        const float srcBytes = static_cast<float>(srcTotal) * static_cast<float>(sizeof(JointKeyframe));
        const float dstBytes = static_cast<float>(dstTotal) * static_cast<float>(sizeof(CompressedJointKeyframe));
        return srcBytes / dstBytes;
    }
};

} // namespace Neleo
