#pragma once

/**
 * @file AnimatorComponent.hpp
 * @ingroup engine_core
 * @brief Componente de animación esquelética con máquina de estados, BlendSpace 1D y transiciones Zero-Alloc.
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

    /**
     * @brief Establece el parámetro de mezcla normalizado `u` en `[0, 1]`.
     * @param u Parámetro de mezcla normalizado.
     */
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

    /**
     * @brief Indica si el BlendSpace1D está habilitado y tiene al menos un clip válido.
     * @return true si está activo y tiene un clip válido.
     */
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
 * @brief Descriptor POD Zero-Alloc de Blend Space 2D bilineal (4 esquinas).
 *
 * Esquinas: 0=(minX,minY), 1=(maxX,minY), 2=(minX,maxY), 3=(maxX,maxY).
 */
struct BlendSpace2D {
    static constexpr uint32_t CORNER_COUNT = 4u; ///< Número de esquinas del espacio bilineal 2D.

    const AnimationClip* clips[CORNER_COUNT]{nullptr, nullptr, nullptr, nullptr}; ///< Clips en las 4 esquinas.
    float minX{-1.0f};            ///< Límite inferior del parámetro X.
    float maxX{1.0f};             ///< Límite superior del parámetro X.
    float minY{0.0f};             ///< Límite inferior del parámetro Y.
    float maxY{1.0f};             ///< Límite superior del parámetro Y.
    float paramX{0.0f};           ///< Valor actual del parámetro X.
    float paramY{0.0f};           ///< Valor actual del parámetro Y.
    float normalizedPhase{0.0f};  ///< Fase normalizada sincronizada entre clips.
    bool enabled{false};          ///< true si el BlendSpace2D está activo.
    bool syncPhase{true};         ///< true para sincronizar la fase entre las 4 esquinas.

    /**
     * @brief Configura las 4 esquinas y los rangos del espacio de mezcla 2D.
     * @param c00 Clip en la esquina (minX, minY).
     * @param c10 Clip en la esquina (maxX, minY).
     * @param c01 Clip en la esquina (minX, maxY).
     * @param c11 Clip en la esquina (maxX, maxY).
     * @param inMinX Mínimo del eje X.
     * @param inMaxX Máximo del eje X.
     * @param inMinY Mínimo del eje Y.
     * @param inMaxY Máximo del eje Y.
     * @param enablePhaseSync Activa sincronización de fase.
     */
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

    /**
     * @brief Establece los parámetros (X, Y) acotados al rango configurado.
     * @param x Coordenada X deseada.
     * @param y Coordenada Y deseada.
     */
    void SetParameters(float x, float y) noexcept {
        if (std::isfinite(x)) {
            paramX = std::clamp(x, minX, maxX);
        }
        if (std::isfinite(y)) {
            paramY = std::clamp(y, minY, maxY);
        }
    }

    /** @brief Reinicia el BlendSpace2D y desactiva sus clips. */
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

    /**
     * @brief Indica si el BlendSpace2D está habilitado y tiene al menos un clip válido.
     * @return true si está activo.
     */
    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && (clips[0] != nullptr || clips[1] != nullptr || clips[2] != nullptr || clips[3] != nullptr);
    }

    /**
     * @brief Calcula los pesos bilineales normalizados de las 4 esquinas.
     * @param[out] outTx Parámetro normalizado en X [0, 1].
     * @param[out] outTy Parámetro normalizado en Y [0, 1].
     * @param[out] outWeights Arreglo de 4 pesos normalizados.
     */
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
    Float = 0, ///< Parámetro numérico flotante.
    Bool,      ///< Parámetro booleano.
    Trigger    ///< Disparador booleano consumible al activar una transición.
};

/**
 * @brief Operadores de condición para transiciones de Action State Machine.
 */
enum class ASMCompareOp : uint8_t {
    Greater = 0,  ///< Verdadero si floatValue > threshold.
    GreaterEqual, ///< Verdadero si floatValue >= threshold.
    Less,         ///< Verdadero si floatValue < threshold.
    LessEqual,    ///< Verdadero si floatValue <= threshold.
    BoolTrue,     ///< Verdadero si boolValue == true.
    BoolFalse,    ///< Verdadero si boolValue == false.
    TriggerSet,   ///< Verdadero si el trigger está activo.
    Immediate     ///< Transición inmediata sin evaluar parámetro.
};

/** @brief Estado individual dentro de AnimationStateMachine. */
struct ASMState {
    const AnimationClip* clip{nullptr}; ///< Clip de animación asociado al estado.
    float speed{1.0f};                  ///< Multiplicador de velocidad de reproducción.
    uint32_t nameHash{0u};              ///< Hash opcional del nombre del estado.
    bool loop{true};                    ///< true si el clip se reproduce en bucle.
    bool valid{false};                  ///< true si la ranura está ocupada por un estado válido.
};

/** @brief Parámetro de control evaluado por las transiciones de AnimationStateMachine. */
struct ASMParam {
    uint32_t nameHash{0u};                     ///< Hash opcional del nombre del parámetro.
    float floatValue{0.0f};                    ///< Valor actual cuando type == Float.
    ASMParamType type{ASMParamType::Float};    ///< Tipo de parámetro.
    bool boolValue{false};                     ///< Valor actual cuando type == Bool o Trigger.
    bool valid{false};                         ///< true si la ranura está registrada.
};

/** @brief Regla de transición entre estados de AnimationStateMachine. */
struct ASMTransition {
    uint8_t fromState{0u};                   ///< Índice del estado origen.
    uint8_t toState{0u};                     ///< Índice del estado destino.
    uint8_t paramIndex{0u};                  ///< Índice del parámetro a evaluar.
    ASMCompareOp op{ASMCompareOp::Immediate}; ///< Operador de comparación.
    float threshold{0.0f};                   ///< Umbral numérico para comparaciones Float.
    float crossFadeDuration{0.2f};           ///< Duración del cross-fade en segundos.
    float minNormalizedExitTime{0.0f};       ///< Tiempo normalizado mínimo en el estado origen para salir.
    bool allowAnyState{false};               ///< true si puede dispararse desde cualquier estado.
    bool consumeTrigger{true};               ///< true para consumir el trigger al disparar la transición.
    bool valid{false};                       ///< true si la transición está activa.
};

/**
 * @brief Action State Machine estática Zero-Alloc (hasta 16 estados y 32 transiciones).
 */
struct AnimationStateMachine {
    static constexpr uint32_t MAX_STATES = 16u;      ///< Máximo de estados soportados.
    static constexpr uint32_t MAX_TRANSITIONS = 32u; ///< Máximo de transiciones soportadas.
    static constexpr uint32_t MAX_PARAMS = 16u;      ///< Máximo de parámetros soportados.

    ASMState states[MAX_STATES]{};                ///< Arreglo fijo de estados.
    ASMTransition transitions[MAX_TRANSITIONS]{}; ///< Arreglo fijo de transiciones.
    ASMParam params[MAX_PARAMS]{};                ///< Arreglo fijo de parámetros.
    uint8_t stateCount{0u};                       ///< Número de estados registrados.
    uint8_t transitionCount{0u};                  ///< Número de transiciones registradas.
    uint8_t paramCount{0u};                       ///< Número de parámetros registrados.
    uint8_t currentState{0u};                     ///< Índice del estado actualmente activo.
    bool enabled{false};                          ///< true si la máquina de estados está habilitada.

    /** @brief Reinicia estados, transiciones y parámetros de la máquina de estados. */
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

    /**
     * @brief Añade un estado a la máquina de estados.
     * @param clip Clip de animación asociado.
     * @param loop true para reproducción en bucle.
     * @param speed Multiplicador de velocidad.
     * @param nameHash Hash opcional del nombre del estado.
     * @return Índice del estado o 0xFF si está llena o el clip es nulo.
     */
    [[nodiscard]] uint8_t AddState(const AnimationClip* clip,
                                   bool loop = true,
                                   float speed = 1.0f,
                                   uint32_t nameHash = 0u) noexcept {
        if (!clip || stateCount >= MAX_STATES) return 0xFFu;
        const uint8_t idx = stateCount++;
        states[idx] = ASMState{clip, std::isfinite(speed) ? speed : 1.0f, nameHash, loop, true};
        return idx;
    }

    /**
     * @brief Registra un parámetro de control en la máquina de estados.
     * @param type Tipo de parámetro.
     * @param nameHash Hash opcional del nombre.
     * @return Índice del parámetro o 0xFF si está llena.
     */
    [[nodiscard]] uint8_t AddParam(ASMParamType type, uint32_t nameHash = 0u) noexcept {
        if (paramCount >= MAX_PARAMS) return 0xFFu;
        const uint8_t idx = paramCount++;
        params[idx] = ASMParam{nameHash, 0.0f, type, false, true};
        return idx;
    }

    /**
     * @brief Asigna un valor flotante a un parámetro de tipo Float.
     * @param idx Índice del parámetro.
     * @param value Nuevo valor finito.
     * @return true si se asignó correctamente; false en caso contrario.
     */
    bool SetFloat(uint8_t idx, float value) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Float) return false;
        if (!std::isfinite(value)) return false;
        params[idx].floatValue = value;
        return true;
    }

    /**
     * @brief Asigna un valor booleano a un parámetro de tipo Bool.
     * @param idx Índice del parámetro.
     * @param value Nuevo valor booleano.
     * @return true si se asignó correctamente; false en caso contrario.
     */
    bool SetBool(uint8_t idx, bool value) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Bool) return false;
        params[idx].boolValue = value;
        return true;
    }

    /**
     * @brief Activa un parámetro de tipo Trigger.
     * @param idx Índice del parámetro.
     * @return true si se activó correctamente; false en caso contrario.
     */
    bool SetTrigger(uint8_t idx) noexcept {
        if (idx >= paramCount || !params[idx].valid || params[idx].type != ASMParamType::Trigger) return false;
        params[idx].boolValue = true;
        return true;
    }

    /**
     * @brief Registra una transición entre estados.
     * @param fromState Estado origen.
     * @param toState Estado destino.
     * @param paramIndex Índice del parámetro a evaluar.
     * @param op Operador de comparación.
     * @param threshold Umbral numérico para comparaciones Float.
     * @param crossFadeDuration Duración del cross-fade en segundos.
     * @param minNormalizedExitTime Tiempo normalizado mínimo en el estado origen.
     * @param allowAnyState true para permitir transición desde cualquier estado.
     * @param consumeTrigger true para consumir el trigger al disparar.
     * @return true si la transición se registró; false si excede capacidad o hay índices inválidos.
     */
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

    /**
     * @brief Establece el estado inicial de la máquina de estados.
     * @param stateIdx Índice del estado inicial.
     * @return true si el índice es válido; false en caso contrario.
     */
    bool SetInitialState(uint8_t stateIdx) noexcept {
        if (stateIdx >= stateCount || !states[stateIdx].valid) return false;
        currentState = stateIdx;
        return true;
    }

    /**
     * @brief Indica si la máquina de estados está habilitada y su estado actual es válido.
     * @return true si la máquina de estados está activa.
     */
    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && currentState < stateCount && states[currentState].valid && states[currentState].clip != nullptr;
    }

    /**
     * @brief Retorna el índice del estado actualmente activo.
     * @return Índice del estado activo.
     */
    [[nodiscard]] uint8_t GetCurrentState() const noexcept {
        return currentState;
    }

    /**
     * @brief Evalúa las transiciones salientes del estado actual y aplica la primera que coincida.
     * @param currentNormalizedTime Tiempo normalizado actual en el estado origen.
     * @param[out] outNextState Índice del nuevo estado si hubo transición.
     * @param[out] outCrossFadeDuration Duración del cross-fade.
     * @param[out] outLoop Indica si el nuevo estado se reproduce en bucle.
     * @param[out] outSpeed Velocidad de reproducción del nuevo estado.
     * @return true si se disparó una transición; false en caso contrario.
     */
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
 * @brief Componente ECS de controlador y reproductor de animación.
 * 
 * Gestiona el clip activo, cross-fade blending SQT, capas parciales
 * mediante máscara de huesos de 32 bits, Additive Pose Blending,
 * Blend Space 1D/2D y Action State Machine sin alocaciones dinámicas en tiempo real.
 */
struct AnimatorComponent {
    const AnimationClip* currentClip{nullptr}; ///< Clip de animación principal activo.
    float playbackTime{0.0f};                  ///< Tiempo de reproducción actual en segundos.
    float playbackSpeed{1.0f};                 ///< Multiplicador de velocidad de reproducción.
    bool isPlaying{true};                      ///< true si el reproductor está avanzando.
    bool isLooping{true};                      ///< true si el clip principal se repite en bucle.

    const AnimationClip* nextClip{nullptr};    ///< Clip destino durante una transición Cross-Fade.
    float nextPlaybackTime{0.0f};              ///< Tiempo de reproducción del clip destino.
    float crossFadeDuration{0.0f};             ///< Duración total del Cross-Fade en segundos.
    float crossFadeElapsed{0.0f};              ///< Tiempo transcurrido del Cross-Fade en segundos.
    bool nextIsLooping{true};                  ///< true si el clip destino se reproduce en bucle.

    const AnimationClip* overlayClip{nullptr}; ///< Clip de capa parcial sustitutiva por máscara.
    float overlayPlaybackTime{0.0f};           ///< Tiempo de reproducción de la capa parcial.
    float overlayWeight{0.0f};                 ///< Peso de mezcla de la capa parcial [0.0, 1.0].
    uint32_t overlayJointMask{0u};             ///< Máscara de bits de huesos afectados por la capa parcial.
    bool overlayLooping{true};                 ///< true si la capa parcial se repite en bucle.

    BlendSpace1D blendSpace1D{};               ///< Espacio de mezcla continuo 1D.

    BlendSpace2D blendSpace2D{};               ///< Espacio de mezcla bilineal 2D.

    AnimationStateMachine stateMachine{};      ///< Máquina de estados declarativa Zero-Alloc.

    const AnimationClip* additiveClip{nullptr};    ///< Clip diferencial de la capa aditiva.
    const AnimationClip* additiveRefClip{nullptr}; ///< Clip de pose de referencia para la capa aditiva.
    float additivePlaybackTime{0.0f};              ///< Tiempo de reproducción del clip aditivo.
    float additiveRefTime{0.0f};                   ///< Tiempo de muestreo de la pose de referencia.
    float additiveWeight{0.0f};                    ///< Peso de la capa aditiva [0.0, 1.0].
    uint32_t additiveJointMask{0xFFFFFFFFu};       ///< Máscara de bits de huesos para la capa aditiva.
    bool additiveLooping{true};                    ///< true si el clip aditivo se repite en bucle.

    /** @brief Constructor por defecto. */
    constexpr AnimatorComponent() noexcept = default;

    /**
     * @brief Construye un animador inicializado con un clip.
     * @param clip Clip inicial.
     * @param play true para iniciar reproducción inmediatamente.
     * @param speed Multiplicador de velocidad.
     */
    explicit AnimatorComponent(const AnimationClip* clip, bool play = true, float speed = 1.0f) noexcept
        : currentClip(clip), playbackTime(0.0f), playbackSpeed(speed),
          isPlaying(play), isLooping(clip ? clip->isLooping : true) {}

    /**
     * @brief Reproduce inmediatamente un clip desactivando transiciones y blend spaces.
     * @param clip Clip de animación a reproducir.
     * @param loop true para reproducción en bucle.
     */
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
     * @param clip Clip destino.
     * @param duration Duración de la transición en segundos.
     * @param loop true para reproducir el clip destino en bucle.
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

    /**
     * @brief Indica si hay una transición Cross-Fade en curso.
     * @return true si hay una transición activa.
     */
    [[nodiscard]] bool IsCrossFading() const noexcept {
        return (nextClip != nullptr) && (crossFadeDuration > 0.0f);
    }

    /**
     * @brief Retorna el factor de mezcla suave (smoothstep) del Cross-Fade actual en [0, 1].
     * @return Factor de mezcla en [0, 1].
     */
    [[nodiscard]] float GetCrossFadeAlpha() const noexcept {
        if (!IsCrossFading()) return 0.0f;
        const float t = std::clamp(crossFadeElapsed / crossFadeDuration, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /**
     * @brief Configura una capa parcial sustitutiva filtrada por máscara de huesos.
     * @param clip Clip de la capa parcial.
     * @param jointMask Máscara de bits de articulaciones afectadas.
     * @param weight Peso de mezcla [0.0, 1.0].
     * @param loop true para reproducción en bucle.
     */
    void SetOverlayLayer(const AnimationClip* clip, uint32_t jointMask, float weight = 1.0f, bool loop = true) noexcept {
        overlayClip = clip;
        overlayJointMask = jointMask;
        overlayWeight = std::clamp(weight, 0.0f, 1.0f);
        overlayLooping = loop;
        overlayPlaybackTime = 0.0f;
    }

    /** @brief Desactiva y limpia la capa parcial sustitutiva. */
    void ClearOverlayLayer() noexcept {
        overlayClip = nullptr;
        overlayJointMask = 0u;
        overlayWeight = 0.0f;
        overlayPlaybackTime = 0.0f;
    }

    /**
     * @brief Activa y configura el BlendSpace1D desactivando BlendSpace2D y la máquina de estados.
     * @param lowClip Clip base (u = 0).
     * @param midClip Clip intermedio opcional.
     * @param highClip Clip superior (u = 1) opcional.
     * @param midThreshold Umbral normalizado para midClip.
     * @param enablePhaseSync Activa sincronización de fase.
     */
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

    /**
     * @brief Actualiza el parámetro normalizado del BlendSpace1D.
     * @param u Parámetro en [0.0, 1.0].
     */
    void SetBlendSpaceParameter(float u) noexcept {
        blendSpace1D.SetParameter(u);
    }

    /** @brief Desactiva y limpia el BlendSpace1D. */
    void ClearBlendSpace1D() noexcept {
        blendSpace1D.Clear();
    }

    /**
     * @brief Activa y configura el BlendSpace2D bilineal.
     * @param c00 Clip en (minX, minY).
     * @param c10 Clip en (maxX, minY).
     * @param c01 Clip en (minX, maxY).
     * @param c11 Clip en (maxX, maxY).
     * @param minX Mínimo del eje X.
     * @param maxX Máximo del eje X.
     * @param minY Mínimo del eje Y.
     * @param maxY Máximo del eje Y.
     * @param enablePhaseSync Activa sincronización de fase.
     */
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

    /**
     * @brief Actualiza los parámetros (X, Y) del BlendSpace2D.
     * @param x Coordenada X.
     * @param y Coordenada Y.
     */
    void SetBlendSpace2DParameters(float x, float y) noexcept {
        blendSpace2D.SetParameters(x, y);
    }

    /** @brief Desactiva y limpia el BlendSpace2D. */
    void ClearBlendSpace2D() noexcept {
        blendSpace2D.Clear();
    }

    /**
     * @brief Habilita la máquina de estados en el estado inicial indicado.
     * @param initialState Índice del estado inicial.
     * @return true si el estado inicial es válido; false en caso contrario.
     */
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

    /** @brief Deshabilita la evaluación de la máquina de estados. */
    void DisableStateMachine() noexcept {
        stateMachine.enabled = false;
    }

    /**
     * @brief Configura una capa aditiva diferencial en espacio SQT.
     * @param clip Clip aditivo.
     * @param refClip Clip de referencia (si es nullptr se usa la pose de reposo).
     * @param weight Peso de la capa aditiva [0.0, 1.0].
     * @param jointMask Máscara de bits de huesos afectados.
     * @param loop true para reproducción en bucle.
     * @param refTime Tiempo de muestreo en el clip de referencia.
     */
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

    /**
     * @brief Ajusta el peso de mezcla de la capa aditiva.
     * @param weight Nuevo peso en [0.0, 1.0].
     */
    void SetAdditiveWeight(float weight) noexcept {
        if (std::isfinite(weight)) {
            additiveWeight = std::clamp(weight, 0.0f, 1.0f);
        }
    }

    /** @brief Desactiva y limpia la capa aditiva. */
    void ClearAdditiveLayer() noexcept {
        additiveClip = nullptr;
        additiveRefClip = nullptr;
        additivePlaybackTime = 0.0f;
        additiveRefTime = 0.0f;
        additiveWeight = 0.0f;
        additiveJointMask = 0xFFFFFFFFu;
        additiveLooping = true;
    }

    /** @brief Pausa la reproducción de animación. */
    void Pause() noexcept {
        isPlaying = false;
    }

    /** @brief Reanuda la reproducción de animación. */
    void Resume() noexcept {
        isPlaying = true;
    }
};

} // namespace Neleo
