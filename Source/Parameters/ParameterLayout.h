#pragma once

#include "DSP/TempoSync.h"

#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

namespace dd::params
{

// Stable DAW automation parameter IDs
inline constexpr const char* kDownMix      = "down_mix";
inline constexpr const char* kUpMix        = "up_mix";
inline constexpr const char* kMasterMix    = "master_mix";

inline constexpr const char* kDownPitch    = "down_pitch";
inline constexpr const char* kUpPitch      = "up_pitch";

inline constexpr const char* kDownAmount   = "down_amount";
inline constexpr const char* kUpAmount     = "up_amount";

inline constexpr const char* kDownSyncMode = "down_sync_mode";
inline constexpr const char* kUpSyncMode   = "up_sync_mode";

inline constexpr const char* kDownRateHz   = "down_rate_hz";
inline constexpr const char* kUpRateHz     = "up_rate_hz";

inline constexpr const char* kDownRateSync = "down_rate_sync";
inline constexpr const char* kUpRateSync   = "up_rate_sync";

inline constexpr const char* kAlignDry     = "align_dry";

inline juce::StringArray makeSyncChoices()
{
    juce::StringArray choices;
    for (const auto& div : dd::dsp::kSyncDivisions)
        choices.add(div.label);
    return choices;
}

inline juce::String formatPercent(float value0to100, int)
{
    return juce::String(juce::roundToInt(value0to100)) + "%";
}

inline float parsePercent(const juce::String& text)
{
    const auto cleaned = text.retainCharacters("0123456789.,-");
    return juce::jlimit(0.0f, 100.0f, cleaned.getFloatValue());
}

inline juce::String formatDownCents(float cents, int)
{
    const float c = juce::jlimit(-400.0f, 0.0f, cents);
    if (std::abs(c) < 0.05f)
        return juce::String::fromUTF8("0\xC2\xA2");
    if (std::abs(c - std::round(c)) < 0.05f)
        return juce::String(juce::roundToInt(c)) + juce::String::fromUTF8("\xC2\xA2");
    return juce::String(c, 1) + juce::String::fromUTF8("\xC2\xA2");
}

inline float parseDownCents(const juce::String& text)
{
    const auto cleaned = text.retainCharacters("0123456789.,-");
    float v = cleaned.getFloatValue();
    // Allow users to type positive numbers like "180" and automatically apply downward sign
    if (v > 0.0f)
        v = -v;
    return juce::jlimit(-400.0f, 0.0f, v);
}

inline juce::String formatUpCents(float cents, int)
{
    const float c = juce::jlimit(0.0f, 400.0f, cents);
    if (c < 0.05f)
        return juce::String::fromUTF8("0\xC2\xA2");
    if (std::abs(c - std::round(c)) < 0.05f)
        return "+" + juce::String(juce::roundToInt(c)) + juce::String::fromUTF8("\xC2\xA2");
    return "+" + juce::String(c, 1) + juce::String::fromUTF8("\xC2\xA2");
}

inline float parseUpCents(const juce::String& text)
{
    const auto cleaned = text.retainCharacters("0123456789.,+-");
    float v = std::abs(cleaned.getFloatValue());
    return juce::jlimit(0.0f, 400.0f, v);
}

inline juce::String formatHz(float hz, int)
{
    if (hz < 1.0f)
        return juce::String(hz, 2) + " Hz";
    if (hz < 10.0f)
        return juce::String(hz, 2) + " Hz";
    return juce::String(hz, 1) + " Hz";
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using ParamFloat  = juce::AudioParameterFloat;
    using ParamBool   = juce::AudioParameterBool;
    using ParamChoice = juce::AudioParameterChoice;
    using Range       = juce::NormalisableRange<float>;
    using AttrFloat   = juce::AudioParameterFloatAttributes;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto pctAttrs = AttrFloat()
        .withStringFromValueFunction(formatPercent)
        .withValueFromStringFunction(parsePercent);

    const auto downPitchAttrs = AttrFloat()
        .withStringFromValueFunction(formatDownCents)
        .withValueFromStringFunction(parseDownCents);

    const auto upPitchAttrs = AttrFloat()
        .withStringFromValueFunction(formatUpCents)
        .withValueFromStringFunction(parseUpCents);

    const auto hzAttrs = AttrFloat()
        .withStringFromValueFunction(formatHz);

    // Main mix controls (0%..100%)
    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kDownMix, 1 }, "DOWN MIX",
        Range(0.0f, 100.0f, 0.1f), 100.0f, pctAttrs));

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kUpMix, 1 }, "UP MIX",
        Range(0.0f, 100.0f, 0.1f), 100.0f, pctAttrs));

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kMasterMix, 1 }, "MASTER MIX",
        Range(0.0f, 100.0f, 0.1f), 50.0f, pctAttrs));

    // Continuous pitch controls in cents (0 to ±400 cents = ±2 whole tones)
    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kDownPitch, 1 }, "DOWN PITCH",
        Range(-400.0f, 0.0f, 0.1f), -200.0f, downPitchAttrs));

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kUpPitch, 1 }, "UP PITCH",
        Range(0.0f, 400.0f, 0.1f), 200.0f, upPitchAttrs));

    // Independent unipolar modulation depth (0%..100%)
    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kDownAmount, 1 }, "DOWN AMOUNT",
        Range(0.0f, 100.0f, 0.1f), 0.0f, pctAttrs));

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kUpAmount, 1 }, "UP AMOUNT",
        Range(0.0f, 100.0f, 0.1f), 0.0f, pctAttrs));

    // Independent modulation mode (FREE = false, SYNC = true)
    layout.add(std::make_unique<ParamBool>(
        juce::ParameterID { kDownSyncMode, 1 }, "DOWN SYNC", false));

    layout.add(std::make_unique<ParamBool>(
        juce::ParameterID { kUpSyncMode, 1 }, "UP SYNC", false));

    // Independent FREE rate in Hz (logarithmic feel via skew factor)
    Range rateRange(0.05f, 20.0f, 0.01f);
    rateRange.setSkewForCentre(1.5f);

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kDownRateHz, 1 }, "DOWN RATE",
        rateRange, 1.5f, hzAttrs));

    layout.add(std::make_unique<ParamFloat>(
        juce::ParameterID { kUpRateHz, 1 }, "UP RATE",
        rateRange, 1.5f, hzAttrs));

    // Independent SYNC rhythmic divisions (18 straight/dotted/triplet values)
    const auto choices = makeSyncChoices();
    layout.add(std::make_unique<ParamChoice>(
        juce::ParameterID { kDownRateSync, 1 }, "DOWN SYNC DIV",
        choices, dd::dsp::kDefaultSyncIndex));

    layout.add(std::make_unique<ParamChoice>(
        juce::ParameterID { kUpRateSync, 1 }, "UP SYNC DIV",
        choices, dd::dsp::kDefaultSyncIndex));

    // Optional DRY delay alignment toggle (default OFF = zero-latency tracking)
    layout.add(std::make_unique<ParamBool>(
        juce::ParameterID { kAlignDry, 1 }, "ALIGN DRY", false));

    return layout;
}

} // namespace dd::params
