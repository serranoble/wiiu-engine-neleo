#include "Core/ECS/Systems/MotionMatchingSystem.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/MotionMatchingComponent.hpp"

#include <cmath>

namespace Neleo {

void MotionMatchingSystem::Update(ECSWorld& world, float dt) noexcept {
    if (!std::isfinite(dt) || dt < 0.0f) return;

    world.ForEach<MotionMatchingComponent, AnimatorComponent>(
        [dt](Entity /*e*/, MotionMatchingComponent& mm, AnimatorComponent& anim) {
            if (!mm.enabled || !mm.database || !mm.database->IsNormalized()) return;

            mm.timeSinceSearch += dt;
            const bool forceSearch = (mm.currentEntryIndex == 0xFFFFFFFFu) || (anim.currentClip == nullptr);
            if (!forceSearch && mm.timeSinceSearch < mm.searchInterval) {
                return;
            }
            mm.timeSinceSearch = 0.0f;

            MotionPoseRef bestRef{};
            uint32_t bestIdx = 0xFFFFFFFFu;
            float bestCost = 0.0f;
            if (!mm.database->QueryBestMatch(mm.desiredQuery, mm.featureWeights, bestRef, &bestIdx, &bestCost)) {
                return;
            }

            const AnimationClip* targetClip = mm.database->GetClip(bestRef.clipIndex);
            if (!targetClip) return;

            if (!forceSearch && mm.currentEntryIndex < mm.database->GetFrameCount()) {
                if (bestIdx == mm.currentEntryIndex) {
                    mm.lastMatchCost = bestCost;
                    return;
                }
                const float currentCost = mm.database->EvaluateEntryCost(
                    mm.currentEntryIndex, mm.desiredQuery, mm.featureWeights);
                const float hysteresis = (std::isfinite(mm.minCostImprovement) && mm.minCostImprovement >= 0.0f)
                                             ? mm.minCostImprovement
                                             : 0.0f;
                if (bestCost + hysteresis >= currentCost) {
                    mm.lastMatchCost = currentCost;
                    return;
                }
            }

            mm.currentEntryIndex = bestIdx;
            mm.lastMatchCost = bestCost;
            anim.DisableStateMachine();

            const float safeBlend = (std::isfinite(mm.blendDuration) && mm.blendDuration >= 0.0f)
                                        ? mm.blendDuration
                                        : 0.18f;
            if (anim.currentClip == nullptr || safeBlend <= 0.001f) {
                anim.Play(targetClip, targetClip->isLooping);
                anim.playbackTime = bestRef.sampleTime;
            } else if (targetClip != anim.currentClip) {
                anim.CrossFadeTo(targetClip, safeBlend, targetClip->isLooping);
                if (anim.IsCrossFading()) {
                    anim.nextPlaybackTime = bestRef.sampleTime;
                }
            } else if (anim.IsCrossFading() || std::fabs(anim.playbackTime - bestRef.sampleTime) > 0.05f) {
                anim.Play(targetClip, targetClip->isLooping);
                anim.playbackTime = bestRef.sampleTime;
            }
        });
}

} // namespace Neleo
