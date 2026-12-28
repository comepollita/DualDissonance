#pragma once

#include "AntiAliasFilter.h"
#include "UnipolarLFO.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dd::dsp
{

// Low-latency phase-aligned (SOLA / WSOLA-lite) time-domain pitch shifter voice.
// Designed specifically for electric guitar before high-gain distortion:
//  - Crisp pick attacks (no FFT pre-echo or metallic smearing)
//  - Correlation-aligned crossfades eliminate phase cancellation, hollowness, and warble
//  - Exact constant-sum raised-cosine crossfade between active tap and newly aligned tap
//  - 4-point cubic Hermite interpolation (C1 smooth, aliasing-resistant)
//  - Mono-summed alignment search keeps L/R stereo channels strictly phase-locked
//  - Gentle anti-aliasing LPF on upshift + DC blocker on output
//  - Zero heap allocations inside processFrame()
class PitchShifterVoice
{
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate, int numChannels, double maxSpanMs = 30.0, bool isUpshiftVoice = false)
    {
        fs = std::max(sampleRate, 8000.0);
        channels = std::clamp(numChannels, 1, kMaxChannels);
        applyUpshiftFilter = isUpshiftVoice;

        // Headroom parameters tuned for electric guitar down to ~70 Hz (low C#/D)
        safetyDelay = 6.0; // Margin for 4-point Hermite read + lookahead safety
        crossfadeSamples = std::clamp(static_cast<int>(std::round(fs * 0.008)), 64, 1024); // ~8 ms crossfade
        searchRangeSamples = std::clamp(static_cast<int>(std::round(fs * 0.015)), 128, 2048); // ~15 ms (~67 Hz full period)
        maxDelaySamples = std::max(
            safetyDelay + searchRangeSamples + fs * (maxSpanMs * 0.001),
            safetyDelay + searchRangeSamples + crossfadeSamples * 2.0 + 128.0);
        nominalMidDelay = safetyDelay + 0.5 * (maxDelaySamples - safetyDelay);

        // Template length for fast normalized cross-correlation (decimated by 2 for low CPU)
        templateSamples = std::clamp(static_cast<int>(std::round(fs * 0.006)), 64, 512);

        const std::size_t minSize = static_cast<std::size_t>(std::ceil(maxDelaySamples)) + templateSamples + 128;
        std::size_t pow2 = 512;
        while (pow2 < minSize)
            pow2 <<= 1;

        bufferSize = pow2;
        mask = pow2 - 1;

        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            delayBuffers[static_cast<std::size_t>(ch)].assign(bufferSize, 0.0f);
            lpfs[static_cast<std::size_t>(ch)].prepare(fs, 16500.0);
            dcBlockers[static_cast<std::size_t>(ch)].prepare(fs, 18.0);
        }

        writePos = 0;
        activeDelay = nominalMidDelay;
        outgoingDelay = nominalMidDelay;
        xfadePos = 0;
        xfadeActive = false;
    }

    void reset() noexcept
    {
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            auto& buf = delayBuffers[static_cast<std::size_t>(ch)];
            std::fill(buf.begin(), buf.end(), 0.0f);
            lpfs[static_cast<std::size_t>(ch)].reset();
            dcBlockers[static_cast<std::size_t>(ch)].reset();
        }
        writePos = 0;
        activeDelay = nominalMidDelay;
        outgoingDelay = nominalMidDelay;
        xfadePos = 0;
        xfadeActive = false;
    }

    int getAverageDelaySamples() const noexcept
    {
        return static_cast<int>(std::round(nominalMidDelay));
    }

    void processFrame(const float* inFrame, float* outFrame, int numCh, double effectiveCents) noexcept
    {
        const int activeCh = std::clamp(numCh, 1, channels);
        const double clampedCents = std::clamp(effectiveCents, -400.0, 400.0);
        const double ratio = std::exp2(clampedCents / 1200.0);

        // Write (optionally anti-alias filtered) input into ring buffer
        for (int ch = 0; ch < activeCh; ++ch)
        {
            float s = inFrame[ch];
            if (applyUpshiftFilter)
                s = lpfs[static_cast<std::size_t>(ch)].processSample(s);
            delayBuffers[static_cast<std::size_t>(ch)][writePos] = s;
        }

        // Delay rate of change for desired playback speed:
        //   ratio < 1 (downshift): read slower than write -> delay grows
        //   ratio > 1 (upshift):   read faster than write -> delay shrinks
        const double delayDelta = 1.0 - ratio;

        const double minTrigger = safetyDelay + static_cast<double>(crossfadeSamples) * 0.35 + 8.0;
        const double maxTrigger = maxDelaySamples - static_cast<double>(crossfadeSamples) * 0.35 - 8.0;

        // Trigger a phase-aligned splice before hitting buffer bounds
        if (!xfadeActive)
        {
            if (delayDelta > 0.0 && activeDelay >= maxTrigger)
            {
                // Jump back to a smaller delay aligned in phase with current position
                const double baseTarget = safetyDelay + 12.0;
                const double maxSearch = std::min(activeDelay - 64.0, baseTarget + searchRangeSamples);
                const double best = findAlignedDelay(activeDelay, baseTarget, maxSearch, activeCh);
                outgoingDelay = activeDelay;
                activeDelay = best;
                xfadePos = 0;
                xfadeActive = true;
            }
            else if (delayDelta < 0.0 && activeDelay <= minTrigger)
            {
                // Jump forward to a larger delay aligned in phase with current position
                const double maxTarget = maxDelaySamples - 12.0;
                const double minSearch = std::max(activeDelay + 64.0, maxTarget - searchRangeSamples);
                const double best = findAlignedDelay(activeDelay, minSearch, maxTarget, activeCh);
                outgoingDelay = activeDelay;
                activeDelay = best;
                xfadePos = 0;
                xfadeActive = true;
            }
        }

        if (xfadeActive)
        {
            const double t = static_cast<double>(xfadePos) / static_cast<double>(crossfadeSamples);
            // Exact constant-sum raised-cosine crossfade
            const float wIn = static_cast<float>(0.5 * (1.0 - std::cos(3.14159265358979323846 * t)));
            const float wOut = 1.0f - wIn;

            const double safeOut = std::clamp(outgoingDelay, 2.0, static_cast<double>(bufferSize - 4));
            const double safeIn  = std::clamp(activeDelay,   2.0, static_cast<double>(bufferSize - 4));

            for (int ch = 0; ch < activeCh; ++ch)
            {
                const auto& buf = delayBuffers[static_cast<std::size_t>(ch)];
                const float sOut = readHermite(buf, safeOut);
                const float sIn  = readHermite(buf, safeIn);
                outFrame[ch] = dcBlockers[static_cast<std::size_t>(ch)].processSample(wOut * sOut + wIn * sIn);
            }

            outgoingDelay += delayDelta;
            activeDelay   += delayDelta;
            ++xfadePos;
            if (xfadePos >= crossfadeSamples)
                xfadeActive = false;
        }
        else
        {
            const double safeDelay = std::clamp(activeDelay, 2.0, static_cast<double>(bufferSize - 4));
            for (int ch = 0; ch < activeCh; ++ch)
            {
                const auto& buf = delayBuffers[static_cast<std::size_t>(ch)];
                const float s = readHermite(buf, safeDelay);
                outFrame[ch] = dcBlockers[static_cast<std::size_t>(ch)].processSample(s);
            }
            activeDelay += delayDelta;
        }

        writePos = (writePos + 1) & mask;
    }

private:
    float readMonoAt(double delaySamples, int activeCh) const noexcept
    {
        const long long idx = static_cast<long long>(std::llround(static_cast<double>(writePos) - delaySamples));
        const std::size_t pos = static_cast<std::size_t>(idx) & mask;
        if (activeCh == 1)
            return delayBuffers[0][pos];
        return 0.5f * (delayBuffers[0][pos] + delayBuffers[1][pos]);
    }

    // Finds the candidate delay in [searchMin, searchMax] with highest normalized waveform
    // correlation against the signal ending at refDelay. Uses coarse-to-fine search for low CPU.
    double findAlignedDelay(double refDelay, double searchMin, double searchMax, int activeCh) const noexcept
    {
        const double lo = std::max(2.0, searchMin);
        const double hi = std::max(lo + 1.0, std::min(searchMax, static_cast<double>(bufferSize - templateSamples - 8)));

        // Reference template spans [refDelay, refDelay + templateSamples)
        constexpr int kStep = 4;
        float refEnergy = 0.0f;
        for (int k = 0; k < templateSamples; k += kStep)
        {
            const float r = readMonoAt(refDelay + k, activeCh);
            refEnergy += r * r;
        }

        // Silent input: jump straight to midpoint with zero cost
        if (refEnergy < 1.0e-9f)
            return 0.5 * (lo + hi);

        const int coarseStride = 8;
        double bestDelay = lo;
        float bestScore = -1.0e30f;

        auto scoreCandidate = [&](double candDelay) noexcept -> float
        {
            float corr = 0.0f;
            float candEnergy = 0.0f;
            for (int k = 0; k < templateSamples; k += kStep)
            {
                const float r = readMonoAt(refDelay + k, activeCh);
                const float c = readMonoAt(candDelay + k, activeCh);
                corr += r * c;
                candEnergy += c * c;
            }
            const float denom = std::sqrt(refEnergy * candEnergy) + 1.0e-9f;
            return corr / denom;
        };

        for (double d = lo; d <= hi; d += coarseStride)
        {
            const float s = scoreCandidate(d);
            if (s > bestScore)
            {
                bestScore = s;
                bestDelay = d;
            }
        }

        // Fine 1-sample refinement around the best coarse match
        const double fineLo = std::max(lo, bestDelay - coarseStride);
        const double fineHi = std::min(hi, bestDelay + coarseStride);
        for (double d = fineLo; d <= fineHi; d += 1.0)
        {
            const float s = scoreCandidate(d);
            if (s > bestScore)
            {
                bestScore = s;
                bestDelay = d;
            }
        }

        return bestDelay;
    }

    float readHermite(const std::vector<float>& buf, double delaySamples) const noexcept
    {
        const double readPos = static_cast<double>(writePos) - delaySamples;
        const double floorPos = std::floor(readPos);
        const float frac = static_cast<float>(readPos - floorPos);

        const std::size_t i1 = static_cast<std::size_t>(static_cast<long long>(floorPos)) & mask;
        const std::size_t i0 = (i1 - 1) & mask;
        const std::size_t i2 = (i1 + 1) & mask;
        const std::size_t i3 = (i1 + 2) & mask;

        const float y0 = buf[i0];
        const float y1 = buf[i1];
        const float y2 = buf[i2];
        const float y3 = buf[i3];

        // 4-point, 3rd-order Hermite polynomial interpolation
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    double fs = 48000.0;
    int channels = 2;
    bool applyUpshiftFilter = false;

    double safetyDelay = 6.0;
    int crossfadeSamples = 384;
    int searchRangeSamples = 720;
    int templateSamples = 288;
    double maxDelaySamples = 2200.0;
    double nominalMidDelay = 1100.0;

    std::size_t bufferSize = 4096;
    std::size_t mask = 4095;
    std::size_t writePos = 0;

    double activeDelay = 1100.0;
    double outgoingDelay = 1100.0;
    int xfadePos = 0;
    bool xfadeActive = false;

    std::array<std::vector<float>, kMaxChannels> delayBuffers {};
    std::array<AntiAliasLPF, kMaxChannels> lpfs {};
    std::array<DCBlocker, kMaxChannels> dcBlockers {};
};

} // namespace dd::dsp
