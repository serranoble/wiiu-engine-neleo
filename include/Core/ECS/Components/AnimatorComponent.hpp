#pragma once

/**
 * @file AnimatorComponent.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de AnimatorComponent.
 */

#include "Graphics/Animation/AnimationClip.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Descriptor POD Zero-Alloc de Blend Space 1D (hasta 3 clips ordenados en u in [0, 1]).
 * Ref: Jason Gregory, Game Engine Architecture (3rd Ed., Cap. 12.7).
 */
struct BlendSpace1D {
    static constexpr uint32_t MAX_SAMPLES = 3u; ///< Número máximo de clips en el espacio 1D.

    const AnimationClip* clips[MAX_SAMPLES]{nullptr, nullptr, nullptr}; ///< Clips (bajo, medio, alto).
    float thresholds[MAX_SAMPLES]{0.0f, 0.5f, 1.0f}; ///< Umbrales normalizados [0, 1].
    float parameter{0.0f}; ///< Parámetro de mezcla actual en [0, 1].
    float normalizedPhase{0.0f}; ///< Fase normalizada sincronizada.
    bool enabled{false}; ///< Indica si el BlendSpace1D está activo.
    bool syncPhase{true}; ///< Indica si se sincroniza la fase entre clips.

    /**
     * @brief Configura hasta 3 clips ordenados en el espacio 1D.
     * @param lowClip Clip base (u = 0).
     * @param midClip Clip intermedio (opcional).
     * @param highClip Clip superior (u = 1, opcional).
     * @param midThreshold Umbral normalizado para `midClip`.
     * @param enablePhaseSync Activa la sincronización de fase.
     */
    void Configure(const AnimationClip* lowClip,
                   const AnimationClip* midClip,
                   const AnimationClip* highClip,
                   float midThreshold = 0.5f,
                   bool enablePhaseSync = true) noexcept {
        clips[0] = lowClip;
        clips[1] = midClip;
        clips[2] = highClip;
        thresholds[0] = 0.0f;
        thresholds[1] = std::clamp(std::isfinite(midThreshold) ? midThreshold : 0.5f, 0.05f, 0.95f);
        thresholds[2] = 1.0f;
        normalizedPhase = 0.0f;
        syncPhase = enablePhaseSync;
        enabled = (lowClip != nullptr);
    }

    /** @brief Establece el parámetro de mezcla normalizado `u` en `[0, 1]`. */
    void SetParameter(float u) noexcept {
        if (std::isfinite(u)) {
            parameter = std::clamp(u, 0.0f, 1.0f);
        }
    }

    /** @brief Reinicia el BlendSpace1D y desactiva sus clips. */
    void Clear() noexcept {
        clips[0] = nullptr;
        clips[1] = nullptr;
        clips[2] = nullptr;
        thresholds[0] = 0.0f;
        thresholds[1] = 0.5f;
        thresholds[2] = 1.0f;
        parameter = 0.0f;
        normalizedPhase = 0.0f;
        enabled = false;
        syncPhase = true;
    }

    /** @brief Indica si el BlendSpace1D está habilitado y tiene al menos un clip válido. */
    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && (clips[0] != nullptr);
    }

    /**
     * @brief Resuelve el par de clips activos y el factor de interpolación `outAlpha`.
     * @param outIdxA Índice del primer clip.
     * @param outIdxB Índice del segundo clip.
     * @param outAlpha Factor de interpolación en `[0, 1]`.
     */
    void ResolveSegment(uint32_t& outIdxA, uint32_t& outIdxB, float& outAlpha) const noexcept {
        outIdxA = 0u;
        outIdxB = 0u;
        outAlpha = 0.0f;
        if (!IsActive()) return;

        const float u = std::clamp(parameter, 0.0f, 1.0f);
        if (clips[1] != nullptr && clips[2] != nullptr) {
            if (u <= thresholds[1]) {
                outIdxA = 0u;
                outIdxB = 1u;
                const float span = thresholds[1] - thresholds[0];
                outAlpha = (span > 1e-5f) ? std::clamp((u - thresholds[0]) / span, 0.0f, 1.0f) : 0.0f;
            } else {
                outIdxA = 1u;
                outIdxB = 2u;
                const float span = thresholds[2] - thresholds[1];
                outAlpha = (span > 1e-5f) ? std::clamp((u - thresholds[1]) / span, 0.0f, 1.0f) : 1.0f;
            }
        } else if (clips[1] != nullptr) {
            outIdxA = 0u;
            outIdxB = 1u;
            const float span = thresholds[1] - thresholds[0];
            outAlpha = (span > 1e-5f) ? std::clamp((u - thresholds[0]) / span, 0.0f, 1.0f) : 0.0f;
        } else if (clips[2] != nullptr) {
            outIdxA = 0u;
            outIdxB = 2u;
            const float span = thresholds[2] - thresholds[0];
            outAlpha = (span > 1e-5f) ? std::clamp((u - thresholds[0]) / span, 0.0f, 1.0f) : 0.0f;
        }
    }
};

/**
 * @brief [GEA 4a Ed. Cap. 13.6] Descriptor POD Zero-Alloc de Blend Space 2D bilineal (4 esquinas).
 *
 * Esquinas: 0=(minX,minY), 1=(maxX,minY), 2=(minX,maxY), 3=(maxX,maxY).
 */
struct BlendSpace2D {
    static constexpr uint32_t CORNER_COUNT = 4u;

    const AnimationClip* clips[CORNER_COUNT]{nullptr, nullptr, nullptr, nullptr};
    float minX{-1.0f};
    float maxX{1.0f};
    float minY{0.0f};
    float maxY{1.0f};
    float paramX{0.0f};
    float paramY{0.0f};
    float normalizedPhase{0.0f};
    bool enabled{false};
    bool syncPhase{true};

    void Configure(const AnimationClip* c00,
                   const AnimationClip* c10,
                   const AnimationClip* c01,
                   const AnimationClip* c11,
                   float inMinX = -1.0f,
                   float inMaxX = 1.0f,
                   float inMinY = 0.0f,
                   float inMaxY = 1.0f,
                   bool enablePhaseSync = true) noexcept {
        clips[0] = c00;
        clips[1] = c10;
        clips[2] = c01;
        clips[3] = c11;

        const float safeMinX = std::isfinite(inMinX) ? inMinX : -1.0f;
        const float safeMaxX = (std::isfinite(inMaxX) && inMaxX > safeMinX + 1e-4f) ? inMaxX : (safeMinX + 1.0f);
        const float safeMinY = std::isfinite(inMinY) ? inMinY : 0.0f;
        const float safeMaxY = (std::isfinite(inMaxY) && inMaxY > safeMinY + 1e-4f) ? inMaxY : (safeMinY + 1.0f);

        minX = safeMinX;
        maxX = safeMaxX;
        minY = safeMinY;
        maxY = safeMaxY;
        paramX = std::clamp(paramX, minX, maxX);
        paramY = std::clamp(paramY, minY, maxY);
        normalizedPhase = 0.0f;
        syncPhase = enablePhaseSync;
        enabled = (c00 != nullptr || c10 != nullptr || c01 != nullptr || c11 != nullptr);
    }

    void SetParameters(float x, float y) noexcept {
        if (std::isfinite(x)) {
            paramX = std::clamp(x, minX, maxX);
        }
        if (std::isfinite(y)) {
            paramY = std::clamp(y, minY, maxY);
        }
    }

    void Clear() noexcept {
        clips[0] = nullptr;
        clips[1] = nullptr;
        clips[2] = nullptr;
        clips[3] = nullptr;
        minX = -1.0f;
        maxX = 1.0f;
        minY = 0.0f;
        maxY = 1.0f;
        paramX = 0.0f;
        paramY = 0.0f;
        normalizedPhase = 0.0f;
        enabled = false;
        syncPhase = true;
    }

    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && (clips[0] != nullptr || clips[1] != nullptr || clips[2] != nullptr || clips[3] != nullptr);
    }

    void ComputeWeights(float& outTx, float& outTy, float outWeights[CORNER_COUNT]) const noexcept {
        const float px = std::isfinite(paramX) ? paramX : minX;
        const float py = std::isfinite(paramY) ? paramY : minY;
        const float spanX = maxX - minX;
        const float spanY = maxY - minY;
        outTx = (spanX > 1e-5f) ? std::clamp((px - minX) / spanX, 0.0f, 1.0f) : 0.0f;
        outTy = (spanY > 1e-5f) ? std::clamp((py - minY) / spanY, 0.0f, 1.0f) : 0.0f;

        outWeights[0] = (clips[0] != nullptr) ? ((1.0f - outTx) * (1.0f - outTy)) : 0.0f;
        outWeights[1] = (clips[1] != nullptr) ? (outTx * (1.0f - outTy)) : 0.0f;
        outWeights[2] = (clips[2] != nullptr) ? ((1.0f - outTx) * outTy) : 0.0f;
        outWeights[3] = (clips[3] != nullptr) ? (outTx * outTy) : 0.0f;

        const float wSum = outWeights[0] + outWeights[1] + outWeights[2] + outWeights[3];
        if (wSum > 1e-5f) {
            const float inv = 1.0f / wSum;
            for (uint32_t i = 0u; i < CORNER_COUNT; ++i) {
                outWeights[i] *= inv;
            }
        } else {
            for (uint32_t i = 0u; i < CORNER_COUNT; ++i) {
                outWeights[i] = 0.0f;
            }
            for (uint32_t i = 0u; i < CORNER_COUNT; ++i) {
                if (clips[i] != nullptr) {
                    outWeights[i] = 1.0f;
                    break;
                }
            }
        }
    }
};

/**
 * @brief Tipos de parametro de control para Action State Machine.
 */
enum class ASMParamType : uint8_t {
    Float = 0,
    Bool,
    Trigger
};

/**
 * @brief Operadores de condicion para transiciones de Action State Machine.
 */
enum class ASMCompareOp : uint8_t {
    Greater = 0,
    GreaterEqual,
    Less,
    LessEqual,
    BoolTrue,
    BoolFalse,
    TriggerSet,
    Immediate
};

struct ASMState {
    const AnimationClip* clip{nullptr};
    float speed{1.0f};
    uint32_t nameHash{0u};
    bool loop{true};
    bool valid{false};
};

struct ASMParam {
    uint32_t nameHash{0u};
    float floatValue{0.0f};
    ASMParamType type{ASMParamType::Float};
    bool boolValue{false};
    bool valid{false};
};

struct ASMTransition {
    uint8_t fromState{0u};
    uint8_t toState{0u};
    uint8_t paramIndex{0u};
    ASMCompareOp op{ASMCompareOp::Immediate};
    float threshold{0.0f};
    float crossFadeDuration{0.2f};
    float minNormalizedExitTime{0.0f};
    bool allowAnyState{false};
    bool consumeTrigger{true};
    bool valid{false};
};

/**
 * @brief [GEA 4a Ed. Cap. 13.10] Action State Machine estatica Zero-Alloc (hasta 16 estados / 32 transiciones).
 */
struct AnimationStateMachine {
    static constexpr uint32_t MAX_STATES = 16u;
    static constexpr uint32_t MAX_TRANSITIONS = 32u;
    static constexpr uint32_t MAX_PARAMS = 16u;

    ASMState states[MAX_STATES]{};
    ASMTransition transitions[MAX_TRANSITIONS]{};
    ASMParam params[MAX_PARAMS]{};
    uint8_t stateCount{0u};
    uint8_t transitionCount{0u};
    uint8_t paramCount{0u};
    uint8_t currentState{0u};
    bool enabled{false};

    void Clear() noexcept {
        for (auto& s : states) s = ASMState{};
        for (auto& t : transitions) t = ASMTransition{};
        for (auto& p : params) p = ASMParam{};
        stateCount = 0u;
        transitionCount = 0u;
        paramCount = 0u;
        currentState = 0u;
        enabled = false;
    }

    [[nodiscard]] uint8_t AddState(const AnimationClip* clip,
                                   bool loop = true,
                                   float speed = 1.0f,
                                   uint32_t nameHash = 0u) noexcept {
        if (!clip || stateCount >= MAX_STATES) return 0xFFu;
        const uint8_t idx = stateCount++;
        states[idx] = ASMState{clip, std::isfinite(speed) ? speed : 1.0f, nameHash, loop, true};
        return idx;
    }

    [[nodiscard]] uint8_t AddParam(ASMParamType type, uint32_t nameHash = 0u) noexcept {
        if (paramCount >= MAX_PARAMS) return 0xFFu;
        const uint8_t idx = paramCount++;
        params[idx] = ASMParam{nameHash, 0.0f, type, false, true};
        return idx;
    }

    bool SetFloat(uint8_t idx, float value) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Float) return false;
        if (!std::isfinite(value)) return false;
        params[idx].floatValue = value;
        return true;
    }

    bool SetBool(uint8_t idx, bool value) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Bool) return false;
        params[idx].boolValue = value;
        return true;
    }

    bool SetTrigger(uint8_t idx) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Trigger) return false;
        params[idx].boolValue = true;
        return true;
    }

    [[nodiscard]] bool AddTransition(uint8_t fromState,
                                     uint8_t toState,
                                     uint8_t paramIndex,
                                     ASMCompareOp op,
                                     float threshold = 0.0f,
                                     float crossFadeDuration = 0.2f,
                                     float minNormalizedExitTime = 0.0f,
                                     bool allowAnyState = false,
                                     bool consumeTrigger = true) noexcept {
        if (transitionCount >= MAX_TRANSITIONS) return false;
        if (toState >= stateCount || (!allowAnyState && fromState >= stateCount)) return false;
        if (op != ASMCompareOp::Immediate && paramIndex >= paramCount) return false;

        ASMTransition& tr = transitions[transitionCount++];
        tr.fromState = fromState;
        tr.toState = toState;
        tr.paramIndex = paramIndex;
        tr.op = op;
        tr.threshold = std::isfinite(threshold) ? threshold : 0.0f;
        tr.crossFadeDuration = (std::isfinite(crossFadeDuration) && crossFadeDuration >= 0.0f) ? crossFadeDuration : 0.0f;
        tr.minNormalizedExitTime = std::isfinite(minNormalizedExitTime) ? std::clamp(minNormalizedExitTime, 0.0f, 1.0f) : 0.0f;
        tr.allowAnyState = allowAnyState;
        tr.consumeTrigger = consumeTrigger;
        tr.valid = true;
        return true;
    }

    bool SetInitialState(uint8_t stateIdx) noexcept {
        if (stateIdx >= stateCount || !states[stateIdx].valid) return false;
        currentState = stateIdx;
        return true;
    }

    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && currentState < stateCount && states[currentState].valid && states[currentState].clip != nullptr;
    }

    [[nodiscard]] uint8_t GetCurrentState() const noexcept {
        return currentState;
    }

    [[nodiscard]] bool EvaluateTransition(float currentNormalizedTime,
                                          uint8_t& outNextState,
                                          float& outCrossFadeDuration,
                                          bool& outLoop,
                                          float& outSpeed) noexcept {
        if (!IsActive()) return false;
        const float normTime = std::isfinite(currentNormalizedTime) ? std::max(0.0f, currentNormalizedTime) : 0.0f;

        for (uint8_t i = 0u; i < transitionCount; ++i) {
            const ASMTransition& tr = transitions[i];
            if (!tr.valid) continue;
            if (!tr.allowAnyState && tr.fromState != currentState) continue;
            if (tr.toState >= stateCount || !states[tr.toState].valid || tr.toState == currentState) continue;
            if (normTime < tr.minNormalizedExitTime) continue;

            bool matched = false;
            if (tr.op == ASMCompareOp::Immediate) {
                matched = true;
            } else if (tr.paramIndex < paramCount && params[tr.paramIndex].valid) {
                const ASMParam& p = params[tr.paramIndex];
                switch (tr.op) {
                    case ASMCompareOp::Greater:
                        matched = (p.type == ASMParamType::Float) && (p.floatValue > tr.threshold);
                        break;
                    case ASMCompareOp::GreaterEqual:
                        matched = (p.type == ASMParamType::Float) && (p.floatValue >= tr.threshold);
                        break;
                    case ASMCompareOp::Less:
                        matched = (p.type == ASMParamType::Float) && (p.floatValue < tr.threshold);
                        break;
                    case ASMCompareOp::LessEqual:
                        matched = (p.type == ASMParamType::Float) && (p.floatValue <= tr.threshold);
                        break;
                    case ASMCompareOp::BoolTrue:
                        matched = (p.type == ASMParamType::Bool) && p.boolValue;
                        break;
                    case ASMCompareOp::BoolFalse:
                        matched = (p.type == ASMParamType::Bool) && !p.boolValue;
                        break;
                    case ASMCompareOp::TriggerSet:
                        matched = (p.type == ASMParamType::Trigger) && p.boolValue;
                        break;
                    case ASMCompareOp::Immediate:
                    default:
                        matched = false;
                        break;
                }
            }

            if (matched) {
                if (tr.op == ASMCompareOp::TriggerSet && tr.consumeTrigger && tr.paramIndex < paramCount) {
                    params[tr.paramIndex].boolValue = false;
                }
                currentState = tr.toState;
                outNextState = tr.toState;
                outCrossFadeDuration = tr.crossFadeDuration;
                outLoop = states[tr.toState].loop;
                outSpeed = states[tr.toState].speed;
                return true;
            }
        }
        return false;
    }
};

/**
 * @brief [OPT-335] Componente ECS de Controlador y Reproductor de Animación.
 * 
 * Gestiona el clip activo, cross-fade blending SQT (Cap. 12.4), capas parciales
 * mediante máscara de huesos de 32 bits, Additive Pose Blending (Cap. 12.6)
 * y Blend Space 1D (Cap. 12.7) sin alocaciones dinámicas en tiempo real.
 */
struct AnimatorComponent {
    const AnimationClip* currentClip{nullptr};
    float playbackTime{0.0f};
    float playbackSpeed{1.0f};
    bool isPlaying{true};
    bool isLooping{true};

    // Estado de Cross-Fade suave (Cap. 12.4)
    const AnimationClip* nextClip{nullptr};
    float nextPlaybackTime{0.0f};
    float crossFadeDuration{0.0f};
    float crossFadeElapsed{0.0f};
    bool nextIsLooping{true};

    // Capa parcial sustitutiva por máscara de huesos (ej. tren superior Walk + Wave)
    const AnimationClip* overlayClip{nullptr};
    float overlayPlaybackTime{0.0f};
    float overlayWeight{0.0f};
    uint32_t overlayJointMask{0u};
    bool overlayLooping{true};

    // Blend Space 1D continuo parametrizado (Cap. 12.7)
    BlendSpace1D blendSpace1D{};

    // Blend Space 2D bilineal (GEA 4a Ed. Cap. 13.6)
    BlendSpace2D blendSpace2D{};

    // Action State Machine declarativa Zero-Alloc (GEA 4a Ed. Cap. 13.10)
    AnimationStateMachine stateMachine{};

    // Capa aditiva diferencial en espacio SQT (Cap. 12.6)
    const AnimationClip* additiveClip{nullptr};
    const AnimationClip* additiveRefClip{nullptr};
    float additivePlaybackTime{0.0f};
    float additiveRefTime{0.0f};
    float additiveWeight{0.0f};
    uint32_t additiveJointMask{0xFFFFFFFFu};
    bool additiveLooping{true};

    constexpr AnimatorComponent() noexcept = default;

    explicit AnimatorComponent(const AnimationClip* clip, bool play = true, float speed = 1.0f) noexcept
        : currentClip(clip), playbackTime(0.0f), playbackSpeed(speed),
          isPlaying(play), isLooping(clip ? clip->isLooping : true) {}

    void Play(const AnimationClip* clip, bool loop = true) noexcept {
        currentClip = clip;
        playbackTime = 0.0f;
        isPlaying = true;
        isLooping = loop;
        nextClip = nullptr;
        nextPlaybackTime = 0.0f;
        crossFadeDuration = 0.0f;
        crossFadeElapsed = 0.0f;
        blendSpace1D.enabled = false;
        blendSpace2D.enabled = false;
        stateMachine.enabled = false;
    }

    /**
     * @brief Inicia una transición suave (Cross-Fade en espacio SQT) hacia `clip`.
     */
    void CrossFadeTo(const AnimationClip* clip, float duration = 0.28f, bool loop = true) noexcept {
        if (!clip) return;
        if (!currentClip || duration <= 0.001f) {
            const bool keepAsm = stateMachine.enabled;
            Play(clip, loop);
            stateMachine.enabled = keepAsm;
            return;
        }
        if (clip == currentClip && nextClip == nullptr) {
            isLooping = loop;
            isPlaying = true;
            return;
        }
        if (clip == nextClip) {
            return;
        }
        blendSpace1D.enabled = false;
        blendSpace2D.enabled = false;
        nextClip = clip;
        nextPlaybackTime = 0.0f;
        crossFadeDuration = duration;
        crossFadeElapsed = 0.0f;
        nextIsLooping = loop;
        isPlaying = true;
    }

    [[nodiscard]] bool IsCrossFading() const noexcept {
        return (nextClip != nullptr) && (crossFadeDuration > 0.0f);
    }

    [[nodiscard]] float GetCrossFadeAlpha() const noexcept {
        if (!IsCrossFading()) return 0.0f;
        const float t = std::clamp(crossFadeElapsed / crossFadeDuration, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void SetOverlayLayer(const AnimationClip* clip, uint32_t jointMask, float weight = 1.0f, bool loop = true) noexcept {
        overlayClip = clip;
        overlayJointMask = jointMask;
        overlayWeight = std::clamp(weight, 0.0f, 1.0f);
        overlayLooping = loop;
        overlayPlaybackTime = 0.0f;
    }

    void ClearOverlayLayer() noexcept {
        overlayClip = nullptr;
        overlayJointMask = 0u;
        overlayWeight = 0.0f;
        overlayPlaybackTime = 0.0f;
    }

    void SetBlendSpace1D(const AnimationClip* lowClip,
                         const AnimationClip* midClip,
                         const AnimationClip* highClip,
                         float midThreshold = 0.5f,
                         bool enablePhaseSync = true) noexcept {
        blendSpace1D.Configure(lowClip, midClip, highClip, midThreshold, enablePhaseSync);
        blendSpace2D.enabled = false;
        stateMachine.enabled = false;
        isPlaying = true;
        nextClip = nullptr;
        nextPlaybackTime = 0.0f;
        crossFadeDuration = 0.0f;
        crossFadeElapsed = 0.0f;
    }

    void SetBlendSpaceParameter(float u) noexcept {
        blendSpace1D.SetParameter(u);
    }

    void ClearBlendSpace1D() noexcept {
        blendSpace1D.Clear();
    }

    void SetBlendSpace2D(const AnimationClip* c00,
                         const AnimationClip* c10,
                         const AnimationClip* c01,
                         const AnimationClip* c11,
                         float minX = -1.0f,
                         float maxX = 1.0f,
                         float minY = 0.0f,
                         float maxY = 1.0f,
                         bool enablePhaseSync = true) noexcept {
        blendSpace2D.Configure(c00, c10, c01, c11, minX, maxX, minY, maxY, enablePhaseSync);
        blendSpace1D.enabled = false;
        stateMachine.enabled = false;
        isPlaying = true;
        nextClip = nullptr;
        nextPlaybackTime = 0.0f;
        crossFadeDuration = 0.0f;
        crossFadeElapsed = 0.0f;
    }

    void SetBlendSpace2DParameters(float x, float y) noexcept {
        blendSpace2D.SetParameters(x, y);
    }

    void ClearBlendSpace2D() noexcept {
        blendSpace2D.Clear();
    }

    bool EnableStateMachine(uint8_t initialState = 0u) noexcept {
        if (!stateMachine.SetInitialState(initialState)) return false;
        const ASMState& st = stateMachine.states[initialState];
        stateMachine.enabled = true;
        blendSpace1D.enabled = false;
        blendSpace2D.enabled = false;
        currentClip = st.clip;
        playbackTime = 0.0f;
        playbackSpeed = st.speed;
        isLooping = st.loop;
        isPlaying = true;
        nextClip = nullptr;
        nextPlaybackTime = 0.0f;
        crossFadeDuration = 0.0f;
        crossFadeElapsed = 0.0f;
        return true;
    }

    void DisableStateMachine() noexcept {
        stateMachine.enabled = false;
    }

    void SetAdditiveLayer(const AnimationClip* clip,
                          const AnimationClip* refClip = nullptr,
                          float weight = 1.0f,
                          uint32_t jointMask = 0xFFFFFFFFu,
                          bool loop = true,
                          float refTime = 0.0f) noexcept {
        additiveClip = clip;
        additiveRefClip = refClip;
        additiveWeight = std::isfinite(weight) ? std::clamp(weight, 0.0f, 1.0f) : 0.0f;
        additiveJointMask = jointMask;
        additiveLooping = loop;
        additivePlaybackTime = 0.0f;
        additiveRefTime = std::isfinite(refTime) ? std::max(0.0f, refTime) : 0.0f;
    }

    void SetAdditiveWeight(float weight) noexcept {
        if (std::isfinite(weight)) {
            additiveWeight = std::clamp(weight, 0.0f, 1.0f);
        }
    }

    void ClearAdditiveLayer() noexcept {
        additiveClip = nullptr;
        additiveRefClip = nullptr;
        additivePlaybackTime = 0.0f;
        additiveRefTime = 0.0f;
        additiveWeight = 0.0f;
        additiveJointMask = 0xFFFFFFFFu;
        additiveLooping = true;
    }

    void Pause() noexcept {
        isPlaying = false;
    }

    void Resume() noexcept {
        isPlaying = true;
    }
};

} // namespace Neleo
