#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

DualDissonanceAudioProcessor::DualDissonanceAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", dd::params::createLayout())
{
    downMixParam      = apvts.getRawParameterValue(dd::params::kDownMix);
    upMixParam        = apvts.getRawParameterValue(dd::params::kUpMix);
    masterMixParam    = apvts.getRawParameterValue(dd::params::kMasterMix);
    downPitchParam    = apvts.getRawParameterValue(dd::params::kDownPitch);
    upPitchParam      = apvts.getRawParameterValue(dd::params::kUpPitch);
    downAmountParam   = apvts.getRawParameterValue(dd::params::kDownAmount);
    upAmountParam     = apvts.getRawParameterValue(dd::params::kUpAmount);
    downSyncModeParam = apvts.getRawParameterValue(dd::params::kDownSyncMode);
    upSyncModeParam   = apvts.getRawParameterValue(dd::params::kUpSyncMode);
    downRateHzParam   = apvts.getRawParameterValue(dd::params::kDownRateHz);
    upRateHzParam     = apvts.getRawParameterValue(dd::params::kUpRateHz);
    downRateSyncParam = apvts.getRawParameterValue(dd::params::kDownRateSync);
    upRateSyncParam   = apvts.getRawParameterValue(dd::params::kUpRateSync);
    alignDryParam     = apvts.getRawParameterValue(dd::params::kAlignDry);
}

void DualDissonanceAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    const int numCh = juce::jlimit(1, 2, juce::jmax(getTotalNumInputChannels(), getTotalNumOutputChannels()));
    engine.prepare(sampleRate, numCh, 30.0);

    const bool alignDry = alignDryParam != nullptr && alignDryParam->load(std::memory_order_relaxed) >= 0.5f;
    lastReportedLatency = engine.getReportedLatencySamples(alignDry);
    setLatencySamples(lastReportedLatency);
}

void DualDissonanceAudioProcessor::releaseResources()
{
    engine.reset();
}

bool DualDissonanceAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == in;
}

void DualDissonanceAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    midiMessages.clear();

    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0 || totalOut <= 0)
        return;

    dd::dsp::DissonanceParams p;
    p.downMix        = static_cast<double>(downMixParam->load(std::memory_order_relaxed)) * 0.01;
    p.upMix          = static_cast<double>(upMixParam->load(std::memory_order_relaxed)) * 0.01;
    p.masterMix      = static_cast<double>(masterMixParam->load(std::memory_order_relaxed)) * 0.01;
    p.downPitchCents = static_cast<double>(downPitchParam->load(std::memory_order_relaxed));
    p.upPitchCents   = static_cast<double>(upPitchParam->load(std::memory_order_relaxed));
    p.downAmount     = static_cast<double>(downAmountParam->load(std::memory_order_relaxed)) * 0.01;
    p.upAmount       = static_cast<double>(upAmountParam->load(std::memory_order_relaxed)) * 0.01;
    p.downSyncMode   = downSyncModeParam->load(std::memory_order_relaxed) >= 0.5f;
    p.upSyncMode     = upSyncModeParam->load(std::memory_order_relaxed) >= 0.5f;
    p.downRateHz     = static_cast<double>(downRateHzParam->load(std::memory_order_relaxed));
    p.upRateHz       = static_cast<double>(upRateHzParam->load(std::memory_order_relaxed));
    p.downSyncIndex  = juce::roundToInt(downRateSyncParam->load(std::memory_order_relaxed));
    p.upSyncIndex    = juce::roundToInt(upRateSyncParam->load(std::memory_order_relaxed));
    p.alignDry       = alignDryParam->load(std::memory_order_relaxed) >= 0.5f;

    // Extract BPM and musical playhead position safely from the host DAW
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
                bpm = juce::jlimit(20.0, 400.0, *hostBpm);

            p.hostPlaying = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition())
            {
                p.hasHostPPQ = true;
                p.hostPpqPosition = *ppq;
            }
        }
    }
    p.hostBpm = bpm;
    hostBpmAtomic.store(bpm, std::memory_order_relaxed);

    const int desiredLatency = engine.getReportedLatencySamples(p.alignDry);
    if (desiredLatency != lastReportedLatency)
    {
        lastReportedLatency = desiredLatency;
        setLatencySamples(desiredLatency);
    }

    const int activeCh = juce::jmin(totalOut, dd::dsp::DissonanceEngine::kMaxChannels);
    engine.process(buffer.getArrayOfWritePointers(), activeCh, numSamples, p);
}

juce::AudioProcessorEditor* DualDissonanceAudioProcessor::createEditor()
{
    return new DualDissonanceAudioProcessorEditor(*this);
}

void DualDissonanceAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void DualDissonanceAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DualDissonanceAudioProcessor();
}
