#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/IKSystem.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

void AnimationSystem::Update(ECSWorld& world, float dt) {
    if (dt < 0.0f) return;

    world.ForEach<AnimatorComponent, SkeletalMeshComponent>(
        [dt](Entity /*e*/, AnimatorComponent& anim, SkeletalMeshComponent& skelMesh) {
            if (!skelMesh.IsValid() || skelMesh.jointCount == 0) return;

            const uint32_t jointCount = std::min(skelMesh.jointCount, MAX_SKELETON_JOINTS);
            bool hasBasePose = false;

            // 1. Pose base SQT: Blend Space 1D (Cap. 12.7) o Clip + Cross-Fade (Cap. 12.4)
            if (anim.blendSpace1D.IsActive()) {
                uint32_t idxA = 0u;
                uint32_t idxB = 0u;
                float alpha = 0.0f;
                anim.blendSpace1D.ResolveSegment(idxA, idxB, alpha);

                const AnimationClip* clipA = anim.blendSpace1D.clips[idxA];
                const AnimationClip* clipB = anim.blendSpace1D.clips[idxB];
                const float durA = (clipA && clipA->duration > 1e-4f) ? clipA->duration : 1.0f;
                const float durB = (clipB && clipB->duration > 1e-4f) ? clipB->duration : durA;
                const float blendedDur = (idxA != idxB) ? (durA * (1.0f - alpha) + durB * alpha) : durA;

                float timeA = anim.playbackTime;
                float timeB = anim.playbackTime;

                if (anim.blendSpace1D.syncPhase) {
                    if (anim.isPlaying && dt > 0.0f && blendedDur > 1e-4f) {
                        float nextPhase = anim.blendSpace1D.normalizedPhase + (dt * anim.playbackSpeed) / blendedDur;
                        nextPhase = std::fmod(nextPhase, 1.0f);
                        if (nextPhase < 0.0f) {
                            nextPhase += 1.0f;
                        }
                        anim.blendSpace1D.normalizedPhase = nextPhase;
                    }
                    timeA = anim.blendSpace1D.normalizedPhase * durA;
                    timeB = anim.blendSpace1D.normalizedPhase * durB;
                } else if (anim.isPlaying && dt > 0.0f) {
                    anim.playbackTime += dt * anim.playbackSpeed;
                    timeA = anim.playbackTime;
                    timeB = anim.playbackTime;
                }

                if (clipA) {
                    clipA->SampleSQTPose(timeA, skelMesh.localSQT, jointCount);
                    if (clipB && (idxB != idxA) && alpha > 0.0001f) {
                        JointTransform blendBSQT[MAX_SKELETON_JOINTS]{};
                        clipB->SampleSQTPose(timeB, blendBSQT, jointCount);
                        for (uint32_t i = 0; i < jointCount; ++i) {
                            skelMesh.localSQT[i] = JointTransform::Blend(skelMesh.localSQT[i], blendBSQT[i], alpha);
                        }
                    }
                    hasBasePose = true;
                }
            } else if (anim.currentClip) {
                if (anim.isPlaying && dt > 0.0f) {
                    anim.playbackTime += dt * anim.playbackSpeed;
                }
                anim.currentClip->SampleSQTPose(anim.playbackTime, skelMesh.localSQT, jointCount);

                // 2. Cross-Fade suave en espacio SQT (LERP traslación/escala + SLERP cuaternión)
                if (anim.IsCrossFading()) {
                    if (anim.isPlaying && dt > 0.0f) {
                        anim.nextPlaybackTime += dt * anim.playbackSpeed;
                        anim.crossFadeElapsed += dt;
                    }

                    JointTransform nextSQT[MAX_SKELETON_JOINTS]{};
                    anim.nextClip->SampleSQTPose(anim.nextPlaybackTime, nextSQT, jointCount);
                    const float alpha = anim.GetCrossFadeAlpha();

                    for (uint32_t i = 0; i < jointCount; ++i) {
                        skelMesh.localSQT[i] = JointTransform::Blend(skelMesh.localSQT[i], nextSQT[i], alpha);
                    }

                    if (anim.crossFadeElapsed >= anim.crossFadeDuration) {
                        anim.currentClip = anim.nextClip;
                        anim.playbackTime = anim.nextPlaybackTime;
                        anim.isLooping = anim.nextIsLooping;
                        anim.nextClip = nullptr;
                        anim.nextPlaybackTime = 0.0f;
                        anim.crossFadeDuration = 0.0f;
                        anim.crossFadeElapsed = 0.0f;
                    }
                }
                hasBasePose = true;
            }

            if (hasBasePose) {
                // 3. Capa parcial sustitutiva enmascarada (Partial-Body Layer Blending, ej. caminar + saludar)
                if (anim.overlayClip && anim.overlayWeight > 0.001f && anim.overlayJointMask != 0u) {
                    if (anim.isPlaying && dt > 0.0f) {
                        anim.overlayPlaybackTime += dt * anim.playbackSpeed;
                    }

                    JointTransform overlaySQT[MAX_SKELETON_JOINTS]{};
                    anim.overlayClip->SampleSQTPose(anim.overlayPlaybackTime, overlaySQT, jointCount);

                    static_assert(MAX_SKELETON_JOINTS <= 32, "overlayJointMask es bitmask de 32 bits");
                    for (uint32_t i = 0; i < jointCount && i < 32u; ++i) {
                        if ((anim.overlayJointMask & (1u << i)) != 0u) {
                            skelMesh.localSQT[i] = JointTransform::Blend(
                                skelMesh.localSQT[i], overlaySQT[i], anim.overlayWeight
                            );
                        }
                    }
                }

                // 3b. Capa Aditiva SQT (Cap. 12.6): base + w * (additive - ref)
                if (anim.additiveClip && anim.additiveWeight > 0.001f && anim.additiveJointMask != 0u) {
                    if (anim.isPlaying && dt > 0.0f) {
                        anim.additivePlaybackTime += dt * anim.playbackSpeed;
                        if (!anim.additiveLooping) {
                            anim.additivePlaybackTime = std::clamp(anim.additivePlaybackTime, 0.0f, anim.additiveClip->duration);
                        }
                    }

                    {
                        JointTransform additiveSQT[MAX_SKELETON_JOINTS]{};
                        JointTransform refSQT[MAX_SKELETON_JOINTS]{};
                        const float addSampleTime = anim.additiveLooping
                            ? anim.additivePlaybackTime
                            : std::clamp(anim.additivePlaybackTime, 0.0f, anim.additiveClip->duration);
                        anim.additiveClip->SampleSQTPose(addSampleTime, additiveSQT, jointCount);

                        const AnimationClip* refClip = anim.additiveRefClip ? anim.additiveRefClip : anim.additiveClip;
                        refClip->SampleSQTPose(anim.additiveRefTime, refSQT, jointCount);

                        static_assert(MAX_SKELETON_JOINTS <= 32, "additiveJointMask es bitmask de 32 bits");
                        for (uint32_t i = 0; i < jointCount && i < 32u; ++i) {
                            if ((anim.additiveJointMask & (1u << i)) != 0u) {
                                skelMesh.localSQT[i] = JointTransform::ApplyAdditive(
                                    skelMesh.localSQT[i], refSQT[i], additiveSQT[i], anim.additiveWeight
                                );
                            }
                        }
                    }
                }

                // 4. Convertir pose SQT mezclada a matrices locales 4x4
                for (uint32_t i = 0; i < jointCount; ++i) {
                    skelMesh.localPoses[i] = skelMesh.localSQT[i].ToMatrix();
                }
            }

            // 5. Resolver pose global y paleta de skinning mediante forward loop O(N) lineal
            skelMesh.RecomputeWorldAndSkinningMatrices();
        });

    // 6. Post-proceso de Cinemática Inversa (Two-Bone IK, Look-At IK, FABRIK)
    IKSystem::Update(world, dt);
}

} // namespace Neleo
