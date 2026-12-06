#include "Audio/AdaptiveMusicMixer.hpp"

#include <algorithm>
#include <cmath>

namespace Neleo {

void AdaptiveMusicMixer::Configure(uint32_t sampleRate, float bpm, uint32_t beatsPerBar) noexcept {
    const uint32_t safeRate = (sampleRate >= 8000u && sampleRate <= 192000u) ? sampleRate : 48000u;
    const float safeBpm = (std::isfinite(bpm) && bpm >= 20.0f && bpm <= 300.0f) ? bpm : 120.0f;
    const uint32_t safeBeatsPerBar = (beatsPerBar >= 1u && beatsPerBar <= 16u) ? beatsPerBar : 4u;

    const double spbDouble = (static_cast<double>(safeRate) * 60.0) / static_cast<double>(safeBpm);
    const uint32_t spb = static_cast<uint32_t>(std::max<long long>(1LL, std::llround(spbDouble)));
    const uint32_t spBar = spb * safeBeatsPerBar;

    m_sampleRate.store(safeRate, std::memory_order_release);
    m_samplesPerBeat.store(spb, std::memory_order_release);
    m_samplesPerBar.store(spBar, std::memory_order_release);
}

void AdaptiveMusicMixer::Reset() noexcept {
    m_playing.store(false, std::memory_order_release);
    m_cursor64 = 0ULL;
    m_publishedCursor32.store(0u, std::memory_order_release);
    m_publishedBeat.store(0u, std::memory_order_release);
    m_publishedBar.store(0u, std::memory_order_release);
    for (auto& slot : m_stems) {
        slot.bufferSeq.store(0u, std::memory_order_release);
        slot.sharedPcm = nullptr;
        slot.sharedFrameCount = 0u;

        slot.immSeq.store(0u, std::memory_order_release);
        slot.immGain = 0.0f;
        slot.immFadeStep = 1.0f;

        slot.quantSeq.store(0u, std::memory_order_release);
        slot.quantGain = 0.0f;
        slot.quantFadeStep = 1.0f;
        slot.quantMode = 0u;

        slot.observedGain.store(0.0f, std::memory_order_release);

        slot.currentGain = 0.0f;
        slot.targetGain = 0.0f;
        slot.fadeStepPerSample = 0.0f;
        slot.queuedMode = 0u;
        slot.queuedGain = 0.0f;
        slot.queuedFadeStep = 0.0f;
        slot.lastAppliedImmSeq = 0u;
        slot.lastAppliedQuantSeq = 0u;
    }
}

bool AdaptiveMusicMixer::SetStemBuffer(uint32_t stemIdx,
                                       const int16_t* stereoPcm,
                                       uint32_t frameCount,
                                       float initialGain) noexcept {
    if (stemIdx >= MAX_STEMS) return false;
    StemSlot& slot = m_stems[stemIdx];

    const bool valid = (stereoPcm != nullptr && frameCount > 0u);
    slot.bufferSeq.fetch_add(1u, std::memory_order_acq_rel);
    slot.sharedPcm = valid ? stereoPcm : nullptr;
    slot.sharedFrameCount = valid ? frameCount : 0u;
    slot.bufferSeq.fetch_add(1u, std::memory_order_release);

    SetStemGainImmediate(stemIdx, valid ? initialGain : 0.0f);
    return valid;
}

float AdaptiveMusicMixer::ComputeFadeStep(float fadeSeconds) const noexcept {
    if (!std::isfinite(fadeSeconds) || fadeSeconds <= 1e-4f) {
        return 1.0f;
    }
    const float rate = static_cast<float>(m_sampleRate.load(std::memory_order_acquire));
    const float totalSamples = std::max(1.0f, fadeSeconds * rate);
    return 1.0f / totalSamples;
}

void AdaptiveMusicMixer::SetStemGainImmediate(uint32_t stemIdx, float gain) noexcept {
    if (stemIdx >= MAX_STEMS) return;
    const float safeGain = std::isfinite(gain) ? std::clamp(gain, 0.0f, 1.5f) : 0.0f;

    StemSlot& slot = m_stems[stemIdx];
    slot.immSeq.fetch_add(1u, std::memory_order_acq_rel);
    slot.immGain = safeGain;
    slot.immFadeStep = 1.0f;
    slot.immSeq.fetch_add(1u, std::memory_order_release);

    if (!m_playing.load(std::memory_order_acquire)) {
        slot.observedGain.store(safeGain, std::memory_order_release);
    }
}

bool AdaptiveMusicMixer::QueueStemGainOnNextBeat(uint32_t stemIdx, float targetGain, float fadeSeconds) noexcept {
    if (stemIdx >= MAX_STEMS) return false;
    const float safeGain = std::isfinite(targetGain) ? std::clamp(targetGain, 0.0f, 1.5f) : 0.0f;
    const float fadeStep = ComputeFadeStep(fadeSeconds);

    StemSlot& slot = m_stems[stemIdx];
    slot.quantSeq.fetch_add(1u, std::memory_order_acq_rel);
    slot.quantGain = safeGain;
    slot.quantFadeStep = fadeStep;
    slot.quantMode = static_cast<uint8_t>(QuantizeMode::NextBeat);
    slot.quantSeq.fetch_add(1u, std::memory_order_release);
    return true;
}

bool AdaptiveMusicMixer::QueueStemGainOnNextBar(uint32_t stemIdx, float targetGain, float fadeSeconds) noexcept {
    if (stemIdx >= MAX_STEMS) return false;
    const float safeGain = std::isfinite(targetGain) ? std::clamp(targetGain, 0.0f, 1.5f) : 0.0f;
    const float fadeStep = ComputeFadeStep(fadeSeconds);

    StemSlot& slot = m_stems[stemIdx];
    slot.quantSeq.fetch_add(1u, std::memory_order_acq_rel);
    slot.quantGain = safeGain;
    slot.quantFadeStep = fadeStep;
    slot.quantMode = static_cast<uint8_t>(QuantizeMode::NextBar);
    slot.quantSeq.fetch_add(1u, std::memory_order_release);
    return true;
}

void AdaptiveMusicMixer::SetPlaying(bool playing) noexcept {
    m_playing.store(playing, std::memory_order_release);
}

void AdaptiveMusicMixer::MixAdditive(int16_t* outStereoInterleaved,
                                     uint32_t frameCount,
                                     float masterGain) noexcept {
    if (!outStereoInterleaved || frameCount == 0u) return;
    if (!m_playing.load(std::memory_order_acquire)) return;

    const float safeMaster = std::isfinite(masterGain) ? std::clamp(masterGain, 0.0f, 2.0f) : 1.0f;
    const uint32_t spb = std::max(1u, m_samplesPerBeat.load(std::memory_order_acquire));
    const uint32_t spBar = std::max(spb, m_samplesPerBar.load(std::memory_order_acquire));

    const int16_t* stemPtrs[MAX_STEMS]{};
    uint32_t stemFrames[MAX_STEMS]{};

    for (uint32_t s = 0u; s < MAX_STEMS; ++s) {
        StemSlot& slot = m_stems[s];

        // 1. Lectura lock-free protegida por seqlock de (pcm, frameCount)
        const uint32_t bSeq0 = slot.bufferSeq.load(std::memory_order_acquire);
        if ((bSeq0 & 1u) == 0u) {
            const int16_t* candidatePcm = slot.sharedPcm;
            const uint32_t candidateFrames = slot.sharedFrameCount;
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint32_t bSeq1 = slot.bufferSeq.load(std::memory_order_acquire);
            if (bSeq0 == bSeq1) {
                stemPtrs[s] = candidatePcm;
                stemFrames[s] = candidateFrames;
            }
        }

        // 2. Buzon seqlock inmediato (aplicado antes del buzon cuantizado)
        const uint32_t iSeq0 = slot.immSeq.load(std::memory_order_acquire);
        if ((iSeq0 & 1u) == 0u && iSeq0 != slot.lastAppliedImmSeq) {
            const float gain = slot.immGain;
            const float fade = slot.immFadeStep;
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint32_t iSeq1 = slot.immSeq.load(std::memory_order_acquire);
            if (iSeq0 == iSeq1) {
                slot.lastAppliedImmSeq = iSeq0;
                slot.targetGain = gain;
                slot.fadeStepPerSample = fade;
                if (fade >= 1.0f) {
                    slot.currentGain = gain;
                }
            }
        }

        // 3. Buzon seqlock cuantizado NextBeat / NextBar
        const uint32_t qSeq0 = slot.quantSeq.load(std::memory_order_acquire);
        if ((qSeq0 & 1u) == 0u && qSeq0 != slot.lastAppliedQuantSeq) {
            const uint8_t mode = slot.quantMode;
            const float gain = slot.quantGain;
            const float fade = slot.quantFadeStep;
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint32_t qSeq1 = slot.quantSeq.load(std::memory_order_acquire);
            if (qSeq0 == qSeq1) {
                slot.lastAppliedQuantSeq = qSeq0;
                if (mode == static_cast<uint8_t>(QuantizeMode::NextBeat) ||
                    mode == static_cast<uint8_t>(QuantizeMode::NextBar)) {
                    slot.queuedMode = mode;
                    slot.queuedGain = gain;
                    slot.queuedFadeStep = fade;
                }
            }
        }
    }

    uint64_t cursor = m_cursor64;
    for (uint32_t f = 0u; f < frameCount; ++f) {
        float accL = 0.0f;
        float accR = 0.0f;

        for (uint32_t s = 0u; s < MAX_STEMS; ++s) {
            StemSlot& slot = m_stems[s];
            const int16_t* pcm = stemPtrs[s];
            const uint32_t nFrames = stemFrames[s];

            if (slot.currentGain < slot.targetGain) {
                slot.currentGain = std::min(slot.targetGain, slot.currentGain + slot.fadeStepPerSample);
            } else if (slot.currentGain > slot.targetGain) {
                slot.currentGain = std::max(slot.targetGain, slot.currentGain - slot.fadeStepPerSample);
            }

            if (pcm && nFrames > 0u && slot.currentGain > 1e-5f) {
                const uint32_t idx = static_cast<uint32_t>(cursor % static_cast<uint64_t>(nFrames));
                const float g = slot.currentGain * safeMaster;
                accL += static_cast<float>(pcm[idx * 2u + 0u]) * g;
                accR += static_cast<float>(pcm[idx * 2u + 1u]) * g;
            }
        }

        const int32_t outL = static_cast<int32_t>(outStereoInterleaved[f * 2u + 0u]) + static_cast<int32_t>(accL);
        const int32_t outR = static_cast<int32_t>(outStereoInterleaved[f * 2u + 1u]) + static_cast<int32_t>(accR);
        outStereoInterleaved[f * 2u + 0u] = static_cast<int16_t>(std::clamp(outL, -32768, 32767));
        outStereoInterleaved[f * 2u + 1u] = static_cast<int16_t>(std::clamp(outR, -32768, 32767));

        ++cursor;
        const bool onBeatBoundary = ((cursor % static_cast<uint64_t>(spb)) == 0ULL);
        const bool onBarBoundary = ((cursor % static_cast<uint64_t>(spBar)) == 0ULL);

        if (onBeatBoundary || onBarBoundary) {
            for (uint32_t s = 0u; s < MAX_STEMS; ++s) {
                StemSlot& slot = m_stems[s];
                if ((slot.queuedMode == static_cast<uint8_t>(QuantizeMode::NextBeat) && onBeatBoundary) ||
                    (slot.queuedMode == static_cast<uint8_t>(QuantizeMode::NextBar) && onBarBoundary)) {
                    slot.targetGain = slot.queuedGain;
                    slot.fadeStepPerSample = slot.queuedFadeStep;
                    if (slot.fadeStepPerSample >= 1.0f) {
                        slot.currentGain = slot.targetGain;
                    }
                    slot.queuedMode = 0u;
                }
            }
        }
    }

    m_cursor64 = cursor;
    m_publishedCursor32.store(static_cast<uint32_t>(cursor), std::memory_order_release);
    m_publishedBeat.store(static_cast<uint32_t>(cursor / static_cast<uint64_t>(spb)), std::memory_order_release);
    m_publishedBar.store(static_cast<uint32_t>(cursor / static_cast<uint64_t>(spBar)), std::memory_order_release);
    for (uint32_t s = 0u; s < MAX_STEMS; ++s) {
        m_stems[s].observedGain.store(m_stems[s].currentGain, std::memory_order_release);
    }
}

float AdaptiveMusicMixer::GetStemCurrentGain(uint32_t stemIdx) const noexcept {
    if (stemIdx >= MAX_STEMS) return 0.0f;
    return m_stems[stemIdx].observedGain.load(std::memory_order_acquire);
}

} // namespace Neleo
