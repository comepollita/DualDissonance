#pragma once

#include "AntiAliasFilter.h"
#include "GainNormalizer.h"
#include "PitchShifterVoice.h"
#include "TempoSync.h"
#include "UnipolarLFO.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dd::dsp
{

struct DissonanceParams
{
    double downMix = 1.0;        // [0, 1]
    double upMix = 1.0;          // [0, 1]
    double masterMix = 0.5;      // [0, 1]

    double downPitchCents = -200.0; // [-400, 0]
    double upPitchCents = 200.0;    // [0, +400]

    double downAmount = 0.0;     // [0, 1]
    double upAmount = 0.0;       // [0, 1]

    bool downSyncMode = false;   // false = Free Hz, true = DAW Sync
    bool upSyncMode = false;

    double downRateHz = 1.5;     // [0.05, 20.0]
    double upRateHz = 1.5;

    int downSyncIndex = kDefaultSyncIndex; // 0..17
    int upSyncIndex = kDefaultSyncIndex;

    bool alignDry = false;       // false = zero-latency DRY (tracking), true = delay-matched DRY

    double hostBpm = 120.0;      // Fallback 120 BPM when host unavailable
    bool hostPlaying = false;
    bool hasHostPPQ = false;
    double hostPpqPosition = 0.0;
};

// Pure C++20 real-time Dual Dissonance audio engine.
// Zero allocations during processBlock(). Mono and stereo compatible.
class DissonanceEngine
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate, int maxChannels, double windowMs = 32.0)
    {
        fs = std::max(sampleRate, 8000.0);
        channels = std::clamp(maxChannels, 1, kMaxChannels);

        downVoice.prepare(fs, channels, windowMs, false);
        upVoice.prepare(fs, channels, windowMs, true);

        downLfo.prepare(fs);
        upLfo.prepare(fs);

        // Allocate optional DRY alignment delay line (no allocation in audio callback)
        dryDelaySamples = downVoice.getAverageDelaySamples();
        std::size_t pow2 = 64;
        while (pow2 <= static_cast<std::size_t>(dryDelaySamples) + 16)
            pow2 <<= 1;
        dryMask = pow2 - 1;
        for (int ch = 0; ch < kMaxChannels; ++ch)
            dryDelayBuf[static_cast<std::size_t>(ch)].assign(pow2, 0.0f);
        dryWritePos = 0;

        // Smooth all continuous parameters over ~15 ms to prevent clicks/zipper noise
        downMixSmooth.prepare(fs, 0.015);
        upMixSmooth.prepare(fs, 0.015);
        masterMixSmooth.prepare(fs, 0.015);
        downPitchSmooth.prepare(fs, 0.020);
        upPitchSmooth.prepare(fs, 0.020);
        downAmountSmooth.prepare(fs, 0.015);
        upAmountSmooth.prepare(fs, 0.015);
        downRateSmooth.prepare(fs, 0.015);
        upRateSmooth.prepare(fs, 0.015);

        primed = false;
    }

    void reset() noexcept
    {
        downVoice.reset();
        upVoice.reset();
        downLfo.reset(0.0);
        upLfo.reset(0.0);
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            auto& b = dryDelayBuf[static_cast<std::size_t>(ch)];
            std::fill(b.begin(), b.end(), 0.0f);
        }
        dryWritePos = 0;
        primed = false;
    }

    int getReportedLatencySamples(bool alignDryEnabled) const noexcept
    {
        return alignDryEnabled ? dryDelaySamples : 0;
    }

    int getWetAverageDelaySamples() const noexcept
    {
        return dryDelaySamples;
    }

    // Processes an array of non-interleaved channel pointers in-place.
    void process(float* const* channelData, int numChannels, int numSamples, const DissonanceParams& p) noexcept
    {
        if (channelData == nullptr || numChannels <= 0 || numSamples <= 0)
            return;

        const int activeCh = std::clamp(numChannels, 1, channels);

        const double targetDownHz = p.downSyncMode
            ? syncIndexToHz(p.hostBpm, p.downSyncIndex)
            : std::clamp(p.downRateHz, 0.05, 20.0);

        const double targetUpHz = p.upSyncMode
            ? syncIndexToHz(p.hostBpm, p.upSyncIndex)
            : std::clamp(p.upRateHz, 0.05, 20.0);

        const double targetDownPitch = std::clamp(p.downPitchCents, -400.0, 0.0);
        const double targetUpPitch   = std::clamp(p.upPitchCents,    0.0, 400.0);

        if (!primed)
        {
            downMixSmooth.setImmediate(std::clamp(p.downMix, 0.0, 1.0));
            upMixSmooth.setImmediate(std::clamp(p.upMix, 0.0, 1.0));
            masterMixSmooth.setImmediate(std::clamp(p.masterMix, 0.0, 1.0));
            downPitchSmooth.setImmediate(targetDownPitch);
            upPitchSmooth.setImmediate(targetUpPitch);
            downAmountSmooth.setImmediate(std::clamp(p.downAmount, 0.0, 1.0));
            upAmountSmooth.setImmediate(std::clamp(p.upAmount, 0.0, 1.0));
            downRateSmooth.setImmediate(targetDownHz);
            upRateSmooth.setImmediate(targetUpHz);
            primed = true;
        }
        else
        {
            downMixSmooth.setTarget(std::clamp(p.downMix, 0.0, 1.0));
            upMixSmooth.setTarget(std::clamp(p.upMix, 0.0, 1.0));
            masterMixSmooth.setTarget(std::clamp(p.masterMix, 0.0, 1.0));
            downPitchSmooth.setTarget(targetDownPitch);
            upPitchSmooth.setTarget(targetUpPitch);
            downAmountSmooth.setTarget(std::clamp(p.downAmount, 0.0, 1.0));
            upAmountSmooth.setTarget(std::clamp(p.upAmount, 0.0, 1.0));
            downRateSmooth.setTarget(targetDownHz);
            upRateSmooth.setTarget(targetUpHz);
        }

        // Lock LFO phase to host musical timeline when playing in SYNC mode
        if (p.hostPlaying && p.hasHostPPQ)
        {
            if (p.downSyncMode)
                downLfo.syncToPPQ(p.hostPpqPosition, getSyncDivision(p.downSyncIndex).beatsPerCycle);
            if (p.upSyncMode)
                upLfo.syncToPPQ(p.hostPpqPosition, getSyncDivision(p.upSyncIndex).beatsPerCycle);
        }

        float lastDownCents = static_cast<float>(targetDownPitch);
        float lastUpCents   = static_cast<float>(targetUpPitch);
        float lastDownLfo   = 0.0f;
        float lastUpLfo     = 0.0f;

        float inFrame[kMaxChannels]   = { 0.0f, 0.0f };
        float downFrame[kMaxChannels] = { 0.0f, 0.0f };
        float upFrame[kMaxChannels]   = { 0.0f, 0.0f };

        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < activeCh; ++ch)
            {
                float s = channelData[ch][i];
                if (!std::isfinite(s))
                    s = 0.0f;
                inFrame[ch] = s;
                dryDelayBuf[static_cast<std::size_t>(ch)][dryWritePos] = s;
            }

            const double dMix  = downMixSmooth.getNext();
            const double uMix  = upMixSmooth.getNext();
            const double mMix  = masterMixSmooth.getNext();
            const double dBase = downPitchSmooth.getNext();
            const double uBase = upPitchSmooth.getNext();
            const double dAmt  = downAmountSmooth.getNext();
            const double uAmt  = upAmountSmooth.getNext();
            const double dHz   = downRateSmooth.getNext();
            const double uHz   = upRateSmooth.getNext();

            const double dU = downLfo.advance(dHz);
            const double uU = upLfo.advance(uHz);

            const double dEffCents = UnipolarLFO::computeEffectiveCents(dBase, dAmt, dU);
            const double uEffCents = UnipolarLFO::computeEffectiveCents(uBase, uAmt, uU);

            downVoice.processFrame(inFrame, downFrame, activeCh, dEffCents);
            upVoice.processFrame(inFrame, upFrame, activeCh, uEffCents);

            const MixGains g = computeNormalizedGains(dMix, uMix, mMix);
            const std::size_t dryReadPos = (dryWritePos - static_cast<std::size_t>(dryDelaySamples)) & dryMask;

            for (int ch = 0; ch < activeCh; ++ch)
            {
                const float drySample = p.alignDry
                    ? dryDelayBuf[static_cast<std::size_t>(ch)][dryReadPos]
                    : inFrame[ch];

                float y = g.dry * drySample + g.down * downFrame[ch] + g.up * upFrame[ch];
                if (!std::isfinite(y) || std::abs(y) < 1.0e-20f)
                    y = 0.0f;
                channelData[ch][i] = y;
            }

            dryWritePos = (dryWritePos + 1) & dryMask;

            lastDownCents = static_cast<float>(dEffCents);
            lastUpCents   = static_cast<float>(uEffCents);
            lastDownLfo   = static_cast<float>(dU);
            lastUpLfo     = static_cast<float>(uU);
        }

        currentDownCents.store(lastDownCents, std::memory_order_relaxed);
        currentUpCents.store(lastUpCents, std::memory_order_relaxed);
        currentDownLfo.store(lastDownLfo, std::memory_order_relaxed);
        currentUpLfo.store(lastUpLfo, std::memory_order_relaxed);
    }

    float getCurrentDownCents() const noexcept { return currentDownCents.load(std::memory_order_relaxed); }
    float getCurrentUpCents() const noexcept   { return currentUpCents.load(std::memory_order_relaxed); }
    float getCurrentDownLfo() const noexcept   { return currentDownLfo.load(std::memory_order_relaxed); }
    float getCurrentUpLfo() const noexcept     { return currentUpLfo.load(std::memory_order_relaxed); }

private:
    double fs = 48000.0;
    int channels = 2;
    bool primed = false;

    PitchShifterVoice downVoice;
    PitchShifterVoice upVoice;
    UnipolarLFO downLfo;
    UnipolarLFO upLfo;

    int dryDelaySamples = 768;
    std::size_t dryMask = 1023;
    std::size_t dryWritePos = 0;
    std::array<std::vector<float>, kMaxChannels> dryDelayBuf {};

    LinearRamp downMixSmooth, upMixSmooth, masterMixSmooth;
    LinearRamp downPitchSmooth, upPitchSmooth;
    LinearRamp downAmountSmooth, upAmountSmooth;
    LinearRamp downRateSmooth, upRateSmooth;

    std::atomic<float> currentDownCents { -200.0f };
    std::atomic<float> currentUpCents   {  200.0f };
    std::atomic<float> currentDownLfo   {    0.0f };
    std::atomic<float> currentUpLfo     {    0.0f };
};

} // namespace dd::dsp
