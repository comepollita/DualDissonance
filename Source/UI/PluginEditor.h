#pragma once

#include "PluginProcessor.h"
#include "UI/DissonanceLookAndFeel.h"

#include <atomic>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

// Custom circular-hit-test rotary slider so non-circular decorative areas stay non-interactive.
class CircularKnobSlider final : public juce::Slider
{
public:
    CircularKnobSlider()
    {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setVelocityBasedMode(false);
        setMouseDragSensitivity(180);
    }

    bool hitTest(int x, int y) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float r = juce::jmin(getWidth(), getHeight()) * 0.5f;
        const float dx = static_cast<float>(x) - c.x;
        const float dy = static_cast<float>(y) - c.y;
        return (dx * dx + dy * dy) <= (r * r);
    }
};

class DualDissonanceAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                 private juce::Timer,
                                                 private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit DualDissonanceAudioProcessorEditor(DualDissonanceAudioProcessor& processor);
    ~DualDissonanceAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class ModTarget { Down = 0, Link = 1, Up = 2 };

    void timerCallback() override;
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    void setModTarget(ModTarget newTarget);
    void syncModSlidersFromParams();
    void applyRateFromSlider();
    void applyAmountFromSlider();
    void toggleSyncMode();
    void updateDisplayTexts();
    void updateSyncIconAppearance();
    void configureEditableDisplay(juce::Label& lbl, const char* paramId, bool isDownPitch, bool isUpPitch);

    // Reference canvas matching the exact original artwork resolution
    static constexpr float kRefW = 1678.0f;
    static constexpr float kRefH = 937.0f;

    DualDissonanceAudioProcessor& processorRef;
    DissonanceLookAndFeel lookAndFeel;
    juce::Image backgroundImage;
    juce::ComponentBoundsConstrainer aspectConstrainer;

    // 7 main visible knobs matching the attached gothic design exactly
    CircularKnobSlider downPitchSlider;
    CircularKnobSlider downMixSlider;
    CircularKnobSlider upPitchSlider;
    CircularKnobSlider upMixSlider;
    CircularKnobSlider masterMixSlider;
    CircularKnobSlider rateSlider;
    CircularKnobSlider amountSlider;

    // Real interactive numeric displays under the 4 upper knobs (double-click to type exact value)
    juce::Label downPitchReadout;
    juce::Label downMixReadout;
    juce::Label upPitchReadout;
    juce::Label upMixReadout;

    // Subtle live numeric readouts tucked cleanly above the VELOCIDAD & PROFUNDIDAD plaques
    juce::Label rateReadout;
    juce::Label amountReadout;

    // Musical note (♪) hotspot toggling SYNC (DAW BPM) vs FREE (Hz)
    juce::TextButton syncToggleBtn;

    // Discreet center crest selector enabling independent DOWN / UP modulation without altering layout
    juce::TextButton targetDownBtn { "D" };
    juce::TextButton targetLinkBtn { "L" };
    juce::TextButton targetUpBtn   { "U" };

    // Optional DRY delay alignment toggle tucked into top frame edge (default OFF = zero latency)
    juce::TextButton alignDryBtn   { "ALIGN DRY" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> downPitchAttach;
    std::unique_ptr<SliderAttachment> downMixAttach;
    std::unique_ptr<SliderAttachment> upPitchAttach;
    std::unique_ptr<SliderAttachment> upMixAttach;
    std::unique_ptr<SliderAttachment> masterMixAttach;
    std::unique_ptr<ButtonAttachment> alignDryAttach;

    ModTarget activeModTarget = ModTarget::Link;
    std::atomic<bool> suppressModCallbacks { false };
    std::atomic<bool> pendingModRefresh { false };
    juce::TooltipWindow tooltipWindow { this, 550 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualDissonanceAudioProcessorEditor)
};
