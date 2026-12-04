#pragma once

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
    static constexpr uint32_t MAX_SAMPLES = 3u;

    const AnimationClip* clips[MAX_SAMPLES]{nullptr, nullptr, nullptr};
    float thresholds[MAX_SAMPLES]{0.0f, 0.5f, 1.0f};
    float parameter{0.0f};
    float normalizedPhase{0.0f};
    bool enabled{false};
    bool syncPhase{true};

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

    void SetParameter(float u) noexcept {
        if (std::isfinite(u)) {
            parameter = std::clamp(u, 0.0f, 1.0f);
        }
    }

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

    [[nodiscard]] bool IsActive() const noexcept {
        return enabled && (clips[0] != nullptr);
    }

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
    }

    /**
     * @brief Inicia una transición suave (Cross-Fade en espacio SQT) hacia `clip`.
     */
    void CrossFadeTo(const AnimationClip* clip, float duration = 0.28f, bool loop = true) noexcept {
        if (!clip) return;
        if (!currentClip || duration <= 0.001f) {
            Play(clip, loop);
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
