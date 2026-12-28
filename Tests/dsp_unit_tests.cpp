#include "DSP/DissonanceEngine.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <numeric>
#include <vector>

using namespace dd::dsp;

static bool approx(double a, double b, double eps = 1.0e-5)
{
    return std::abs(a - b) <= eps;
}

static double measureFrequencyHz(const std::vector<float>& sig, double fs, int skipSamples)
{
    // Zero-crossing rising-edge estimator on steady-state sine
    std::vector<double> crossings;
    for (int i = skipSamples + 1; i < static_cast<int>(sig.size()); ++i)
    {
        if (sig[static_cast<std::size_t>(i - 1)] <= 0.0f && sig[static_cast<std::size_t>(i)] > 0.0f)
        {
            const double y0 = sig[static_cast<std::size_t>(i - 1)];
            const double y1 = sig[static_cast<std::size_t>(i)];
            const double frac = -y0 / (y1 - y0);
            crossings.push_back(static_cast<double>(i - 1) + frac);
        }
    }
    if (crossings.size() < 4)
        return 0.0;
    const double periods = static_cast<double>(crossings.size() - 1);
    const double span = crossings.back() - crossings.front();
    return (periods / span) * fs;
}

static double rms(const std::vector<float>& sig, int skipSamples)
{
    double sum = 0.0;
    int count = 0;
    for (int i = skipSamples; i < static_cast<int>(sig.size()); ++i)
    {
        const double s = sig[static_cast<std::size_t>(i)];
        sum += s * s;
        ++count;
    }
    return count > 0 ? std::sqrt(sum / count) : 0.0;
}

int main()
{
    std::cout << "=== Dual Dissonance DSP Unit Tests ===\n";

    // 1. Unipolar LFO strict bounds
    {
        for (int s = 0; s <= 1000; ++s)
        {
            const double ph = s / 1000.0;
            const double u = UnipolarLFO::evaluate(ph);
            assert(u >= -1.0e-12 && u <= 1.0 + 1.0e-12);
        }
        assert(approx(UnipolarLFO::evaluate(0.0), 0.0));
        assert(approx(UnipolarLFO::evaluate(0.5), 1.0));
        assert(approx(UnipolarLFO::evaluate(1.0), 0.0));

        // DOWN -400 cents examples from user spec
        assert(approx(UnipolarLFO::computeEffectiveCents(-400.0, 0.00, 1.0), -400.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(-400.0, 0.25, 1.0), -300.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(-400.0, 0.50, 1.0), -200.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(-400.0, 0.75, 1.0), -100.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(-400.0, 1.00, 1.0),    0.0));

        // UP +400 cents examples
        assert(approx(UnipolarLFO::computeEffectiveCents(400.0, 0.00, 1.0), 400.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(400.0, 0.25, 1.0), 300.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(400.0, 0.50, 1.0), 200.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(400.0, 0.75, 1.0), 100.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(400.0, 1.00, 1.0),   0.0));

        // DOWN -200 cents at 50%
        assert(approx(UnipolarLFO::computeEffectiveCents(-200.0, 0.50, 0.0), -200.0));
        assert(approx(UnipolarLFO::computeEffectiveCents(-200.0, 0.50, 1.0), -100.0));

        // Exhaustive check: never exceeds base or crosses 0
        for (double base : { -400.0, -250.0, -180.0, -35.0, 0.0, 35.0, 125.0, 250.0, 400.0 })
        {
            for (int ai = 0; ai <= 10; ++ai)
            {
                const double a = ai / 10.0;
                for (int ui = 0; ui <= 20; ++ui)
                {
                    const double u = ui / 20.0;
                    const double c = UnipolarLFO::computeEffectiveCents(base, a, u);
                    if (base <= 0.0)
                        assert(c >= base - 1.0e-9 && c <= 1.0e-9);
                    else
                        assert(c >= -1.0e-9 && c <= base + 1.0e-9);
                }
            }
        }
        std::cout << "[PASS] Unipolar LFO strict bounds\n";
    }

    // 2. Tempo sync accuracy
    {
        assert(approx(syncIndexToHz(120.0, 1), 0.5));       // 1/1 @ 120 BPM = 0.5 Hz
        assert(approx(syncIndexToHz(120.0, 4), 1.0));       // 1/2
        assert(approx(syncIndexToHz(120.0, 5), 4.0 / 3.0)); // 1/4.
        assert(approx(syncIndexToHz(120.0, 7), 2.0));       // 1/4
        assert(approx(syncIndexToHz(120.0, 9), 3.0));       // 1/4T
        assert(approx(syncIndexToHz(120.0, 10), 4.0));      // 1/8
        assert(approx(syncIndexToHz(120.0, 13), 8.0));      // 1/16
        assert(approx(syncIndexToHz(120.0, 16), 16.0));     // 1/32
        assert(approx(syncIndexToHz(150.0, 7), 2.5));       // 1/4 @ 150 BPM
        // Ensure strictly ascending speeds from index 0 to 17
        for (std::size_t i = 1; i < kSyncDivisions.size(); ++i)
            assert(syncIndexToHz(120.0, static_cast<int>(i)) > syncIndexToHz(120.0, static_cast<int>(i - 1)));
        std::cout << "[PASS] Tempo sync 18 divisions & BPM math\n";
    }

    // 3. Gain normalizer
    {
        const auto bypass = computeNormalizedGains(1.0, 1.0, 0.0);
        assert(approx(bypass.dry, 1.0) && approx(bypass.down, 0.0) && approx(bypass.up, 0.0));

        const auto oneVoice = computeNormalizedGains(1.0, 0.0, 1.0);
        assert(approx(oneVoice.dry * oneVoice.dry + oneVoice.down * oneVoice.down, 1.0));

        const auto full = computeNormalizedGains(1.0, 1.0, 1.0);
        assert(approx(full.dry * full.dry + full.down * full.down + full.up * full.up, 1.0));
        assert(full.dry > 0.57f); // DRY is always strongly present (~-4.77 dB minimum)
        std::cout << "[PASS] Equal-power gain compensation\n";
    }

    // 4. PitchShifterVoice frequency accuracy
    {
        constexpr double fs = 48000.0;
        constexpr double f0 = 220.0;
        const int total = 48000;
        for (double cents : { -400.0, -200.0, -75.0, 0.0, 125.0, 200.0, 400.0 })
        {
            PitchShifterVoice voice;
            voice.prepare(fs, 1, 32.0, cents > 0.0);
            std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
            for (int i = 0; i < total; ++i)
            {
                const float x = 0.5f * static_cast<float>(std::sin(kTwoPi * f0 * i / fs));
                float y = 0.0f;
                voice.processFrame(&x, &y, 1, cents);
                out[static_cast<std::size_t>(i)] = y;
            }
            const double measured = measureFrequencyHz(out, fs, 8000);
            const double expected = f0 * std::exp2(cents / 1200.0);
            const double errCents = 1200.0 * std::log2(measured / expected);
            std::cout << "  shift " << cents << " ct -> measured " << measured << " Hz (expected "
                      << expected << " Hz, err " << errCents << " ct)\n";
            assert(std::abs(errCents) < 12.0);
        }
        std::cout << "[PASS] Pitch shifter frequency accuracy\n";
    }

    // 5. DissonanceEngine RMS stability, zero-latency DRY, bypass, mono/stereo, sample rates
    {
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            DissonanceEngine engine;
            engine.prepare(fs, 2);
            assert(engine.getReportedLatencySamples(false) == 0);
            assert(engine.getReportedLatencySamples(true) > 0);

            const int N = static_cast<int>(fs * 0.5);
            std::vector<float> inL(static_cast<std::size_t>(N)), inR(static_cast<std::size_t>(N));
            for (int i = 0; i < N; ++i)
            {
                const float s = 0.4f * static_cast<float>(std::sin(kTwoPi * 330.0 * i / fs));
                inL[static_cast<std::size_t>(i)] = s;
                inR[static_cast<std::size_t>(i)] = s;
            }
            const double dryRms = rms(inL, 4000);

            // Bypass test (masterMix = 0)
            auto bL = inL, bR = inR;
            DissonanceParams p;
            p.masterMix = 0.0;
            float* ptrsB[2] = { bL.data(), bR.data() };
            engine.process(ptrsB, 2, N, p);
            for (int i = 0; i < N; ++i)
                assert(std::abs(bL[static_cast<std::size_t>(i)] - inL[static_cast<std::size_t>(i)]) < 1.0e-6f);

            // Full mix test (down=1, up=1, master=1) with modulation
            engine.reset();
            auto fL = inL, fR = inR;
            p.masterMix = 1.0;
            p.downMix = 1.0;
            p.upMix = 1.0;
            p.downPitchCents = -250.0;
            p.upPitchCents = 180.0;
            p.downAmount = 0.8;
            p.upAmount = 0.6;
            p.downSyncMode = true;
            p.upSyncMode = false;
            p.downSyncIndex = 7; // 1/4
            p.upRateHz = 3.2;
            p.hostBpm = 135.0;
            p.hostPlaying = true;
            p.hasHostPPQ = true;
            p.hostPpqPosition = 0.25;

            const int block = 256;
            for (int pos = 0; pos < N; pos += block)
            {
                const int len = std::min(block, N - pos);
                float* ptrs[2] = { fL.data() + pos, fR.data() + pos };
                p.hostPpqPosition += (len / fs) * (p.hostBpm / 60.0);
                engine.process(ptrs, 2, len, p);
            }

            const double wetRms = rms(fL, 8000);
            const double diffDb = 20.0 * std::log10(wetRms / dryRms);
            assert(std::abs(diffDb) < 2.0); // stays within ±2 dB of dry!

            // Ensure stereo coherence and no NaNs/clicks
            float maxDiff = 0.0f;
            for (int i = 1; i < N; ++i)
            {
                assert(std::isfinite(fL[static_cast<std::size_t>(i)]));
                assert(std::abs(fL[static_cast<std::size_t>(i)] - fR[static_cast<std::size_t>(i)]) < 1.0e-5f);
                maxDiff = std::max(maxDiff, std::abs(fL[static_cast<std::size_t>(i)] - fL[static_cast<std::size_t>(i - 1)]));
            }
            assert(maxDiff < 0.25f);
            std::cout << "  fs=" << fs << " Hz: RMS delta=" << diffDb << " dB, maxStep=" << maxDiff << " [OK]\n";
        }
        std::cout << "[PASS] Engine RMS stability, bypass, stereo lock & sample rates\n";
    }

    // 6. NaN / Inf resilience & mono processing
    {
        DissonanceEngine engine;
        engine.prepare(48000.0, 1);
        std::vector<float> buf(512, 0.25f);
        buf[10] = std::numeric_limits<float>::quiet_NaN();
        buf[20] = std::numeric_limits<float>::infinity();
        buf[30] = -std::numeric_limits<float>::infinity();
        float* ptrs[1] = { buf.data() };
        DissonanceParams p;
        p.masterMix = 1.0;
        engine.process(ptrs, 1, 512, p);
        for (float s : buf)
            assert(std::isfinite(s));
        std::cout << "[PASS] NaN/Inf resilience & mono processing\n";
    }

    std::cout << "\nALL TESTS PASSED!\n";
    return 0;
}
