#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/IKSystem.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

void AnimationSystem::Update(ECSWorld& world, float dt) {
    if (!std::isfinite(dt) || dt < 0.0f) return;

    world.ForEach<AnimatorComponent, SkeletalMeshComponent>(
        [dt](Entity /*e*/, AnimatorComponent& anim, SkeletalMeshComponent& skelMesh) {
            if (!skelMesh.IsValid() || skelMesh.jointCount == 0) return;

            const uint32_t jointCount = std::min(skelMesh.jointCount, MAX_SKELETON_JOINTS);
            bool hasBasePose = false;

            // 0. Action State Machine declarativa (GEA 4a Ed. Cap. 13.10)
            if (anim.stateMachine.IsActive()) {
                if (!anim.currentClip) {
                    const ASMState& st = anim.stateMachine.states[anim.stateMachine.GetCurrentState()];
                    anim.currentClip = st.clip;
                    anim.isLooping = st.loop;
                    anim.playbackSpeed = st.speed;
                    anim.playbackTime = 0.0f;
                }

                const bool fading = anim.IsCrossFading();
                const AnimationClip* activeClip = fading ? anim.nextClip : anim.currentClip;
                const bool activeLoop = fading ? anim.nextIsLooping : anim.isLooping;
                const float baseTime = fading ? anim.nextPlaybackTime : anim.playbackTime;
                const float speed = std::isfinite(anim.playbackSpeed) ? anim.playbackSpeed : 1.0f;
                const float stepTime = baseTime + ((anim.isPlaying && dt > 0.0f) ? (dt * speed) : 0.0f);

                float normTime = 0.0f;
                if (activeClip && activeClip->duration > 1e-4f) {
                    const float dur = activeClip->duration;
                    if (activeLoop) {
                        normTime = std::fmod(std::max(0.0f, stepTime), dur) / dur;
                    } else {
                        normTime = std::clamp(stepTime / dur, 0.0f, 1.0f);
                    }
                }

                uint8_t nextState = 0u;
                float fadeDur = 0.0f;
                bool nextLoop = true;
                float nextSpeed = 1.0f;
                if (anim.stateMachine.EvaluateTransition(normTime, nextState, fadeDur, nextLoop, nextSpeed)) {
                    const ASMState& nextSt = anim.stateMachine.states[nextState];
                    anim.CrossFadeTo(nextSt.clip, fadeDur, nextLoop);
                    anim.playbackSpeed = nextSpeed;
                }
            }

            // 1. Pose base SQT: Blend Space 2D (Cap. 13.6), Blend Space 1D (Cap. 12.7) o Clip + Cross-Fade
            if (anim.blendSpace2D.IsActive()) {
                float tx = 0.0f;
                float ty = 0.0f;
                float weights[BlendSpace2D::CORNER_COUNT]{};
                anim.blendSpace2D.ComputeWeights(tx, ty, weights);

                float blendedDur = 0.0f;
                for (uint32_t c = 0u; c < BlendSpace2D::CORNER_COUNT; ++c) {
                    const AnimationClip* cornerClip = anim.blendSpace2D.clips[c];
                    if (cornerClip && weights[c] > 1e-5f) {
                        const float dur = (cornerClip->duration > 1e-4f) ? cornerClip->duration : 1.0f;
                        blendedDur += weights[c] * dur;
                    }
                }
                if (blendedDur <= 1e-4f) blendedDur = 1.0f;

                if (anim.blendSpace2D.syncPhase && anim.isPlaying && dt > 0.0f) {
                    float nextPhase = anim.blendSpace2D.normalizedPhase + (dt * anim.playbackSpeed) / blendedDur;
                    nextPhase = std::fmod(nextPhase, 1.0f);
                    if (nextPhase < 0.0f) {
                        nextPhase += 1.0f;
                    }
                    anim.blendSpace2D.normalizedPhase = nextPhase;
                } else if (!anim.blendSpace2D.syncPhase && anim.isPlaying && dt > 0.0f) {
                    anim.playbackTime += dt * anim.playbackSpeed;
                }

                auto sampleCorner = [&](uint32_t idx, JointTransform* outPose) {
                    const AnimationClip* clip = anim.blendSpace2D.clips[idx];
                    if (!clip) return;
                    const float dur = (clip->duration > 1e-4f) ? clip->duration : 1.0f;
                    const float sampleTime = anim.blendSpace2D.syncPhase
                        ? (anim.blendSpace2D.normalizedPhase * dur)
                        : anim.playbackTime;
                    clip->SampleSQTPose(sampleTime, outPose, jointCount);
                };

                JointTransform row0Pose[MAX_SKELETON_JOINTS]{};
                JointTransform row1Pose[MAX_SKELETON_JOINTS]{};
                JointTransform tmpPose[MAX_SKELETON_JOINTS]{};

                const float row0Weight = weights[0] + weights[1];
                const bool hasRow0 = (row0Weight > 1e-5f);
                if (hasRow0) {
                    if (weights[0] > 1e-5f && weights[1] > 1e-5f) {
                        sampleCorner(0u, row0Pose);
                        sampleCorner(1u, tmpPose);
                        const float alpha0 = std::clamp(weights[1] / row0Weight, 0.0f, 1.0f);
                        for (uint32_t i = 0u; i < jointCount; ++i) {
                            row0Pose[i] = JointTransform::Blend(row0Pose[i], tmpPose[i], alpha0);
                        }
                    } else if (weights[0] > 1e-5f) {
                        sampleCorner(0u, row0Pose);
                    } else {
                        sampleCorner(1u, row0Pose);
                    }
                }

                const float row1Weight = weights[2] + weights[3];
                const bool hasRow1 = (row1Weight > 1e-5f);
                if (hasRow1) {
                    if (weights[2] > 1e-5f && weights[3] > 1e-5f) {
                        sampleCorner(2u, row1Pose);
                        sampleCorner(3u, tmpPose);
                        const float alpha1 = std::clamp(weights[3] / row1Weight, 0.0f, 1.0f);
                        for (uint32_t i = 0u; i < jointCount; ++i) {
                            row1Pose[i] = JointTransform::Blend(row1Pose[i], tmpPose[i], alpha1);
                        }
                    } else if (weights[2] > 1e-5f) {
                        sampleCorner(2u, row1Pose);
                    } else {
                        sampleCorner(3u, row1Pose);
                    }
                }

                if (hasRow0 && hasRow1) {
                    const float alphaY = std::clamp(row1Weight / (row0Weight + row1Weight), 0.0f, 1.0f);
                    for (uint32_t i = 0u; i < jointCount; ++i) {
                        skelMesh.localSQT[i] = JointTransform::Blend(row0Pose[i], row1Pose[i], alphaY);
                    }
                    hasBasePose = true;
                } else if (hasRow0) {
                    for (uint32_t i = 0u; i < jointCount; ++i) {
                        skelMesh.localSQT[i] = row0Pose[i];
                    }
                    hasBasePose = true;
                } else if (hasRow1) {
                    for (uint32_t i = 0u; i < jointCount; ++i) {
                        skelMesh.localSQT[i] = row1Pose[i];
                    }
                    hasBasePose = true;
                }
            } else if (anim.blendSpace1D.IsActive()) {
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
