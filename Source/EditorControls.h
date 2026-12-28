// The controls of the editor: knobs, switches, buttons, the strips under the header, and the guide.
#pragma once

#include "EditorStyle.h"
#include "PluginProcessor.h"

namespace kahol_ui
{
using APVTS = juce::AudioProcessorValueTreeState;
using namespace kahol;

constexpr float pi = juce::MathConstants<float>::pi;

//==============================================================================
struct KnobStyle
{
    juce::Colour ink, ink2, body, pointer, arc, track, halo;   // halo: behind the text, for knobs that sit on a drawing
    bool side = false;                                          // Dark Side: a ring of small lights instead of an arc
    bool operator== (const KnobStyle& o) const
    {
        return ink == o.ink && ink2 == o.ink2 && body == o.body && pointer == o.pointer && arc == o.arc && track == o.track && halo == o.halo && side == o.side;
    }
};

// The rotary part of a knob.
class Dial final : public juce::Slider
{
public:
    explicit Dial (const KnobStyle& s) : style (s) {}

    // A sideways swipe is for the row of pedals, not for the knob: it goes up to the parent.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown()) juce::Component::mouseWheelMove (e, w);
        else juce::Slider::mouseWheelMove (e, w);
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        const float u = juce::jmin (area.getWidth(), area.getHeight()) / 100.0f;
        const auto c = area.getCentre();
        const auto range = getRotaryParameters();
        const float pos = (float) valueToProportionOfLength (getValue());
        const float a0 = range.startAngleRadians, a1 = range.endAngleRadians, a = a0 + pos * (a1 - a0);
        auto disc = [&] (float r, float dy = 0.0f) { return juce::Rectangle<float> (2.0f * r * u, 2.0f * r * u).withCentre ({ c.x, c.y + dy * u }); };
        auto spoke = [&] (float angle, float from, float to, float width, juce::Colour colour, bool round)
        {
            juce::Path p;
            p.startNewSubPath (c.getPointOnCircumference (from * u, angle));
            p.lineTo (c.getPointOnCircumference (to * u, angle));
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (width * u, juce::PathStrokeType::curved, round ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt));
        };

        if (style.side)
        {
            const int lights = 28, lit = juce::roundToInt (pos * 27.0f) + (pos > 0.002f ? 1 : 0);
            for (int i = 0; i < lights; ++i)
                spoke (a0 + (a1 - a0) * (float) i / (float) (lights - 1), 39.0f, 48.0f, i < lit ? 4.0f : 3.4f, i < lit ? style.arc : style.track, false);
            g.setColour (style.body);
            g.fillEllipse (disc (33.0f));
            g.setColour (isMouseButtonDown() ? style.arc : juce::Colour (0xff4a474f));
            g.drawEllipse (disc (33.0f), juce::jmax (1.0f, 1.5f * u));
            g.setColour (juce::Colour (0xff121114));
            g.fillEllipse (disc (25.0f));
            spoke (a, 14.0f, 31.0f, 5.0f, style.pointer, false);
            return;
        }

        const juce::PathStrokeType stroke (6.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path track;
        track.addCentredArc (c.x, c.y, 45.0f * u, 45.0f * u, 0.0f, a0, a1, true);
        g.setColour (style.track);
        g.strokePath (track, stroke);
        if (pos > 0.004f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, 45.0f * u, 45.0f * u, 0.0f, a0, a, true);
            g.setColour (style.arc);
            g.strokePath (arc, stroke);
        }
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        g.fillEllipse (disc (35.0f, 2.5f));
        g.setColour (style.body);
        g.fillEllipse (disc (35.0f));
        spoke (a, 15.0f, 31.0f, 6.0f, style.pointer, true);
    }

private:
    const KnobStyle& style;
};

// A knob with its name and value: under it for the big ones, to its right for the small ones.
class Knob final : public juce::Component
{
public:
    enum class Text { below, beside };

    Knob (APVTS& state, int index, Text where, float labelPx, float valuePx)
        : text (where), labelSize (labelPx), valueSize (valuePx), label (kFloats[index].label), dial (style)
    {
        dial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        dial.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        dial.setRotaryParameters (pi * 1.25f, pi * 2.75f, true);
        dial.setMouseDragSensitivity (170);
        dial.setTitle (label);
        dial.onValueChange = [this] { repaint(); };
        addAndMakeVisible (dial);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, KaholProcessor::paramId (kFloats[index].key), dial);
        setInterceptsMouseClicks (false, true);
        setBufferedToImage (true);   // what moves behind a knob does not make it draw itself again
    }

    void setStyle (const KnobStyle& s)
    {
        if (s == style) return;
        style = s;
        repaint(); dial.repaint();
    }

    void setDialSize (int px) { dialSize = px; resized(); }
    int getDialSize() const   { return dialSize; }

    // The width the knob needs, text included.
    int idealWidth() const
    {
        const int words = (int) std::ceil (juce::jmax (textWidth (labelFont(), label), textWidth (valueFont(), "+10.0 dB")));
        return text == Text::below ? juce::jmax (dialSize, (int) std::ceil (textWidth (labelFont(), label))) : dialSize + 6 + words;
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto value = dial.getTextFromValue (dial.getValue());
        if (text == Text::below)
        {
            const float y = (float) dialSize + (labelSize >= 11.0f ? 4.0f : 2.0f);
            const auto labelRow = juce::Rectangle<float> (r.getX(), y, r.getWidth(), labelSize * 1.2f);
            g.setFont (labelFont());
            drawOver (g, label, labelRow, juce::Justification::centred, style.ink2, style.halo);
            g.setFont (valueFont());
            drawOver (g, value, juce::Rectangle<float> (r.getX(), labelRow.getBottom(), r.getWidth(), valueSize * 1.25f), juce::Justification::centred, style.ink, style.halo);
            return;
        }
        const float x = (float) dialSize + 5.0f, height = labelSize * 1.2f + valueSize * 1.2f, y = ((float) getHeight() - height) * 0.5f;
        g.setFont (labelFont());
        drawOver (g, label, { x, y, r.getWidth() - x, labelSize * 1.2f }, juce::Justification::centredLeft, style.ink2, style.halo);
        g.setFont (valueFont());
        drawOver (g, value, { x, y + labelSize * 1.2f, r.getWidth() - x, valueSize * 1.2f }, juce::Justification::centredLeft, style.ink, style.halo);
    }

    void resized() override
    {
        dial.setBounds (text == Text::below ? juce::Rectangle<int> ((getWidth() - dialSize) / 2, 0, dialSize, dialSize)
                                            : juce::Rectangle<int> (0, (getHeight() - dialSize) / 2, dialSize, dialSize));
    }

private:
    juce::Font labelFont() const { return uiFont (labelSize, Weight::bold, text == Text::below ? 0.05f : 0.0f); }
    juce::Font valueFont() const { return uiFont (valueSize, Weight::bold); }

    KnobStyle style;
    const Text text;
    const float labelSize, valueSize;
    juce::String label;
    Dial dial;
    int dialSize = 40;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
// A switch with two positions. It shows both names with the active one lit; where there is no room it shows the active one alone,
// and a click brings the other.
struct PillStyle
{
    juce::Colour ground, chip, chipText, text;
    float height = 26.0f, font = 10.0f, pad = 7.0f, radius = 13.0f, chipRadius = 10.0f;
    bool operator== (const PillStyle& o) const { return ground == o.ground && chip == o.chip && chipText == o.chipText && text == o.text && radius == o.radius; }
};

class Switch final : public juce::Button
{
public:
    Switch (APVTS& state, int index, bool showBoth, const PillStyle& s)
        : juce::Button (kBools[index].label), style (s), both (showBoth), offText (kBools[index].off), onText (kBools[index].on)
    {
        setClickingTogglesState (true);
        setTooltip (offText + " or " + onText);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, KaholProcessor::paramId (kBools[index].key), *this);
    }

    std::function<void()> onWidthChange;   // the short form is as wide as the name it shows

    void setStyle (const PillStyle& s) { if (! (s == style)) { style = s; repaint(); } }

    int idealWidth() const
    {
        const float w = both ? width (offText) + width (onText) : width (getToggleState() ? onText : offText);
        return (int) std::ceil (w + 6.0f);
    }

    void buttonStateChanged() override
    {
        if (! both && shownState != getToggleState() && onWidthChange) { shownState = getToggleState(); onWidthChange(); }
        shownState = getToggleState();
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (style.ground);
        g.fillRoundedRectangle (r, style.radius);
        auto inner = r.reduced (3.0f);
        const bool on = getToggleState();
        g.setFont (font());
        auto half = [&] (const juce::String& words, juce::Rectangle<float> area, bool lit)
        {
            if (lit) { g.setColour (style.chip); g.fillRoundedRectangle (area, style.chipRadius); }
            g.setColour (lit ? style.chipText : over ? style.text.brighter (0.4f) : style.text);
            g.drawText (words, area, juce::Justification::centred, false);
        };
        if (! both) { half (on ? onText : offText, inner, true); return; }
        const float share = width (offText) / (width (offText) + width (onText));
        const auto left = inner.removeFromLeft (inner.getWidth() * share);
        half (offText, left, ! on);
        half (onText, inner, on);
    }

private:
    juce::Font font() const { return uiFont (style.font, Weight::bold, 0.03f); }
    float width (const juce::String& words) const { return textWidth (font(), words) + 2.0f * style.pad; }

    PillStyle style;
    const bool both;
    bool shownState = false;
    juce::String offText, onText;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// A choice of several positions in the same pill, all names showing. The parameter is a knob from 0 to 1 that rests at even steps.
class Choice final : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    Choice (APVTS& state, int index, juce::StringArray positions, const PillStyle& s)
        : names (std::move (positions)), style (s),
          attachment (*state.getParameter (KaholProcessor::paramId (kFloats[index].key)), [this] (float v) { const int n = juce::roundToInt (v * (float) (names.size() - 1)); if (n != chosen) { chosen = n; repaint(); } })
    {
        setTitle (kFloats[index].label);
        setTooltip (names.joinIntoString (", ", 0, names.size() - 1) + " or " + names[names.size() - 1]);
        attachment.sendInitialUpdate();
    }

    void setStyle (const PillStyle& s) { if (! (s == style)) { style = s; repaint(); } }
    int idealWidth() const { float w = 6.0f; for (const auto& n : names) w += width (n); return (int) std::ceil (w); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (style.ground);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), style.radius);
        g.setFont (font());
        for (int i = 0; i < names.size(); ++i)
        {
            const auto area = place (i);
            if (i == chosen) { g.setColour (style.chip); g.fillRoundedRectangle (area, style.chipRadius); }
            g.setColour (i == chosen ? style.chipText : i == over ? style.text.brighter (0.4f) : style.text);
            g.drawText (names[i], area, juce::Justification::centred, false);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { hover (at (e.x)); }
    void mouseExit (const juce::MouseEvent&) override   { hover (-1); }
    void mouseDown (const juce::MouseEvent& e) override { pick (at (e.x)); }
    void pick (int i) { attachment.setValueAsCompleteGesture ((float) i / (float) (names.size() - 1)); }

private:
    juce::Font font() const { return uiFont (style.font, Weight::bold, 0.03f); }
    float width (const juce::String& words) const { return textWidth (font(), words) + 2.0f * style.pad; }
    juce::Rectangle<float> place (int i) const
    {
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        const float scale = r.getWidth() / juce::jmax (1.0f, (float) idealWidth() - 6.0f);
        for (int j = 0; j < i; ++j) r.removeFromLeft (width (names[j]) * scale);
        return r.removeFromLeft (width (names[i]) * scale);
    }
    int at (int x) const { for (int i = 0; i < names.size() - 1; ++i) if ((float) x < place (i).getRight()) return i; return names.size() - 1; }
    void hover (int i) { if (i != over) { over = i; repaint(); } }

    juce::StringArray names;
    PillStyle style;
    int chosen = 0, over = -1;
    juce::ParameterAttachment attachment;
};

// The footswitch of a pedal or an effect: a round light in the normal look, a glowing bar on the Dark Side.
class Footswitch final : public juce::Button
{
public:
    Footswitch (APVTS& state, int index, const Palette& p, juce::Colour glowColour) : juce::Button (kBools[index].label), pal (p), glow (glowColour)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, KaholProcessor::paramId (kBools[index].key), *this);
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const bool on = getToggleState();
        if (pal.side)
        {
            const auto bar = juce::Rectangle<float> (26.0f, 8.0f).withCentre (c);
            if (on)
                for (float grow : { 9.0f, 6.0f, 3.0f }) { g.setColour (glow.withAlpha (0.13f)); g.fillRoundedRectangle (bar.expanded (grow), grow); }
            g.setColour (on ? glow : over ? pal.offRing.brighter (0.25f) : pal.offRing);
            g.fillRect (bar);
            return;
        }
        const auto ring = juce::Rectangle<float> (24.0f, 24.0f).withCentre (c);
        if (on) { g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillEllipse (ring.translated (0.0f, 1.5f).expanded (0.5f)); }
        g.setColour (on ? juce::Colours::white : over ? pal.offRing.darker (0.12f) : pal.offRing);
        g.fillEllipse (ring);
        g.setColour (on ? juce::Colour (0xff1ed760) : pal.off);
        g.fillEllipse (ring.reduced (5.0f));
    }

private:
    const Palette& pal;
    juce::Colour glow;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

inline void drawPillSwitch (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool over, const Palette& pal)
{
    g.setColour (on ? pal.accent : (over ? pal.controlHover : pal.control));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);

    const float d = r.getHeight() - 4.0f;
    const juce::Rectangle<float> thumb (on ? r.getRight() - 2.0f - d : r.getX() + 2.0f, r.getY() + 2.0f, d, d);
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.fillEllipse (thumb.translated (0.0f, 1.0f));
    g.setColour (pal.side && on ? pal.bg : juce::Colours::white);
    g.fillEllipse (thumb);
}

// The same switch with no parameter behind it.
class PillSwitch final : public juce::Button
{
public:
    PillSwitch (const juce::String& name, const Palette& p) : juce::Button (name), pal (p) { setClickingTogglesState (true); }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        drawPillSwitch (g, getLocalBounds().toFloat(), getToggleState(), over, pal);
    }

private:
    const Palette& pal;
};

// One button of the board. A click loads its sound; holding it down stores the current sound there.
class SlotButton final : public juce::Button,
                         private juce::Timer
{
public:
    SlotButton (int number, const Palette& p) : juce::Button ("Sound " + juce::String (number)), pal (p), label (juce::String (number)) {}
    ~SlotButton() override { stopTimer(); }

    std::function<void()> onLoad, onStore;

    // true when the slot now needs another width
    bool setSound (const juce::String& name, bool active, bool armed)
    {
        if (name == sound && active == isActive && armed == isArmed) return false;
        const bool resize = name != sound;
        sound = name; isActive = active; isArmed = armed;
        setTitle ("Sound " + label + (name.isNotEmpty() ? ": " + name : juce::String()));
        repaint();
        return resize;
    }

    void flash()
    {
        flashTicks = 6;
        startTimer (120);
        repaint();
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool lit = isActive || flashTicks > 0;
        if (lit || over || down)
        {
            g.setColour (lit ? pal.ink : pal.control);
            g.fillRoundedRectangle (r, pal.radius);
        }
        if (isArmed && ! lit)
        {
            g.setColour (pal.ink2);
            g.drawRoundedRectangle (r.reduced (0.75f), pal.radius, 1.5f);
        }

        const auto colour = lit ? pal.bg : pal.ink2;
        auto area = getLocalBounds().reduced (padX, 0);
        g.setFont (numberFont());
        g.setColour (colour.withMultipliedAlpha (0.75f));
        g.drawText (label, area.removeFromLeft (numberWidth), juce::Justification::centredLeft, false);
        g.setColour (colour);
        g.setFont (nameFont());
        g.drawFittedText (shownName(), area, juce::Justification::centredLeft, 1, 0.8f);
    }

    // The slots share the row by the length of their names.
    int idealWidth() const { return 2 * padX + numberWidth + (int) std::ceil (textWidth (nameFont(), shownName())); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        held = false; flashTicks = 0;
        startTimer (650);
        juce::Button::mouseDown (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (flashTicks == 0) stopTimer();
        juce::Button::mouseUp (e);
    }

    using juce::Button::clicked;
    void clicked() override
    {
        if (held) { held = false; return; }   // that press was a hold, and it has already stored
        if (onLoad) onLoad();
    }

private:
    void timerCallback() override
    {
        if (flashTicks > 0)
        {
            if (--flashTicks == 0) stopTimer();
            repaint();
            return;
        }
        stopTimer();
        if (! isDown()) return;
        held = true;
        if (onStore) onStore();
        flash();
    }

    static constexpr int padX = 10, numberWidth = 14;
    static juce::Font numberFont() { return uiFont (13.0f, Weight::semibold); }
    static juce::Font nameFont()   { return uiFont (13.0f, Weight::semibold); }
    juce::String shownName() const { return flashTicks > 0 ? juce::String ("Stored") : sound.isEmpty() ? juce::String ("Empty") : sound; }

    const Palette& pal;
    juce::String label, sound;
    bool isActive = false, isArmed = false, held = false;
    int flashTicks = 0;
};

// Tuner read-out: the note, how far off it is, and a switch that silences the amp while tuning.
class TunerStrip final : public juce::Component
{
public:
    explicit TunerStrip (const Palette& p) : pal (p), mute ("Mute while tuning", p)
    {
        mute.setToggleState (true, juce::dontSendNotification);
        mute.onClick = [this] { if (onMuteChanged) onMuteChanged (mute.getToggleState()); };
        addAndMakeVisible (mute);
        down.setTitle ("Tune down half a tone"); up.setTitle ("Tune up half a tone");
        down.onClick = [this] { if (onTune) onTune (-1); };
        up.onClick = [this] { if (onTune) onTune (1); };
        addAndMakeVisible (down); addAndMakeVisible (up);
    }

    std::function<void (bool)> onMuteChanged;
    std::function<void (int)> onTune;   // -1 or +1 half tone

    // TUNE, in half tones. The tuner itself reads the guitar as it is, before TUNE.
    void setTune (int st)
    {
        if (st == tune) return;
        tune = st;
        repaint();
    }
    bool muted() const { return mute.getToggleState(); }

    void setReading (float hz)
    {
        if (hz > 0.0f)
        {
            const double n = 12.0 * std::log2 ((double) hz / 440.0) + 69.0;
            const int nearest = (int) std::lround (n);
            static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const bool wasHeard = note.isNotEmpty();
            note = juce::String (names[((nearest % 12) + 12) % 12]) + juce::String (nearest / 12 - 1);
            const float target = (float) ((n - nearest) * 100.0);
            cents = wasHeard ? 0.6f * cents + 0.4f * target : target;
            frequency = hz;
            quiet = 0;
        }
        else if (++quiet > 12)
        {
            note.clear();
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (pal.control);
        g.fillRoundedRectangle (r, pal.radius);

        const bool heard = note.isNotEmpty(), inTune = heard && std::abs (cents) < 4.0f;
        auto area = getLocalBounds().reduced (16, 0);
        g.setColour (pal.ink);
        g.setFont (displayFont (pal.side ? 26.0f : 20.0f, pal.side));
        g.drawText (heard ? note : juce::String ("--"), area.removeFromLeft (58), juce::Justification::centredLeft, false);

        // TUNE: - [ value ] +
        auto tuneArea = area.removeFromLeft (tuneWidth);
        tuneArea.removeFromLeft (26);
        tuneArea.removeFromRight (26);
        g.setFont (uiFont (9.5f, Weight::semibold, 0.05f));
        g.setColour (pal.ink2);
        g.drawText ("TUNE", tuneArea.withTrimmedBottom (getHeight() / 2), juce::Justification::centredBottom, false);
        g.setFont (uiFont (13.0f, Weight::semibold));
        g.setColour (tune != 0 ? pal.ink : pal.idle);
        g.drawText (tune == 0 ? juce::String ("0") : (tune > 0 ? "+" : "-") + juce::String (std::abs (tune)), tuneArea.withTrimmedTop (getHeight() / 2), juce::Justification::centredTop, false);
        area.removeFromLeft (12);

        auto right = area.removeFromRight (316);
        const auto bar = area.withTrimmedRight (20).toFloat().withSizeKeepingCentre ((float) area.getWidth() - 20.0f, 4.0f);
        g.setColour (pal.hairline);
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (pal.idle);
        g.fillRect (juce::Rectangle<float> (2.0f, 14.0f).withCentre (bar.getCentre()));
        if (heard)
        {
            const float x = bar.getX() + bar.getWidth() * juce::jlimit (0.02f, 0.98f, 0.5f + cents / 100.0f);
            g.setColour (inTune ? pal.good : pal.ink);
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ x, bar.getCentreY() }));
        }

        g.setFont (uiFont (12.0f, Weight::medium));
        g.setColour (inTune ? pal.good : pal.ink);
        g.drawText (heard ? juce::String (cents > 0.0f ? "+" : "") + juce::String (juce::roundToInt (cents)) + " ct" : juce::String ("0 ct"), right.removeFromLeft (64), juce::Justification::centredLeft, false);
        g.setColour (pal.idle);
        g.drawText (heard ? juce::String (frequency, 1) + " Hz" : juce::String ("0.0 Hz"), right.removeFromLeft (84), juce::Justification::centredLeft, false);
        g.setColour (pal.ink);
        g.drawText ("Mute while tuning", right.withTrimmedRight (46), juce::Justification::centredRight, false);
    }

    void resized() override
    {
        mute.setBounds (getWidth() - 16 - 36, (getHeight() - 21) / 2, 36, 21);
        down.setBounds (16 + 58, (getHeight() - 24) / 2, 24, 24);
        up.setBounds (16 + 58 + tuneWidth - 24, (getHeight() - 24) / 2, 24, 24);
    }

private:
    const Palette& pal;
    PillSwitch mute;
    juce::String note;
    float cents = 0, frequency = 0;
    int quiet = 0, tune = 0;
    static constexpr int tuneWidth = 104;
    juce::TextButton down { juce::String::fromUTF8 ("\xe2\x88\x92") }, up { "+" };
};

// One segment of a segmented control: a guitar, or a bank of the board.
class Segment final : public juce::Button
{
public:
    Segment (const juce::String& title, const Palette& p) : juce::Button (title), pal (p) {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();
        const float radius = pal.side ? 2.0f : 8.0f;
        if (on || over) { g.setColour (on ? pal.chip : pal.controlHover); g.fillRoundedRectangle (r, radius); }
        g.setColour (on ? pal.chipText : pal.ink2);
        g.setFont (uiFont (13.0f, Weight::semibold));
        g.drawText (getName(), getLocalBounds(), juce::Justification::centred, false);
    }

private:
    const Palette& pal;
};

// Input matching: listens while you play your hardest, then sets INPUT so that peak lands where the amps expect it.
class MatchStrip final : public juce::Component
{
public:
    explicit MatchStrip (const Palette& p) : pal (p)
    {
        cancel.setButtonText ("Cancel");
        cancel.onClick = [this] { if (onCancel) onCancel(); };
        addAndMakeVisible (cancel);
    }

    std::function<void()> onCancel;

    void listening (const juce::String& guitar, float peakDb, float progress)
    {
        text = "Play " + guitar + " as hard as you ever will";
        peak = peakDb; done = progress; result.clear();
        cancel.setVisible (true);
        repaint();
    }

    void finished (const juce::String& message)
    {
        result = message;
        cancel.setVisible (false);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (pal.control);
        g.fillRoundedRectangle (r, pal.radius);

        auto area = getLocalBounds().reduced (16, 0);
        g.setFont (uiFont (12.5f, Weight::medium));
        g.setColour (pal.ink);
        if (result.isNotEmpty())
        {
            g.drawText (result, area, juce::Justification::centredLeft, false);
            return;
        }

        area.removeFromRight (86);   // the Cancel button
        g.drawText (text, area.removeFromLeft (290), juce::Justification::centredLeft, false);

        // the loudest input so far
        const auto readout = area.removeFromRight (84);
        const auto bar = area.toFloat().withSizeKeepingCentre ((float) area.getWidth() - 24.0f, 4.0f);
        g.setColour (pal.hairline);
        g.fillRoundedRectangle (bar, 2.0f);
        const float level = juce::jlimit (0.0f, 1.0f, (peak + 60.0f) / 60.0f);
        if (level > 0.0f)
        {
            g.setColour (pal.accent);
            g.fillRoundedRectangle (bar.withWidth (juce::jmax (4.0f, bar.getWidth() * level)), 2.0f);
        }
        g.setColour (pal.idle);
        g.setFont (uiFont (12.0f, Weight::medium));
        g.drawText (peak > -90.0f ? juce::String (peak, 1) + " dB" : juce::String ("no signal"), readout, juce::Justification::centredRight, false);

        // time left, as a thin line along the bottom
        g.setColour (pal.accent);
        g.fillRect (juce::Rectangle<float> (r.getX() + 10.0f, r.getBottom() - 2.0f, (r.getWidth() - 20.0f) * juce::jlimit (0.0f, 1.0f, done), 2.0f));
    }

    void resized() override
    {
        cancel.setBounds (getWidth() - 16 - 70, (getHeight() - 24) / 2, 70, 24);
    }

private:
    const Palette& pal;
    juce::TextButton cancel;
    juce::String text, result;
    float peak = -100.0f, done = 0.0f;
};

//==============================================================================
// The guide: what everything does, what each amp is modelled on, and the keys.
struct GuideItem { const char* term; const char* text; };
struct GuideSection { const char* title; int column; std::vector<GuideItem> items; };

inline const std::vector<GuideSection>& guideSections()
{
   #if JUCE_MAC
    static const char* const bankKeys = "Cmd 1, Cmd 2";
   #else
    static const char* const bankKeys = "Ctrl 1, Ctrl 2";
   #endif
    static const std::vector<GuideSection> list = {
        { "How it works", 0, {
            { "", "The signal runs the way a real rig does: guitar, INPUT and GATE, the pedals from left to right, one amp (or several side by side), its cabinet and microphone, then the studio effects from left to right, and OUTPUT." },
            { "Order", "Drag a pedal or an effect by its name to change where it sits, and the sound changes with it: a wah into an overdrive is not the same as an overdrive into a wah. Every sound keeps its own order. A right click also moves it, and More puts the standard order back." },
            { "Colours", "What is on has colour, what is off is grey. The drawing behind each pedal follows its knobs and switches." },
            { "INPUT", "How hard the guitar hits the amps. It belongs to the guitar, not to the sound, so loading a sound never moves it." },
            { "GATE", "Closes the signal between phrases to hide hum and hiss. Raise it for high gain." },
            { "OUTPUT", "The final volume. It does not change the tone." } } },
        { "Touch", 0, {
            { "", "The amps and the overdrives answer to how hard you pick. Played softly they stay clean; as you dig in, the sound opens up and breaks into overdrive. Rolling the guitar's volume back cleans it up in the same way." },
            { "Where it breaks", "GAIN (VOLUME on GLASS) sets how hard you have to play before the sound breaks. The sounds on bank B are built around this." },
            { "Match input level", "Makes the break sit in the same place on every guitar. Choose the guitar, open More, pick Match input level and play your hardest strums for a few seconds." } } },
        { "Amps", 1, {
            { "GLASS", "40 W, one 15 inch speaker, open back. The classic American clean combo: scooped mids, glassy highs, deep lows. Clean around 4 to 5, on the edge of breakup from about 7. Key G." },
            { "HEADROOM", "100 W head, 2x12 closed back. A boutique-style clean amp with a huge clean range: full, wide and firm however hard you play, and the best base for pedals. BOOST pushes it over the edge. Key H." },
            { "EDGE", "50 W, 2x12 open back. A fat, mid-forward amp that lives on the edge of breakup and follows your picking more closely than the others. THICK fills out the mids. Key E." },
            { "STACK", "100 W head, 4x12 closed back. The British high-gain stack. CRUNCH is open classic-rock rhythm that cleans up when you pick lightly, LEAD is saturated and singing, TIGHT firms up the lows for fast riffs. Key S." },
            { "TRIO", "The three clean amps at once, each with the settings from its own tab. Here you balance them like faders on a mixer. Key T." },
            { "Dark Side", "The Dark Side look (the button at the top, the KAHOL logo or key 9) brings its own list of high-gain amps. Sounds made with any amp load in either look." },
            { "Moving graphics", "The drawings, the light of the amp and the light in the cable move while you play. To save CPU, open More and switch Moving graphics off. The drawings still follow the knobs, and the choice stays." },
            { "RAZOR", "120 W head, 4x12 closed back. Modern, tight high gain for fast, palm-muted riffs. TIGHT cuts the lows ahead of the gain stages, BRIGHT opens the top at lower gain. Key R." },
            { "IRON", "150 W head, 4x12 closed back. Heavy, saturated and deep. SCOOP is the deep mid cut of the classic heavy sound; FLAT keeps the mids for a thicker rhythm. DEEP adds weight to the low end. Key I." },
            { "VELVET", "50 W, 2x12 closed back. A singing lead amp: mid-forward, smooth on top, and the notes bloom and hold. LONG adds sustain, WARM rounds off the top. Key V." },
            { "DARK STACK", "STACK made for the Dark Side: a copy with its own settings, a hotter preamp and the third stage always in. TIGHT cuts the lows ahead of the gain, BRIGHT opens the top. Key S." },
            { "BLEND", "DARK STACK, RAZOR, IRON and VELVET at once, each with the settings from its own tab, balanced like faders on a mixer. Key B." } } },
        { "Pedals, before the amp", 1, {
            { "LIFT", "Clean boost of up to 20 dB that pushes the amp harder. GRIT adds a little hair of its own." },
            { "SWEEP", "Envelope filter: every pick stroke swings it open, and digging in swings it further. SENS sets how far, PEAK how sharp. VOICE goes from round and bassy at 0 to thin and quacky at 10. The switches choose direction, speed and range." },
            { "AMBER", "Transparent overdrive. Your clean sound always runs beside the driven one, so chords stay clear. At low GAIN it is a fine clean push for the amp; higher up it turns warm and vocal. TREBLE opens the top." },
            { "DUO", "Overdrive with two voices. MID keeps the lows tight and pushes the mids forward: use it for solos, or with GAIN low and LEVEL high to tighten a distorted amp. OPEN is fuller and closer to an amp breaking up." },
            { "SLAP", "Tape echo in front of the amp. The repeats get darker and softer as they go. A short TIME thickens; REPEATS near the top keep feeding themselves until you turn them down." },
            { "The + button", "Chooses the pedals on your board. A pedal you take off is switched off as well. Each sound remembers its own board; when there are more pedals than fit, swipe sideways to see the rest." },
            { "OCTA", "Octaves for single notes and for whole chords. SUB adds an octave down, UP an octave up, DRY sets your own note. SUB and UP together make an organ; a little SUB alone thickens a solo." },
            { "FUZZ", "The oldest kind of dirt: thick, woolly and singing. It hangs straight on the pickups, so rolling the guitar's volume back turns it from fuzz to a bright, almost clean sound. GERMANIUM is round and soft, SILICON brighter and fiercer. BIAS below the middle starves it until the notes sputter, above the middle makes it lopsided and vocal. It likes to come first." },
            { "CRY", "Wah. POSITION is the rocker, heel dark and toe bright; give it to an expression pedal or a MIDI controller to play it with your foot. Parked part way it is a voice for solos. AUTO rocks it on its own at SPEED." },
            { "PHASE", "Four-stage phaser. Slow SPEED for a wide swirl on riffs, fast for a wobble. REGEN makes it sharper and more vocal." },
            { "VIBE", "Lamp-style vibe: a lopsided, throbbing sweep. CHORUS mixes in the dry sound, VIBRATO bends the pitch only. It is at its best into an amp or a fuzz that is just breaking up." } } },
        { "Cabinet", 1, {
            { "Position", "Drag the microphone across the speaker: 0 is the centre (bright), 10 is the edge (round). A double click puts it back." },
            { "Distance", "Further away means less bass and more air." },
            { "IR", "The list holds the amp's own cabinet and the built-in impulse responses, and Load IR opens a file of your own. The microphone is part of an IR, so Position and Distance rest while one is in use." } } },
        { "Effects, after the microphone", 1, {
            { "SQUEEZE", "Optical compressor. It grabs gently and lets go in two steps, so notes bloom and sustain. SQUEEZE is how much, and the loudness stays put; 3 to 4 only smooths, past 7 it holds everything. The harder you lean on it, the slower it lets go." },
            { "SWAY", "Tremolo of the early sixties amps. AMP is the round volume pulse, and hard picking pushes through it; HARMONIC moves the lows and highs against each other for a softer, hollow swirl." },
            { "CHORUS", "Stereo chorus of the seventies: your sound on the left, a slowly moving copy on the right. RATE is the speed, DEPTH how far the pitch moves, MIX how wide it opens. VIBRATO bends the whole sound instead." },
            { "SPRING", "Spring reverb in the style of the sixties outboard units, with two long springs. DWELL is how hard the springs are hit: low is soft and clear, high is dense and drips on every pick." },
            { "ECHO", "Tape echo. Repeats get darker and softer as they go. Turning TIME changes the speed of the tape, so the repeats bend with it. Past 9 on REPEATS the echo feeds itself. 3 HEADS plays a rhythm of three repeats, the last one at TIME. PING bounces between left and right, and with 3 heads spreads them out." },
            { "SHIMMER", "An octave halo that grows out of your notes and rings on after them. Play gently and it stays thin; dig in and it opens. STRINGS swells like a bow, AIRY is high and wide, DARK is slow and deep. BLOOM is how long a note takes to open, short at 0 and long at 10; TONE makes the halo darker or brighter." },
            { "ROOM", "Studio reverb, PLATE or HALL. DECAY sets how long it rings." } } },
        { "Sounds, board and banks", 0, {
            { "Sounds", "The list holds the built-in sounds and your own. Save stores everything except INPUT and OUTPUT under a name, the order of the pedals and effects included. Delete is under More." },
            { "Board", "Eight buttons for the sounds you switch between. Click one to load it. To put the current sound on a button, press Store and then the button, or hold the button down." },
            { "Banks", "A and B are two boards of eight. Bank A runs from clean to heavy; bank B starts with sounds built around touch." } } },
        { "Guitars", 0, {
            { "", "Three guitars, each with its own INPUT. Choose the one you are holding and the level is right at once, while the sounds stay as they are. Rename a guitar from More." } } },
        { "Keys", 0, {
            { "1 to 8", "The buttons of the board." },
            { bankKeys, "Bank A, bank B." },
            { "G  H  E  S  T", "GLASS, HEADROOM, EDGE, STACK, TRIO." },
            { "S  R  I  V  B", "On the Dark Side: DARK STACK, RAZOR, IRON, VELVET, BLEND." },
            { "9", "Switches between the normal look and Dark Side. Each side comes back with the sound you left it on." },
            { "0", "The next guitar." },
            { "U", "Tuner, on and off. Its - and + retune the whole guitar half a tone at a time (TUNE)." },
            { "Shift L W A D P", "LIFT, SWEEP, AMBER, DUO, SLAP: each pedal on and off." },
            { "Shift O C Z F V", "OCTA, CRY, FUZZ, PHASE, VIBE." },
            { "Esc", "Closes this guide." },
            { "", "The keys always work in the standalone app. Inside a DAW they work only while the plugin window has the keyboard." } } }
    };
    return list;
}

// The text of the guide, set in two columns.
class GuidePage final : public juce::Component
{
public:
    explicit GuidePage (const Palette& p) : pal (p) {}

    void build (int width)
    {
        const int gap = 40;
        column = (width - gap) / 2;
        blocks.clear();
        int leftY = 0, rightY = 0;
        for (const auto& section : guideSections())
        {
            Block block;
            block.title = section.title;
            block.height = headingHeight;
            for (const auto& item : section.items)
            {
                juce::AttributedString text;
                text.setLineSpacing (2.5f);
                if (item.term[0] != 0) text.append (juce::String (item.term) + "   ", uiFont (12.5f, Weight::semibold), pal.ink);
                text.append (juce::String (item.text), uiFont (12.5f), pal.ink2);
                auto layout = std::make_unique<juce::TextLayout>();
                layout->createLayout (text, (float) column);
                block.height += (int) std::ceil (layout->getHeight()) + itemGap;
                block.lines.push_back (std::move (layout));
            }
            block.height += sectionGap;
            int& y = section.column == 0 ? leftY : rightY;   // how to use it on the left, what each thing is on the right
            block.x = section.column * (column + gap);
            block.y = y;
            y += block.height;
            blocks.push_back (std::move (block));
        }
        setSize (width, juce::jmax (leftY, rightY));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& block : blocks)
        {
            g.setColour (pal.ink);
            g.setFont (displayFont (pal.side ? 21.0f : 16.0f, pal.side));
            g.drawText (block.title, juce::Rectangle<int> (block.x, block.y, column, headingHeight - 8), juce::Justification::centredLeft, false);
            float y = (float) (block.y + headingHeight);
            for (const auto& line : block.lines)
            {
                line->draw (g, juce::Rectangle<float> ((float) block.x, y, (float) column, line->getHeight() + 2.0f));
                y += std::ceil (line->getHeight()) + (float) itemGap;
            }
        }
    }

private:
    static constexpr int headingHeight = 32, itemGap = 9, sectionGap = 20;
    struct Block { juce::String title; std::vector<std::unique_ptr<juce::TextLayout>> lines; int x = 0, y = 0, height = 0; };
    const Palette& pal;
    std::vector<Block> blocks;
    int column = 400;
};

class GuidePanel final : public juce::Component
{
public:
    explicit GuidePanel (const Palette& p) : pal (p), page (p)
    {
        close.setButtonText ("Close");
        close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (close);
        view.setViewedComponent (&page, false);
        view.setScrollBarsShown (true, false);
        view.setScrollBarThickness (8);
        addAndMakeVisible (view);
    }

    std::function<void()> onClose;

    void refresh()
    {
        page.build (view.getWidth() - 20);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (pal.bg);
        g.setColour (pal.ink);
        g.setFont (displayFont (pal.side ? 44.0f : 33.0f, pal.side, true));
        g.drawText ("Guide", juce::Rectangle<int> (24, 0, 300, 76), juce::Justification::centredLeft, false);
        g.setColour (pal.hairline);
        g.fillRect (juce::Rectangle<float> (24.0f, 75.5f, (float) getWidth() - 48.0f, 1.0f));
    }

    void resized() override
    {
        close.setBounds (getWidth() - 24 - 70, 24, 70, 28);
        view.setBounds (24, 96, getWidth() - 36, getHeight() - 96 - 16);
        refresh();
    }

    void mouseDown (const juce::MouseEvent&) override {}   // clicks stop here instead of reaching the controls underneath

private:
    const Palette& pal;
    GuidePage page;
    juce::Viewport view;
    juce::TextButton close;
};

//==============================================================================
// Input and output level. A bar that turns red says the signal is too hot.
class Meter final : public juce::Component
{
public:
    explicit Meter (const Palette& p) : pal (p) {}

    void push (float in, float out)
    {
        auto step = [] (float& level, float& clip, float v, float limit)
        {
            level = juce::jmax (v, level * 0.853f);
            clip = v > limit ? 1.0f : clip * 0.944f;
        };
        step (inLevel, inClip, in, 0.97f);
        step (outLevel, outClip, out, 0.92f);
        // draws only when a bar has moved by half a pixel
        const std::array<int, 4> next { juce::roundToInt (2.0f * width (inLevel)), juce::roundToInt (2.0f * width (outLevel)), inClip > 0.3f, outClip > 0.3f };
        if (next == drawn) return;
        drawn = next;
        repaint();
    }

    juce::Colour light;   // of the bars on the Dark Side

    void paint (juce::Graphics& g) override
    {
        auto row = [&] (const char* name, float y, float level, float clip)
        {
            g.setFont (uiFont (11.0f, Weight::bold));
            g.setColour (pal.ink2);
            g.drawText (name, juce::Rectangle<float> (0.0f, y, 30.0f, 14.0f), juce::Justification::centredLeft, false);
            const auto bar = juce::Rectangle<float> (30.0f, y + 4.0f, (float) getWidth() - 30.0f, 6.0f);
            const float r = pal.side ? 1.0f : 3.0f;
            g.setColour (pal.control);
            g.fillRoundedRectangle (bar, r);
            const float w = width (level);
            if (clip <= 0.3f && w <= 1.0f) return;
            g.setColour (clip > 0.3f ? pal.hot : pal.side ? light : pal.good);
            g.fillRoundedRectangle (clip > 0.3f ? bar : bar.withWidth (juce::jmax (4.0f, w)), r);
        };
        row ("IN", 0.0f, inLevel, inClip);
        row ("OUT", 20.0f, outLevel, outClip);
    }

private:
    float width (float level) const { return ((float) getWidth() - 30.0f) * juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (level, -60.0f) + 54.0f) / 54.0f); }

    const Palette& pal;
    float inLevel = 0, outLevel = 0, inClip = 0, outClip = 0;
    std::array<int, 4> drawn {};
};
} // namespace kahol_ui
