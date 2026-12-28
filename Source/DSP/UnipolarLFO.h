#pragma once

#include "TempoSync.h"

#include <algorithm>
#include <cmath>

namespace dd::dsp
{

inline constexpr double kTwoPi = 6.283185307179586476925286766559;

// Smooth unipolar LFO strictly bounded in [0, 1].
// At phase = 0.0 -> 0.0 (exact configured base pitch)
// At phase = 0.5 -> 1.0 (closest point toward 0 cents)
class UnipolarLFO
{
public:
    void prepare(double sampleRate) noexcept
    {
        fs = std::max(sampleRate, 8000.0);
        invFs = 1.0 / fs;
    }

    void reset(double newPhase = 0.0) noexcept
    {
        phase = wrap01(newPhase);
        lastValue = evaluate(phase);
    }

    void syncToPPQ(double ppqPosition, double beatsPerCycle) noexcept
    {
        const double safeBeats = std::max(beatsPerCycle, 1.0e-4);
        phase = wrap01(ppqPosition / safeBeats);
        lastValue = evaluate(phase);
    }

    double advance(double freqHz) noexcept
    {
        lastValue = evaluate(phase);
        const double safeFreq = std::clamp(freqHz, 0.0, 200.0);
        phase += safeFreq * invFs;
        if (phase >= 1.0)
            phase -= std::floor(phase);
        return lastValue;
    }

    double getPhase() const noexcept { return phase; }
    double getLastValue() const noexcept { return lastValue; }

    static double evaluate(double normalizedPhase) noexcept
    {
        return 0.5 * (1.0 - std::cos(kTwoPi * normalizedPhase));
    }

    // Moves pitch strictly between baseCents and 0.0 cents, never overshooting either bound.
    static double computeEffectiveCents(double baseCents, double amount01, double lfo01) noexcept
    {
        const double a = std::clamp(amount01, 0.0, 1.0);
        const double u = std::clamp(lfo01, 0.0, 1.0);
        return baseCents * (1.0 - a * u);
    }

private:
    static double wrap01(double v) noexcept
    {
        double w = v - std::floor(v);
        if (w < 0.0)
            w += 1.0;
        if (w >= 1.0)
            w -= 1.0;
        return w;
    }

    double fs = 48000.0;
    double invFs = 1.0 / 48000.0;
    double phase = 0.0;
    double lastValue = 0.0;
};

} // namespace dd::dsp
