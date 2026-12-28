#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class DissonanceLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    DissonanceLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawLabel(juce::Graphics& g, juce::Label& label) override;

private:
    void drawStandardMetallicKnob(juce::Graphics& g,
                                  juce::Rectangle<float> bounds,
                                  float sliderPos,
                                  float startAngle,
                                  float endAngle,
                                  juce::Slider& slider);

    void drawMasterGlassDial(juce::Graphics& g,
                             juce::Rectangle<float> bounds,
                             float sliderPos,
                             float startAngle,
                             float endAngle,
                             juce::Slider& slider);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DissonanceLookAndFeel)
};
