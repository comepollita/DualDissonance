#include "UI/DissonanceLookAndFeel.h"

#include <cmath>

DissonanceLookAndFeel::DissonanceLookAndFeel()
{
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFFFD8DC));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, juce::Colour(0xFFFFD8DC));
    setColour(juce::TextEditor::textColourId, juce::Colour(0xFFFFFFFF));
    setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xEE120A0D));
    setColour(juce::TextEditor::highlightColourId, juce::Colour(0xAAFF2340));
    setColour(juce::TextEditor::outlineColourId, juce::Colour(0xCCFF2A45));
    setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xFFFF5568));
}

void DissonanceLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                             int x, int y, int width, int height,
                                             float sliderPosProportional,
                                             float rotaryStartAngle,
                                             float rotaryEndAngle,
                                             juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x),
                                               static_cast<float>(y),
                                               static_cast<float>(width),
                                               static_cast<float>(height));

    const bool isMaster = slider.getProperties().getWithDefault("isMasterDial", false);
    if (isMaster)
        drawMasterGlassDial(g, bounds, sliderPosProportional, rotaryStartAngle, rotaryEndAngle, slider);
    else
        drawStandardMetallicKnob(g, bounds, sliderPosProportional, rotaryStartAngle, rotaryEndAngle, slider);
}

void DissonanceLookAndFeel::drawStandardMetallicKnob(juce::Graphics& g,
                                                     juce::Rectangle<float> bounds,
                                                     float sliderPos,
                                                     float startAngle,
                                                     float endAngle,
                                                     juce::Slider& slider)
{
    const auto centre = bounds.getCentre();
    const float outerR = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float ringR  = outerR * 0.90f;
    const float capR   = outerR * 0.77f;
    const float angle  = startAngle + sliderPos * (endAngle - startAngle);

    const bool bipolarZeroRight = slider.getProperties().getWithDefault("arcFromRight", false);
    const bool isHovered = slider.isMouseOverOrDragging();
    const float lfoGlow = static_cast<float>(slider.getProperties().getWithDefault("lfoGlow", 0.0));

    // 1. Dark recessed outer track covering the static baked-in neon arc cleanly
    juce::Path bgTrack;
    bgTrack.addCentredArc(centre.x, centre.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour(juce::Colour(0xE812070A));
    g.strokePath(bgTrack, juce::PathStrokeType(outerR * 0.145f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour(juce::Colour(0x88381018));
    g.strokePath(bgTrack, juce::PathStrokeType(outerR * 0.085f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Active crimson neon arc
    const float arcStart = bipolarZeroRight ? endAngle : startAngle;
    const float arcA = juce::jmin(arcStart, angle);
    const float arcB = juce::jmax(arcStart, angle);
    if (arcB - arcA > 0.01f)
    {
        juce::Path activeArc;
        activeArc.addCentredArc(centre.x, centre.y, ringR, ringR, 0.0f, arcA, arcB, true);

        const float glowBoost = isHovered ? 1.25f : (1.0f + 0.35f * lfoGlow);
        g.setColour(juce::Colour(0xFFFF1F3D).withAlpha(juce::jlimit(0.0f, 1.0f, 0.28f * glowBoost)));
        g.strokePath(activeArc, juce::PathStrokeType(outerR * 0.19f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(juce::Colour(0xFFFF304B).withAlpha(0.95f));
        g.strokePath(activeArc, juce::PathStrokeType(outerR * 0.095f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(juce::Colour(0xFFFFC5CD).withAlpha(0.85f));
        g.strokePath(activeArc, juce::PathStrokeType(outerR * 0.032f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. Inner metallic bevel rim
    const float rimR = capR * 1.06f;
    g.setColour(juce::Colour(0xFF0A080A));
    g.fillEllipse(centre.x - rimR, centre.y - rimR, rimR * 2.0f, rimR * 2.0f);

    juce::ColourGradient bevelGrad(juce::Colour(0xFF706B70), centre.x - rimR * 0.6f, centre.y - rimR * 0.8f,
                                   juce::Colour(0xFF1A161A), centre.x + rimR * 0.6f, centre.y + rimR * 0.8f, false);
    g.setGradientFill(bevelGrad);
    g.drawEllipse(centre.x - capR * 1.02f, centre.y - capR * 1.02f, capR * 2.04f, capR * 2.04f, outerR * 0.04f);

    // 4. Opaque dark brushed-metal rotating cap (fully masks static artwork beneath)
    juce::ColourGradient capGrad(juce::Colour(0xFF2E2A2E), centre.x - capR * 0.4f, centre.y - capR * 0.55f,
                                 juce::Colour(0xFF0F0D10), centre.x + capR * 0.5f, centre.y + capR * 0.65f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);

    // Subtle brushed highlight wedge rotating with knob angle
    {
        juce::Graphics::ScopedSaveState state(g);
        g.addTransform(juce::AffineTransform::rotation(angle, centre.x, centre.y));
        juce::ColourGradient sheen(juce::Colour(0x28FFFFFF), centre.x, centre.y - capR,
                                   juce::Colour(0x00FFFFFF), centre.x, centre.y, false);
        g.setGradientFill(sheen);
        juce::Path wedge;
        wedge.addPieSegment(centre.x - capR * 0.96f, centre.y - capR * 0.96f,
                            capR * 1.92f, capR * 1.92f, -0.55f, 0.55f, 0.0f);
        g.fillPath(wedge);

        // Opposite dark reflection wedge
        juce::Path darkWedge;
        darkWedge.addPieSegment(centre.x - capR * 0.96f, centre.y - capR * 0.96f,
                                capR * 1.92f, capR * 1.92f,
                                juce::MathConstants<float>::pi - 0.55f,
                                juce::MathConstants<float>::pi + 0.55f, 0.0f);
        g.setColour(juce::Colour(0x28000000));
        g.fillPath(darkWedge);

        // Subtle fine inner groove ring
        g.setColour(juce::Colour(0x30FFFFFF));
        g.drawEllipse(centre.x - capR * 0.68f, centre.y - capR * 0.68f, capR * 1.36f, capR * 1.36f, 0.8f);

        // Glowing indicator needle notch
        const float notchW = juce::jmax(2.0f, outerR * 0.075f);
        const float notchTop = centre.y - capR * 0.95f;
        const float notchLen = capR * 0.56f;

        g.setColour(juce::Colour(0x88FF2340));
        g.fillRoundedRectangle(centre.x - notchW * 1.1f, notchTop - 1.0f, notchW * 2.2f, notchLen + 2.0f, notchW);

        g.setColour(isHovered ? juce::Colour(0xFFFFFFFF) : juce::Colour(0xFFFFDCE1));
        g.fillRoundedRectangle(centre.x - notchW * 0.45f, notchTop, notchW * 0.9f, notchLen, notchW * 0.45f);
    }

    // Center micro-cap pin
    const float pinR = capR * 0.09f;
    g.setColour(juce::Colour(0xFF1A1518));
    g.fillEllipse(centre.x - pinR, centre.y - pinR, pinR * 2.0f, pinR * 2.0f);

    // Optional live LFO indicator dot orbiting outer edge on DOWN/UP PITCH
    if (slider.getProperties().contains("livePitchNorm"))
    {
        const float liveNorm = static_cast<float>(slider.getProperties()["livePitchNorm"]);
        const float liveAngle = startAngle + juce::jlimit(0.0f, 1.0f, liveNorm) * (endAngle - startAngle);
        const float px = centre.x + std::sin(liveAngle) * ringR;
        const float py = centre.y - std::cos(liveAngle) * ringR;
        const float dotR = juce::jmax(2.4f, outerR * 0.068f);
        g.setColour(juce::Colour(0xAAFF405A));
        g.fillEllipse(px - dotR * 1.6f, py - dotR * 1.6f, dotR * 3.2f, dotR * 3.2f);
        g.setColour(juce::Colour(0xFFFFFFFF));
        g.fillEllipse(px - dotR * 0.65f, py - dotR * 0.65f, dotR * 1.3f, dotR * 1.3f);
    }
}

void DissonanceLookAndFeel::drawMasterGlassDial(juce::Graphics& g,
                                                juce::Rectangle<float> bounds,
                                                float sliderPos,
                                                float startAngle,
                                                float endAngle,
                                                juce::Slider& slider)
{
    const auto centre = bounds.getCentre();
    const float glassR = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float arcR   = glassR * 0.945f;
    const float angle  = startAngle + sliderPos * (endAngle - startAngle);
    const bool isHovered = slider.isMouseOverOrDragging();

    // 1. Subtle smoked translucent lens tint so the character artwork remains clearly visible behind
    juce::ColourGradient glassTint(juce::Colour(0x18100A0C), centre.x, centre.y,
                                   juce::Colour(0x460B0407), centre.x, centre.y + glassR, true);
    g.setGradientFill(glassTint);
    g.fillEllipse(centre.x - glassR, centre.y - glassR, glassR * 2.0f, glassR * 2.0f);

    // Subtle upper-left specular glass reflection crescent
    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addEllipse(centre.x - glassR, centre.y - glassR, glassR * 2.0f, glassR * 2.0f);
        g.reduceClipRegion(clip);

        juce::ColourGradient spec(juce::Colour(0x28FFE4E8), centre.x - glassR * 0.45f, centre.y - glassR * 0.72f,
                                  juce::Colour(0x00FFFFFF), centre.x + glassR * 0.1f, centre.y - glassR * 0.05f, false);
        g.setGradientFill(spec);
        g.fillEllipse(centre.x - glassR * 0.92f, centre.y - glassR * 1.02f, glassR * 1.65f, glassR * 1.05f);
    }

    // 2. Delicate inner bezel vignette
    g.setColour(juce::Colour(0x55000000));
    g.drawEllipse(centre.x - glassR + 1.5f, centre.y - glassR + 1.5f, (glassR - 1.5f) * 2.0f, (glassR - 1.5f) * 2.0f, 3.0f);

    // 3. Minimal tick marks around the inner glass perimeter
    constexpr int numTicks = 21;
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(numTicks - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const bool major = (i % 5 == 0);
        const float rOuter = glassR * 0.98f;
        const float rInner = glassR * (major ? 0.905f : 0.94f);
        const float x0 = centre.x + std::sin(a) * rInner;
        const float y0 = centre.y - std::cos(a) * rInner;
        const float x1 = centre.x + std::sin(a) * rOuter;
        const float y1 = centre.y - std::cos(a) * rOuter;

        g.setColour(t <= sliderPos + 0.001f ? juce::Colour(0xFFFF5268).withAlpha(major ? 0.95f : 0.7f)
                                            : juce::Colour(0x66FFFFFF).withAlpha(major ? 0.55f : 0.25f));
        g.drawLine(x0, y0, x1, y1, major ? 1.8f : 1.0f);
    }

    // 4. Translucent crimson neon progress arc inside the glass edge
    juce::Path bgArc;
    bgArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour(juce::Colour(0x38FF1F3D));
    g.strokePath(bgArc, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (sliderPos > 0.005f)
    {
        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour(juce::Colour(0x55FF1A3A));
        g.strokePath(valArc, juce::PathStrokeType(isHovered ? 9.5f : 7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(0xEEFF334E));
        g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 5. Sleek rotating gothic glowing needle + hollow crimson pivot ring (matches mockup aesthetic!)
    {
        juce::Graphics::ScopedSaveState state(g);
        g.addTransform(juce::AffineTransform::rotation(angle, centre.x, centre.y));

        const float pivotOuterR = glassR * 0.115f;
        const float tipY = centre.y - glassR * 0.87f;
        const float tailY = centre.y + glassR * 0.22f;

        juce::Path needle;
        needle.startNewSubPath(centre.x, tipY);
        needle.lineTo(centre.x + glassR * 0.026f, centre.y - pivotOuterR * 0.7f);
        needle.lineTo(centre.x, tailY);
        needle.lineTo(centre.x - glassR * 0.026f, centre.y - pivotOuterR * 0.7f);
        needle.closeSubpath();

        // Neon glow pass
        g.setColour(juce::Colour(0xFFFF1E3D).withAlpha(isHovered ? 0.52f : 0.36f));
        g.strokePath(needle, juce::PathStrokeType(6.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        g.fillPath(needle);

        // Crisp luminous core
        juce::ColourGradient needleGrad(juce::Colour(0xFFFFFFFF), centre.x, tipY,
                                        juce::Colour(0xFFFF8898), centre.x, centre.y, false);
        g.setGradientFill(needleGrad);
        g.fillPath(needle);

        // Hollow central ring pivot
        g.setColour(juce::Colour(0x55FF2040));
        g.fillEllipse(centre.x - pivotOuterR * 1.3f, centre.y - pivotOuterR * 1.3f,
                      pivotOuterR * 2.6f, pivotOuterR * 2.6f);

        g.setColour(juce::Colour(0xCC180A0E));
        g.fillEllipse(centre.x - pivotOuterR * 0.82f, centre.y - pivotOuterR * 0.82f,
                      pivotOuterR * 1.64f, pivotOuterR * 1.64f);

        g.setColour(juce::Colour(0xFFFF7A8C));
        g.drawEllipse(centre.x - pivotOuterR * 0.86f, centre.y - pivotOuterR * 0.86f,
                      pivotOuterR * 1.72f, pivotOuterR * 1.72f, 2.4f);
    }

    // 6. Subtle floating percentage readout inside the bottom glass arch
    const int pct = juce::roundToInt(slider.getValue());
    const auto textRect = juce::Rectangle<float>(centre.x - glassR * 0.42f,
                                                 centre.y + glassR * 0.56f,
                                                 glassR * 0.84f,
                                                 glassR * 0.22f);
    g.setColour(juce::Colour(isHovered ? 0xCC16080C : 0x7712060A));
    g.fillRoundedRectangle(textRect, textRect.getHeight() * 0.45f);
    g.setColour(juce::Colour(isHovered ? 0xCCFF3B56 : 0x55FF3B56));
    g.drawRoundedRectangle(textRect, textRect.getHeight() * 0.45f, 1.0f);

    g.setFont(juce::FontOptions(textRect.getHeight() * 0.70f, juce::Font::bold));
    g.setColour(juce::Colour(isHovered ? 0xFFFFFFFF : 0xEEFFD6DC));
    g.drawText(juce::String(pct) + "%", textRect.toNearestInt(), juce::Justification::centred, false);
}

void DissonanceLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    g.fillAll(label.findColour(juce::Label::backgroundColourId));

    if (!label.isBeingEdited())
    {
        const auto textArea = label.getLocalBounds();
        g.setFont(label.getFont());

        // Subtle crimson text glow for crisp gothic readability
        g.setColour(juce::Colour(0x66FF2040));
        g.drawFittedText(label.getText(), textArea.translated(0, 1), label.getJustificationType(), 1, 0.75f);

        g.setColour(label.findColour(juce::Label::textColourId));
        g.drawFittedText(label.getText(), textArea, label.getJustificationType(), 1, 0.75f);
    }
}
