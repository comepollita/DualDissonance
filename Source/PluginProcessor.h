#pragma once

#include "DSP/DissonanceEngine.h"
#include "Parameters/ParameterLayout.h"

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

class DualDissonanceAudioProcessor final : public juce::AudioProcessor
{
public:
    DualDissonanceAudioProcessor();
    ~DualDissonanceAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts; }

    double getHostBpm() const noexcept { return hostBpmAtomic.load(std::memory_order_relaxed); }
    float getLiveDownCents() const noexcept { return engine.getCurrentDownCents(); }
    float getLiveUpCents() const noexcept { return engine.getCurrentUpCents(); }
    float getLiveDownLfo() const noexcept { return engine.getCurrentDownLfo(); }
    float getLiveUpLfo() const noexcept { return engine.getCurrentUpLfo(); }

private:
    juce::AudioProcessorValueTreeState apvts;
    dd::dsp::DissonanceEngine engine;

    // Lock-free cached raw parameter pointers (zero string lookups in processBlock)
    std::atomic<float>* downMixParam = nullptr;
    std::atomic<float>* upMixParam = nullptr;
    std::atomic<float>* masterMixParam = nullptr;
    std::atomic<float>* downPitchParam = nullptr;
    std::atomic<float>* upPitchParam = nullptr;
    std::atomic<float>* downAmountParam = nullptr;
    std::atomic<float>* upAmountParam = nullptr;
    std::atomic<float>* downSyncModeParam = nullptr;
    std::atomic<float>* upSyncModeParam = nullptr;
    std::atomic<float>* downRateHzParam = nullptr;
    std::atomic<float>* upRateHzParam = nullptr;
    std::atomic<float>* downRateSyncParam = nullptr;
    std::atomic<float>* upRateSyncParam = nullptr;
    std::atomic<float>* alignDryParam = nullptr;

    std::atomic<double> hostBpmAtomic { 120.0 };
    int lastReportedLatency = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualDissonanceAudioProcessor)
};
