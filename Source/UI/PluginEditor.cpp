#include "UI/PluginEditor.h"
#include "BinaryData.h"
#include "DSP/TempoSync.h"

#include <cmath>

namespace
{
juce::Rectangle<int> normRect(const juce::Rectangle<int>& area,
                              float cx, float cy, float w, float h) noexcept
{
    constexpr float kRefW = 1678.0f;
    constexpr float kRefH = 937.0f;
    const float sx = static_cast<float>(area.getWidth()) / kRefW;
    const float sy = static_cast<float>(area.getHeight()) / kRefH;
    return juce::Rectangle<float>(
        area.getX() + (cx - w * 0.5f) * sx,
        area.getY() + (cy - h * 0.5f) * sy,
        w * sx,
        h * sy).toNearestInt();
}

void styleMiniButton(juce::TextButton& btn, const juce::String& tooltip)
{
    btn.setTooltip(tooltip);
    btn.setClickingTogglesState(false);
    btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xAA16090D));
    btn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xEEB81934));
    btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xAAFFD0D8));
    btn.setColour(juce::TextButton::textColourOnId, juce::Colour(0xFFFFFFFF));
}

void setParamNormalized(juce::AudioProcessorValueTreeState& apvts, const char* id, float normalized01)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, normalized01));
        p->endChangeGesture();
    }
}

void setParamPlainValue(juce::AudioProcessorValueTreeState& apvts, const char* id, float plainValue)
{
    if (auto* p = apvts.getParameter(id))
        setParamNormalized(apvts, id, p->convertTo0to1(plainValue));
}
} // namespace

DualDissonanceAudioProcessorEditor::DualDissonanceAudioProcessorEditor(DualDissonanceAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p)
{
    setLookAndFeel(&lookAndFeel);

    backgroundImage = juce::ImageCache::getFromMemory(BinaryData::background_png,
                                                      BinaryData::background_pngSize);

    auto& apvts = processorRef.getAPVTS();

    // Configure rotation ranges (-135° to +135° matching classic studio hardware)
    constexpr float kStart = juce::degreesToRadians(225.0f);
    constexpr float kEnd   = juce::degreesToRadians(495.0f);

    auto setupKnob = [&](CircularKnobSlider& s, const juce::String& tip)
    {
        s.setRotaryParameters(kStart, kEnd, true);
        s.setTooltip(tip);
        addAndMakeVisible(s);
    };

    setupKnob(downPitchSlider, "DOWN PITCH (0 to -400 cents) — double-click display to type exact value");
    setupKnob(downMixSlider,   "DOWN MIX (0% to 100%)");
    setupKnob(upPitchSlider,   "UP PITCH (0 to +400 cents) — double-click display to type exact value");
    setupKnob(upMixSlider,     "UP MIX (0% to 100%)");
    setupKnob(masterMixSlider, "MASTER MIX (0% to 100%) — controls DOWN+UP intensity; DRY stays present");
    setupKnob(rateSlider,      "VELOCIDAD (RATE) — FREE (Hz) or SYNC (click music note icon)");
    setupKnob(amountSlider,    "PROFUNDIDAD (AMOUNT) — unipolar depth from base pitch toward 0 cents");

    // Visual properties for specialized rendering
    downPitchSlider.getProperties().set("arcFromRight", true); // 0¢ sits on right, sweeps down toward -400¢
    masterMixSlider.getProperties().set("isMasterDial", true);

    // Direct APVTS attachments for the 5 fixed knobs (full DAW automation sync)
    downPitchAttach = std::make_unique<SliderAttachment>(apvts, dd::params::kDownPitch, downPitchSlider);
    downMixAttach   = std::make_unique<SliderAttachment>(apvts, dd::params::kDownMix,   downMixSlider);
    upPitchAttach   = std::make_unique<SliderAttachment>(apvts, dd::params::kUpPitch,   upPitchSlider);
    upMixAttach     = std::make_unique<SliderAttachment>(apvts, dd::params::kUpMix,     upMixSlider);
    masterMixAttach = std::make_unique<SliderAttachment>(apvts, dd::params::kMasterMix, masterMixSlider);

    // Editable numeric readouts under the 4 upper knobs
    configureEditableDisplay(downPitchReadout, dd::params::kDownPitch, true,  false);
    configureEditableDisplay(downMixReadout,   dd::params::kDownMix,   false, false);
    configureEditableDisplay(upPitchReadout,   dd::params::kUpPitch,   false, true);
    configureEditableDisplay(upMixReadout,     dd::params::kUpMix,     false, false);

    // Subtle readouts for VELOCIDAD and PROFUNDIDAD
    for (auto* lbl : { &rateReadout, &amountReadout })
    {
        lbl->setJustificationType(juce::Justification::centred);
        lbl->setInterceptsMouseClicks(false, false);
        lbl->setColour(juce::Label::backgroundColourId, juce::Colour(0xC8100609));
        lbl->setColour(juce::Label::textColourId, juce::Colour(0xFFFFD8DE));
        addAndMakeVisible(*lbl);
    }

    // VELOCIDAD & PROFUNDIDAD sliders control DOWN, UP, or both (LINK) independently
    rateSlider.setRange(0.0, 1.0, 0.0005);
    rateSlider.setDoubleClickReturnValue(true, 0.5);
    rateSlider.onValueChange = [this] { applyRateFromSlider(); };

    amountSlider.setRange(0.0, 100.0, 0.1);
    amountSlider.setDoubleClickReturnValue(true, 0.0);
    amountSlider.onValueChange = [this] { applyAmountFromSlider(); };

    // Invisible interactive button overlaid directly onto the painted ♪ icon
    syncToggleBtn.setButtonText({});
    syncToggleBtn.setTooltip("Toggle SYNC (DAW BPM divisions) / FREE (Hz)");
    syncToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    syncToggleBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x55FF1F3D));
    syncToggleBtn.onClick = [this] { toggleSyncMode(); };
    addAndMakeVisible(syncToggleBtn);

    // Discreet DOWN / LINK / UP selector integrated in the bottom center gothic crest
    styleMiniButton(targetDownBtn, "Edit DOWN voice RATE & AMOUNT independently");
    styleMiniButton(targetLinkBtn, "Link both voices (DOWN & UP) on VELOCIDAD / PROFUNDIDAD");
    styleMiniButton(targetUpBtn,   "Edit UP voice RATE & AMOUNT independently");

    targetDownBtn.onClick = [this] { setModTarget(ModTarget::Down); };
    targetLinkBtn.onClick = [this] { setModTarget(ModTarget::Link); };
    targetUpBtn.onClick   = [this] { setModTarget(ModTarget::Up); };

    addAndMakeVisible(targetDownBtn);
    addAndMakeVisible(targetLinkBtn);
    addAndMakeVisible(targetUpBtn);

    // Subtle optional DRY delay-alignment button (default OFF = zero latency)
    styleMiniButton(alignDryBtn, "Zero-latency DRY (OFF) vs delay-matched DRY (ON, reduces comb filtering near 0c)");
    alignDryBtn.setClickingTogglesState(true);
    alignDryAttach = std::make_unique<ButtonAttachment>(apvts, dd::params::kAlignDry, alignDryBtn);
    addAndMakeVisible(alignDryBtn);

    // Listen to automation updates for mod parameters
    for (const char* id : { dd::params::kDownAmount, dd::params::kUpAmount,
                            dd::params::kDownSyncMode, dd::params::kUpSyncMode,
                            dd::params::kDownRateHz, dd::params::kUpRateHz,
                            dd::params::kDownRateSync, dd::params::kUpRateSync })
    {
        apvts.addParameterListener(id, this);
    }

    setModTarget(ModTarget::Link);
    updateDisplayTexts();

    // Maintain exact original 1678x937 aspect ratio when resized
    aspectConstrainer.setFixedAspectRatio(static_cast<double>(kRefW / kRefH));
    aspectConstrainer.setMinimumSize(760, 424);
    aspectConstrainer.setMaximumSize(1678, 937);
    setConstrainer(&aspectConstrainer);
    setResizable(true, true);
    setSize(1120, 625);

    startTimerHz(30);
}

DualDissonanceAudioProcessorEditor::~DualDissonanceAudioProcessorEditor()
{
    stopTimer();
    auto& apvts = processorRef.getAPVTS();
    for (const char* id : { dd::params::kDownAmount, dd::params::kUpAmount,
                            dd::params::kDownSyncMode, dd::params::kUpSyncMode,
                            dd::params::kDownRateHz, dd::params::kUpRateHz,
                            dd::params::kDownRateSync, dd::params::kUpRateSync })
    {
        apvts.removeParameterListener(id, this);
    }
    setLookAndFeel(nullptr);
}

void DualDissonanceAudioProcessorEditor::configureEditableDisplay(juce::Label& lbl,
                                                                  const char* paramId,
                                                                  bool isDownPitch,
                                                                  bool isUpPitch)
{
    lbl.setJustificationType(juce::Justification::centred);
    lbl.setEditable(false, true, false); // Double-click to enter exact numeric value
    lbl.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    lbl.setColour(juce::Label::textColourId, juce::Colour(0xFFFFDCE2));
    lbl.onTextChange = [this, &lbl, paramId, isDownPitch, isUpPitch]
    {
        const auto text = lbl.getText();
        float val = 0.0f;
        if (isDownPitch)
            val = dd::params::parseDownCents(text);
        else if (isUpPitch)
            val = dd::params::parseUpCents(text);
        else
            val = dd::params::parsePercent(text);

        setParamPlainValue(processorRef.getAPVTS(), paramId, val);
        updateDisplayTexts();
    };
    addAndMakeVisible(lbl);
}

void DualDissonanceAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFF090406));

    // Layer 0: purely decorative background illustration (never intercepts clicks)
    if (backgroundImage.isValid())
        g.drawImage(backgroundImage, getLocalBounds().toFloat(),
                    juce::RectanglePlacement::stretchToFit);

    // Highlight active glow around the ♪ icon when DAW SYNC mode is enabled
    const auto& apvts = processorRef.getAPVTS();
    const bool syncOn = (activeModTarget == ModTarget::Up)
        ? (apvts.getRawParameterValue(dd::params::kUpSyncMode)->load() >= 0.5f)
        : (apvts.getRawParameterValue(dd::params::kDownSyncMode)->load() >= 0.5f);

    if (syncOn)
    {
        const auto iconBounds = syncToggleBtn.getBounds().toFloat();
        g.setColour(juce::Colour(0x44FF1F3D));
        g.fillRoundedRectangle(iconBounds.expanded(1.0f), 4.0f);
        g.setColour(juce::Colour(0xFFFF3D58));
        g.drawRoundedRectangle(iconBounds, 4.0f, 1.4f);
    }

    // Subtle crisp borders around VELOCIDAD & PROFUNDIDAD mini readouts
    for (auto* lbl : { &rateReadout, &amountReadout })
    {
        const auto r = lbl->getBounds().toFloat();
        g.setColour(juce::Colour(0x88FF2D48));
        g.drawRoundedRectangle(r, r.getHeight() * 0.35f, 1.0f);
    }
}

void DualDissonanceAudioProcessorEditor::resized()
{
    const auto area = getLocalBounds();
    const float sy = static_cast<float>(area.getHeight()) / kRefH;

    // Exact pixel-matched coordinates derived from Interfaz_gótica_de_demonio_neón.png (1678 x 937)
    downPitchSlider.setBounds(normRect(area,  177.0f, 386.0f, 102.0f, 102.0f));
    downMixSlider  .setBounds(normRect(area,  365.0f, 387.0f, 102.0f, 102.0f));
    upPitchSlider  .setBounds(normRect(area, 1319.0f, 390.0f, 104.0f, 104.0f));
    upMixSlider    .setBounds(normRect(area, 1507.0f, 388.0f, 100.0f, 100.0f));

    // Translucent glass window inside the painted chainsaw bezel
    masterMixSlider.setBounds(normRect(area,  841.0f, 572.0f, 260.0f, 260.0f));

    rateSlider     .setBounds(normRect(area,  716.0f, 821.0f, 110.0f, 110.0f));
    amountSlider   .setBounds(normRect(area,  969.0f, 822.0f, 108.0f, 108.0f));

    // Display plaques directly under the 4 upper knobs
    downPitchReadout.setBounds(normRect(area,  177.0f, 463.5f, 86.0f, 27.0f));
    downMixReadout  .setBounds(normRect(area,  365.0f, 464.5f, 86.0f, 27.0f));
    upPitchReadout  .setBounds(normRect(area, 1319.0f, 467.5f, 86.0f, 27.0f));
    upMixReadout    .setBounds(normRect(area, 1507.0f, 465.5f, 86.0f, 27.0f));

    // Crisp compact live readouts sitting cleanly above VELOCIDAD & PROFUNDIDAD nameplates
    rateReadout  .setBounds(normRect(area, 716.0f, 750.0f, 104.0f, 22.0f));
    amountReadout.setBounds(normRect(area, 969.0f, 750.0f,  76.0f, 22.0f));

    // Painted ♪ icon hotspot beside VELOCIDAD label
    syncToggleBtn.setBounds(normRect(area, 617.0f, 892.0f, 38.0f, 42.0f));

    // Discreet D | L | U voice-target selector inside the gothic center crest gap
    targetDownBtn.setBounds(normRect(area, 815.0f, 890.0f, 24.0f, 24.0f));
    targetLinkBtn.setBounds(normRect(area, 843.0f, 890.0f, 24.0f, 24.0f));
    targetUpBtn  .setBounds(normRect(area, 871.0f, 890.0f, 24.0f, 24.0f));

    // Subtle ALIGN DRY micro-switch on the dark top-left frame edge (off = zero latency)
    alignDryBtn.setBounds(normRect(area, 150.0f, 21.0f, 92.0f, 22.0f));

    const float plaqueFont = juce::jmax(10.0f, 19.0f * sy);
    for (auto* lbl : { &downPitchReadout, &downMixReadout, &upPitchReadout, &upMixReadout })
        lbl->setFont(juce::FontOptions(plaqueFont, juce::Font::bold));

    const float miniFont = juce::jmax(9.0f, 14.0f * sy);
    rateReadout.setFont(juce::FontOptions(miniFont, juce::Font::bold));
    amountReadout.setFont(juce::FontOptions(miniFont, juce::Font::bold));
}

void DualDissonanceAudioProcessorEditor::parameterChanged(const juce::String&, float)
{
    pendingModRefresh.store(true, std::memory_order_relaxed);
}

void DualDissonanceAudioProcessorEditor::setModTarget(ModTarget newTarget)
{
    activeModTarget = newTarget;
    targetDownBtn.setToggleState(newTarget == ModTarget::Down, juce::dontSendNotification);
    targetLinkBtn.setToggleState(newTarget == ModTarget::Link, juce::dontSendNotification);
    targetUpBtn  .setToggleState(newTarget == ModTarget::Up,   juce::dontSendNotification);
    syncModSlidersFromParams();
    updateSyncIconAppearance();
    updateDisplayTexts();
    repaint();
}

void DualDissonanceAudioProcessorEditor::syncModSlidersFromParams()
{
    suppressModCallbacks.store(true, std::memory_order_relaxed);

    const auto& apvts = processorRef.getAPVTS();
    const bool useUp = (activeModTarget == ModTarget::Up);

    const char* amtId  = useUp ? dd::params::kUpAmount   : dd::params::kDownAmount;
    const char* modeId = useUp ? dd::params::kUpSyncMode : dd::params::kDownSyncMode;
    const char* hzId   = useUp ? dd::params::kUpRateHz   : dd::params::kDownRateHz;
    const char* divId  = useUp ? dd::params::kUpRateSync : dd::params::kDownRateSync;

    amountSlider.setValue(apvts.getRawParameterValue(amtId)->load(), juce::dontSendNotification);

    const bool isSync = apvts.getRawParameterValue(modeId)->load() >= 0.5f;
    if (isSync)
    {
        const float divIdx = apvts.getRawParameterValue(divId)->load();
        const float norm = divIdx / static_cast<float>(dd::dsp::kSyncDivisions.size() - 1);
        rateSlider.setValue(juce::jlimit(0.0, 1.0, static_cast<double>(norm)), juce::dontSendNotification);
    }
    else
    {
        if (auto* p = apvts.getParameter(hzId))
            rateSlider.setValue(static_cast<double>(p->getValue()), juce::dontSendNotification);
    }

    suppressModCallbacks.store(false, std::memory_order_relaxed);
}

void DualDissonanceAudioProcessorEditor::applyRateFromSlider()
{
    if (suppressModCallbacks.load(std::memory_order_relaxed))
        return;

    auto& apvts = processorRef.getAPVTS();
    const float norm = static_cast<float>(rateSlider.getValue());

    auto writeVoice = [&](const char* modeId, const char* hzId, const char* divId)
    {
        const bool isSync = apvts.getRawParameterValue(modeId)->load() >= 0.5f;
        if (isSync)
        {
            const float maxIdx = static_cast<float>(dd::dsp::kSyncDivisions.size() - 1);
            const float snapped = std::round(norm * maxIdx) / maxIdx;
            setParamNormalized(apvts, divId, snapped);
        }
        else
        {
            setParamNormalized(apvts, hzId, norm);
        }
    };

    if (activeModTarget == ModTarget::Down || activeModTarget == ModTarget::Link)
        writeVoice(dd::params::kDownSyncMode, dd::params::kDownRateHz, dd::params::kDownRateSync);
    if (activeModTarget == ModTarget::Up || activeModTarget == ModTarget::Link)
        writeVoice(dd::params::kUpSyncMode, dd::params::kUpRateHz, dd::params::kUpRateSync);

    updateDisplayTexts();
}

void DualDissonanceAudioProcessorEditor::applyAmountFromSlider()
{
    if (suppressModCallbacks.load(std::memory_order_relaxed))
        return;

    auto& apvts = processorRef.getAPVTS();
    const float val = static_cast<float>(amountSlider.getValue());

    if (activeModTarget == ModTarget::Down || activeModTarget == ModTarget::Link)
        setParamPlainValue(apvts, dd::params::kDownAmount, val);
    if (activeModTarget == ModTarget::Up || activeModTarget == ModTarget::Link)
        setParamPlainValue(apvts, dd::params::kUpAmount, val);

    updateDisplayTexts();
}

void DualDissonanceAudioProcessorEditor::toggleSyncMode()
{
    auto& apvts = processorRef.getAPVTS();
    const bool useUp = (activeModTarget == ModTarget::Up);
    const char* refMode = useUp ? dd::params::kUpSyncMode : dd::params::kDownSyncMode;
    const bool nextSync = !(apvts.getRawParameterValue(refMode)->load() >= 0.5f);

    if (activeModTarget == ModTarget::Down || activeModTarget == ModTarget::Link)
        setParamNormalized(apvts, dd::params::kDownSyncMode, nextSync ? 1.0f : 0.0f);
    if (activeModTarget == ModTarget::Up || activeModTarget == ModTarget::Link)
        setParamNormalized(apvts, dd::params::kUpSyncMode, nextSync ? 1.0f : 0.0f);

    syncModSlidersFromParams();
    updateSyncIconAppearance();
    updateDisplayTexts();
    repaint();
}

void DualDissonanceAudioProcessorEditor::updateSyncIconAppearance()
{
    const auto& apvts = processorRef.getAPVTS();
    const bool useUp = (activeModTarget == ModTarget::Up);
    const bool isSync = apvts.getRawParameterValue(useUp ? dd::params::kUpSyncMode : dd::params::kDownSyncMode)->load() >= 0.5f;
    syncToggleBtn.setToggleState(isSync, juce::dontSendNotification);
}

void DualDissonanceAudioProcessorEditor::updateDisplayTexts()
{
    const auto& apvts = processorRef.getAPVTS();

    if (!downPitchReadout.isBeingEdited())
        downPitchReadout.setText(dd::params::formatDownCents(static_cast<float>(downPitchSlider.getValue()), 0),
                                 juce::dontSendNotification);
    if (!downMixReadout.isBeingEdited())
        downMixReadout.setText(dd::params::formatPercent(static_cast<float>(downMixSlider.getValue()), 0),
                               juce::dontSendNotification);
    if (!upPitchReadout.isBeingEdited())
        upPitchReadout.setText(dd::params::formatUpCents(static_cast<float>(upPitchSlider.getValue()), 0),
                               juce::dontSendNotification);
    if (!upMixReadout.isBeingEdited())
        upMixReadout.setText(dd::params::formatPercent(static_cast<float>(upMixSlider.getValue()), 0),
                             juce::dontSendNotification);

    const bool useUp = (activeModTarget == ModTarget::Up);
    const char* amtId  = useUp ? dd::params::kUpAmount   : dd::params::kDownAmount;
    const char* modeId = useUp ? dd::params::kUpSyncMode : dd::params::kDownSyncMode;
    const char* hzId   = useUp ? dd::params::kUpRateHz   : dd::params::kDownRateHz;
    const char* divId  = useUp ? dd::params::kUpRateSync : dd::params::kDownRateSync;

    const bool isSync = apvts.getRawParameterValue(modeId)->load() >= 0.5f;
    if (isSync)
    {
        const int idx = juce::roundToInt(apvts.getRawParameterValue(divId)->load());
        const auto& div = dd::dsp::getSyncDivision(idx);
        const int bpm = juce::roundToInt(processorRef.getHostBpm());
        rateReadout.setText(juce::String(div.label) + " · " + juce::String(bpm) + " BPM", juce::dontSendNotification);
    }
    else
    {
        const float hz = apvts.getRawParameterValue(hzId)->load();
        rateReadout.setText(dd::params::formatHz(hz, 0), juce::dontSendNotification);
    }

    const float amt = apvts.getRawParameterValue(amtId)->load();
    amountReadout.setText(dd::params::formatPercent(amt, 0), juce::dontSendNotification);
}

void DualDissonanceAudioProcessorEditor::timerCallback()
{
    if (pendingModRefresh.load(std::memory_order_relaxed)
        && !rateSlider.isMouseButtonDown()
        && !amountSlider.isMouseButtonDown())
    {
        pendingModRefresh.store(false, std::memory_order_relaxed);
        syncModSlidersFromParams();
        updateSyncIconAppearance();
    }

    // Feed live unipolar LFO position into the pitch knobs for subtle orbiting dot + neon glow
    const float downCents = processorRef.getLiveDownCents();
    const float upCents   = processorRef.getLiveUpCents();
    const float downLfo   = processorRef.getLiveDownLfo();
    const float upLfo     = processorRef.getLiveUpLfo();

    const float downAmt = processorRef.getAPVTS().getRawParameterValue(dd::params::kDownAmount)->load();
    const float upAmt   = processorRef.getAPVTS().getRawParameterValue(dd::params::kUpAmount)->load();

    if (downAmt > 0.5f)
    {
        const float normDown = juce::jlimit(0.0f, 1.0f, (downCents + 400.0f) / 400.0f);
        downPitchSlider.getProperties().set("livePitchNorm", normDown);
        downPitchSlider.getProperties().set("lfoGlow", downLfo);
    }
    else
    {
        downPitchSlider.getProperties().remove("livePitchNorm");
        downPitchSlider.getProperties().set("lfoGlow", 0.0f);
    }

    if (upAmt > 0.5f)
    {
        const float normUp = juce::jlimit(0.0f, 1.0f, upCents / 400.0f);
        upPitchSlider.getProperties().set("livePitchNorm", normUp);
        upPitchSlider.getProperties().set("lfoGlow", upLfo);
    }
    else
    {
        upPitchSlider.getProperties().remove("livePitchNorm");
        upPitchSlider.getProperties().set("lfoGlow", 0.0f);
    }

    updateDisplayTexts();
    downPitchSlider.repaint();
    upPitchSlider.repaint();
    masterMixSlider.repaint();
}
