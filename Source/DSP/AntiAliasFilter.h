#pragma once

#include <algorithm>
#include <cmath>

namespace dd::dsp
{

// Simple 1-pole DC blocker (high-pass ~18 Hz) to protect downstream high-gain amp sims.
class DCBlocker
{
public:
    void prepare(double sampleRate, double cutoffHz = 18.0) noexcept
    {
        const double fs = std::max(sampleRate, 8000.0);
        coeff = static_cast<float>(std::exp(-6.28318530717958647692 * cutoffHz / fs));
        reset();
    }

    void reset() noexcept
    {
        x1 = 0.0f;
        y1 = 0.0f;
    }

    float processSample(float x) noexcept
    {
        const float y = x - x1 + coeff * y1;
        x1 = x;
        y1 = (std::abs(y) < 1.0e-20f) ? 0.0f : y;
        return y1;
    }

private:
    float coeff = 0.997f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

// 2nd-order Butterworth low-pass used before upshifting to suppress ultrasonic foldback aliasing.
class AntiAliasLPF
{
public:
    void prepare(double sampleRate, double maxCutoffHz = 16500.0) noexcept
    {
        const double fs = std::max(sampleRate, 8000.0);
        // Safe below Nyquist / 1.26 (+400 cents max shift ratio ≈ 1.25992)
        const double fc = std::min(maxCutoffHz, fs * 0.36);
        const double w0 = 6.28318530717958647692 * fc / fs;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / 1.41421356237309504880; // Q = 1/sqrt(2)
        const double a0Inv = 1.0 / (1.0 + alpha);

        b0 = static_cast<float>(((1.0 - cosW0) * 0.5) * a0Inv);
        b1 = static_cast<float>((1.0 - cosW0) * a0Inv);
        b2 = b0;
        a1 = static_cast<float>((-2.0 * cosW0) * a0Inv);
        a2 = static_cast<float>((1.0 - alpha) * a0Inv);
        reset();
    }

    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    float processSample(float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        if (std::abs(z1) < 1.0e-20f) z1 = 0.0f;
        if (std::abs(z2) < 1.0e-20f) z2 = 0.0f;
        return y;
    }

private:
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;
};

// Lightweight lock-free linear ramp smoother (pure C++, zero allocations).
class LinearRamp
{
public:
    void prepare(double sampleRate, double rampSeconds = 0.015) noexcept
    {
        const double fs = std::max(sampleRate, 8000.0);
        totalSteps = std::max(1, static_cast<int>(std::round(fs * rampSeconds)));
    }

    void setImmediate(double value) noexcept
    {
        current = value;
        target = value;
        step = 0.0;
        remaining = 0;
    }

    void setTarget(double newTarget) noexcept
    {
        if (std::abs(newTarget - target) < 1.0e-12)
            return;
        target = newTarget;
        remaining = totalSteps;
        step = (target - current) / static_cast<double>(remaining);
    }

    double getNext() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            --remaining;
            if (remaining == 0)
                current = target;
        }
        return current;
    }

    double getCurrent() const noexcept { return current; }
    bool isSmoothing() const noexcept { return remaining > 0; }

private:
    double current = 0.0;
    double target = 0.0;
    double step = 0.0;
    int totalSteps = 1;
    int remaining = 0;
};

} // namespace dd::dsp
