#include "PluginEditor.h"

namespace
{
using APVTS = juce::AudioProcessorValueTreeState;
using namespace kahol;

const float pi = juce::MathConstants<float>::pi;

//==============================================================================
// Colours. One palette for the window in light mode, one for dark mode, and a white-on-colour palette for the amp tiles.
struct Palette
{
    juce::Colour bg, surface, ink, ink2, ink3, hairline, accent, onAccent, control, controlHover, idle, chip, chipText, chipText2, knob, knobEdge, hot, good;
    bool shadows = true;
};

Palette lightPalette()
{
    Palette p;
    p.bg = juce::Colour (0xffe9ebf0);       p.surface = juce::Colour (0xfff9fafb);
    p.ink = juce::Colour (0xff1d1d1f);      p.ink2 = juce::Colour (0xff6e6e73);          p.ink3 = juce::Colour (0xffa1a1a6);
    p.hairline = juce::Colour (0xffc9cdd4); p.accent = juce::Colour (0xff0066d6);        p.onAccent = juce::Colour (0xffffffff);
    p.control = juce::Colour (0xffdfe2e8);  p.controlHover = juce::Colour (0xffd2d6de);
    p.chip = juce::Colour (0xffffffff);     p.chipText = p.ink;                          p.chipText2 = p.ink2;
    p.idle = juce::Colour (0xff636366);
    p.knob = juce::Colour (0xffffffff);     p.knobEdge = juce::Colours::black.withAlpha (0.10f);
    p.hot = juce::Colour (0xffd70015);      p.good = juce::Colour (0xff1d8a3c);
    return p;
}

// Dark Side: charcoal ground, steel panels, one warm accent.
Palette darkSidePalette()
{
    Palette p;
    p.bg = juce::Colour (0xff15171a);       p.surface = juce::Colour (0xff1f2226);
    p.ink = juce::Colour (0xffe6e8eb);      p.ink2 = juce::Colour (0xff9aa1a9);          p.ink3 = juce::Colour (0xff5d646d);
    p.hairline = juce::Colour (0xff353a41); p.accent = juce::Colour (0xffe0792b);        p.onAccent = juce::Colour (0xff1a1000);
    p.control = juce::Colour (0xff272b31);  p.controlHover = juce::Colour (0xff31363d);
    // the selected side of a switch or tab is lit in the accent, so it reads at a glance against the steel
    p.chip = p.accent;                      p.chipText = juce::Colour (0xff1a1000);      p.chipText2 = juce::Colour (0xff3a2208);
    p.idle = p.ink2;
    p.knob = juce::Colour (0xff3a3f46);     p.knobEdge = juce::Colours::white.withAlpha (0.10f);
    p.hot = juce::Colour (0xffff5a4e);      p.good = juce::Colour (0xff6fcf7a);
    return p;
}

Palette darkPalette()
{
    Palette p;
    p.bg = juce::Colour (0xff000000);       p.surface = juce::Colour (0xff1d1d1f);
    p.ink = juce::Colour (0xfff5f5f7);      p.ink2 = juce::Colour (0xffa1a1a6);          p.ink3 = juce::Colour (0xff6e6e73);
    p.hairline = juce::Colour (0xff424245); p.accent = juce::Colour (0xff3d9eff);        p.onAccent = juce::Colour (0xff001a36);
    p.control = juce::Colour (0xff2c2c2e);  p.controlHover = juce::Colour (0xff3a3a3c);
    p.chip = juce::Colour (0xff636366);     p.chipText = p.ink;                          p.chipText2 = p.ink;
    p.idle = p.ink2;
    p.knob = juce::Colour (0xff48484a);     p.knobEdge = juce::Colours::white.withAlpha (0.14f);
    p.hot = juce::Colour (0xffff453a);      p.good = juce::Colour (0xff30d158);
    return p;
}

Palette tilePalette (juce::Colour deep)
{
    const auto white = juce::Colours::white;
    Palette p;
    p.bg = deep;                            p.surface = deep;
    p.ink = white;                          p.ink2 = white.withAlpha (0.9f);             p.ink3 = white.withAlpha (0.45f);
    p.hairline = white.withAlpha (0.22f);   p.accent = white;                            p.onAccent = deep;
    p.control = white.withAlpha (0.16f);    p.controlHover = white.withAlpha (0.24f);
    p.chip = white;                         p.chipText = deep;                           p.chipText2 = deep;
    p.idle = white;
    p.knob = white.withAlpha (0.18f);       p.knobEdge = white.withAlpha (0.34f);
    p.hot = juce::Colour (0xffff453a);      p.good = white;
    p.shadows = false;
    return p;
}

//==============================================================================
// Type. The platform's own interface family, with whichever weights it really has.
enum class Weight { regular, medium, semibold, bold };

struct Family { juce::String name, regular, medium, semibold, bold; };

const Family& family()
{
    static const Family chosen = []
    {
       #if JUCE_MAC
        const juce::StringArray candidates { "Helvetica Neue", "Helvetica", "Arial" };
       #elif JUCE_WINDOWS
        const juce::StringArray candidates { "Segoe UI", "Arial" };
       #else
        const juce::StringArray candidates { "Inter", "Noto Sans", "DejaVu Sans", "Liberation Sans" };
       #endif

        auto pick = [] (const juce::StringArray& styles, std::initializer_list<const char*> wanted)
        {
            for (auto* w : wanted)
                if (styles.contains (w, true)) return juce::String (w);
            return juce::String ("Regular");
        };

        for (auto& name : candidates)
        {
            const auto styles = juce::Font::findAllTypefaceStyles (name);
            if (styles.isEmpty()) continue;
            return Family { name,
                            pick (styles, { "Regular", "Book", "Roman" }),
                            pick (styles, { "Medium", "Semibold", "Semi Bold", "SemiBold", "Regular", "Book" }),
                            pick (styles, { "Semibold", "Semi Bold", "SemiBold", "Medium", "Bold" }),
                            pick (styles, { "Bold", "Semibold", "Semi Bold", "SemiBold" }) };
        }
        return Family { juce::Font::getDefaultSansSerifFontName(), "Regular", "Regular", "Bold", "Bold" };
    }();
    return chosen;
}

// On a Mac the interface uses the system font itself (San Francisco), which is one variable font with a weight axis.
struct SystemFaces { juce::Typeface::Ptr regular, medium, semibold, bold; };

const SystemFaces& systemFaces()
{
    static const SystemFaces faces = []
    {
        SystemFaces result;
        juce::Typeface::Ptr base;
       #if JUCE_MAC
        base = juce::Typeface::findSystemTypeface();
       #elif defined (KAHOL_TEST_FONT_FILE)
        juce::MemoryBlock data;                                  // test builds: any variable font stands in for the system one
        if (juce::File (KAHOL_TEST_FONT_FILE).loadFileAsData (data)) base = juce::Typeface::createSystemTypefaceFor (data.getData(), data.getSize());
       #endif
        if (base == nullptr) return result;

        const juce::FontFeatureTag weightAxis ("wght");
        bool hasWeights = false;
        for (const auto tag : base->getSupportedVariables()) hasWeights = hasWeights || tag == weightAxis;
        if (! hasWeights) return result;

        auto at = [&] (float weight) -> juce::Typeface::Ptr
        {
            const juce::FontVariableSetting settings[] { { weightAxis, weight } };
            auto face = base->cloneWithVariableSettings (settings);
            return face != nullptr ? face : base;
        };
        result.regular = at (400.0f); result.medium = at (510.0f); result.semibold = at (590.0f); result.bold = at (700.0f);
        return result;
    }();
    return faces;
}

juce::Font uiFont (float points, Weight weight = Weight::regular, float tracking = 0.0f)
{
    const auto& sys = systemFaces();
    if (sys.regular != nullptr)
    {
        const auto& face = weight == Weight::bold ? sys.bold : weight == Weight::semibold ? sys.semibold : weight == Weight::medium ? sys.medium : sys.regular;
        return juce::Font (juce::FontOptions (face).withPointHeight (points).withKerningFactor (tracking));
    }

    const auto& f = family();
    const auto& style = weight == Weight::bold ? f.bold : weight == Weight::semibold ? f.semibold : weight == Weight::medium ? f.medium : f.regular;
    return juce::Font (juce::FontOptions (f.name, style, 12.0f).withPointHeight (points).withKerningFactor (tracking));
}

float textWidth (const juce::Font& f, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (f, text);
}

// A raised chip: the selected half of a switch, the selected tab.
void drawChip (juce::Graphics& g, juce::Rectangle<float> r, float radius, const Palette& pal)
{
    if (pal.shadows)
    {
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f).expanded (0.5f), radius + 0.5f);
    }
    g.setColour (pal.chip);
    g.fillRoundedRectangle (r, radius);
}

//==============================================================================
class Look final : public juce::LookAndFeel_V4
{
public:
    void apply (const Palette& p)
    {
        pal = p;
        hover = p.controlHover;
        setColour (juce::ComboBox::backgroundColourId, p.surface);
        setColour (juce::ComboBox::outlineColourId, p.hairline);
        setColour (juce::ComboBox::focusedOutlineColourId, p.accent);
        setColour (juce::ComboBox::textColourId, p.ink);
        setColour (juce::ComboBox::arrowColourId, p.ink2);
        setColour (juce::PopupMenu::backgroundColourId, juce::Desktop::canUseSemiTransparentWindows() ? p.surface.withAlpha (0.0f) : p.surface);
        setColour (juce::PopupMenu::textColourId, p.ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, p.accent);
        setColour (juce::PopupMenu::highlightedTextColourId, p.onAccent);
        setColour (juce::TextButton::buttonColourId, p.control);
        setColour (juce::TextButton::buttonOnColourId, p.accent);
        setColour (juce::TextButton::textColourOffId, p.ink);
        setColour (juce::TextButton::textColourOnId, p.onAccent);
        setColour (juce::Label::textColourId, p.accent);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::textColourId, p.ink);
        setColour (juce::TextEditor::outlineColourId, p.hairline);
        setColour (juce::TextEditor::focusedOutlineColourId, p.accent);
        setColour (juce::TextEditor::highlightColourId, p.accent.withAlpha (0.28f));
        setColour (juce::TextEditor::highlightedTextColourId, p.ink);
        setColour (juce::CaretComponent::caretColourId, p.accent);
        setColour (juce::ScrollBar::thumbColourId, p.idle.withAlpha (0.55f));
        setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
    }

    //========================================================================== menus: rounded, with a rounded highlight, like the system's own
    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        const auto r = juce::Rectangle<float> ((float) width, (float) height);
        if (! juce::Desktop::canUseSemiTransparentWindows())
        {
            g.fillAll (pal.surface);
            g.setColour (pal.hairline);
            g.drawRect (r, 1.0f);
            return;
        }
        g.setColour (pal.surface);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (pal.hairline);
        g.drawRoundedRectangle (r.reduced (0.5f), 9.5f, 1.0f);
    }

    int getPopupMenuBorderSize() override { return 5; }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                            bool, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*) override
    {
        if (isSeparator)
        {
            g.setColour (pal.hairline);
            g.fillRect (area.reduced (12, 0).withSizeKeepingCentre (area.getWidth() - 24, 1));
            return;
        }
        const bool lit = isHighlighted && isActive;
        if (lit)
        {
            g.setColour (pal.accent);
            g.fillRoundedRectangle (area.reduced (5, 0).toFloat(), 6.0f);
        }
        g.setColour (lit ? pal.onAccent : (isActive ? pal.ink : pal.ink3));
        auto row = area.reduced (5, 0);
        const auto mark = row.removeFromLeft (24).toFloat().withSizeKeepingCentre (9.0f, 8.0f);
        if (isTicked)
        {
            juce::Path tick;
            tick.startNewSubPath (mark.getX(), mark.getCentreY());
            tick.lineTo (mark.getX() + mark.getWidth() * 0.36f, mark.getBottom());
            tick.lineTo (mark.getRight(), mark.getY());
            g.strokePath (tick, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setFont (getPopupMenuFont());
        g.drawText (text, row.withTrimmedRight (8), juce::Justification::centredLeft, true);
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        g.setColour (pal.ink2);
        g.setFont (uiFont (9.5f, Weight::semibold, 0.06f));
        g.drawText (name.toUpperCase(), area.withTrimmedLeft (29).withTrimmedRight (8), juce::Justification::centredLeft, true);
    }

    //========================================================================== text field
    void fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor&) override
    {
        g.setColour (pal.surface);
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), 9.0f);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        const bool focused = editor.hasKeyboardFocus (true);
        g.setColour (editor.findColour (focused ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (focused ? 0.75f : 0.5f), 9.0f, focused ? 1.5f : 1.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (box.findColour (box.hasKeyboardFocus (true) ? juce::ComboBox::focusedOutlineColourId : juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 9.0f, 1.0f);

        const float cx = (float) width - 16.0f, cy = (float) height * 0.5f;
        juce::Path chevron;
        chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
        chevron.lineTo (cx, cy + 2.0f);
        chevron.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (10, 1, box.getWidth() - 36, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat();
        g.setColour (b.getToggleState() ? base : (over || down ? hover : base));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override       { return uiFont (12.5f, Weight::medium); }
    juce::Font getComboBoxFont (juce::ComboBox&) override                { return uiFont (13.0f); }
    juce::Font getPopupMenuFont() override                               { return uiFont (13.0f); }
    juce::Font getLabelFont (juce::Label&) override                      { return uiFont (11.5f, Weight::medium); }

private:
    Palette pal = lightPalette();
    juce::Colour hover;
};

//==============================================================================
// The rotary part of a knob: a track, a value arc, a cap and a pointer.
class Dial final : public juce::Slider
{
public:
    explicit Dial (const Palette& p) : pal (p) {}

    // A sideways swipe is for the pedal boards, not for the knob: it goes up to the parent.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown()) juce::Component::mouseWheelMove (e, w);
        else juce::Slider::mouseWheelMove (e, w);
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        const float u = juce::jmin (area.getWidth(), area.getHeight()) / 64.0f;
        const auto c = area.getCentre();
        const auto range = getRotaryParameters();
        const float pos = (float) valueToProportionOfLength (getValue());
        const float a0 = range.startAngleRadians, a1 = range.endAngleRadians, a = a0 + pos * (a1 - a0);
        const juce::PathStrokeType stroke (4.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        juce::Path track;
        track.addCentredArc (c.x, c.y, 28.0f * u, 28.0f * u, 0.0f, a0, a1, true);
        g.setColour (pal.control);
        g.strokePath (track, stroke);

        if (pos > 0.004f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, 28.0f * u, 28.0f * u, 0.0f, a0, a, true);
            g.setColour (lit ? pal.accent : pal.ink3);
            g.strokePath (arc, stroke);
        }

        const auto cap = juce::Rectangle<float> (40.0f * u, 40.0f * u).withCentre (c);
        if (pal.shadows)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillEllipse (cap.translated (0.0f, 1.5f * u).expanded (0.5f * u));
            g.setColour (juce::Colours::black.withAlpha (0.05f));
            g.fillEllipse (cap.translated (0.0f, 3.5f * u).expanded (1.5f * u));
        }
        g.setColour (pal.knob);
        g.fillEllipse (cap);
        const bool held = isMouseButtonDown();
        g.setColour (held ? pal.accent : pal.knobEdge);
        g.drawEllipse (cap, held ? 1.5f : 1.0f);

        juce::Path pointer;
        pointer.startNewSubPath (c.getPointOnCircumference (10.0f * u, a));
        pointer.lineTo (c.getPointOnCircumference (15.5f * u, a));
        g.setColour (pal.ink);
        g.strokePath (pointer, juce::PathStrokeType (2.6f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    bool lit = true;

private:
    const Palette& pal;
};

class Knob final : public juce::Component
{
public:
    Knob (APVTS& state, int index, const Palette& p) : pal (p), label (kFloats[index].label), dial (p)
    {
        dial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        dial.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        dial.setRotaryParameters (pi * 1.25f, pi * 2.75f, true);
        dial.setMouseDragSensitivity (170);
        dial.setTitle (label);
        dial.onValueChange = [this] { repaint(); };
        addAndMakeVisible (dial);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, KaholProcessor::paramId (kFloats[index].key), dial);
    }

    void setLit (bool lit)
    {
        dial.lit = lit;
        dial.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        const auto value = r.removeFromBottom (13);
        r.removeFromBottom (2);
        const auto name = r.removeFromBottom (11);
        g.setFont (uiFont (9.5f, Weight::semibold, 0.05f));
        g.setColour (pal.ink2);
        g.drawFittedText (label, name, juce::Justification::centred, 1, 0.85f);
        g.setFont (uiFont (11.5f, Weight::medium));
        g.setColour (pal.ink);
        g.drawText (dial.getTextFromValue (dial.getValue()), value, juce::Justification::centred, false);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromBottom (30);
        const int size = juce::jmin (r.getWidth() - 4, r.getHeight());
        dial.setBounds (r.withSizeKeepingCentre (size, size));
    }

private:
    const Palette& pal;
    juce::String label;
    Dial dial;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// Two-position switch that shows both names; the active one sits on a raised chip.
class Switch final : public juce::Button
{
public:
    Switch (APVTS& state, int index, const Palette& p)
        : juce::Button (kBools[index].label), pal (p), offText (kBools[index].off), onText (kBools[index].on)
    {
        const auto f = textFont();
        offWidth = textWidth (f, offText);
        onWidth = textWidth (f, onText);
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, KaholProcessor::paramId (kBools[index].key), *this);
    }

    static constexpr int height = 22;

    int idealWidth() const { return juce::roundToInt (offWidth + onWidth + 4.0f * padX + 4.0f); }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const float scale = r.getWidth() / (float) idealWidth();
        const float split = (2.0f + 2.0f * padX + offWidth) * scale;
        const auto left = r.withWidth (split).withTrimmedLeft (2.0f).reduced (0.0f, 2.0f);
        const auto right = r.withTrimmedLeft (split).withTrimmedRight (2.0f).reduced (0.0f, 2.0f);
        const bool on = getToggleState();

        g.setColour (pal.control);
        g.fillRoundedRectangle (r, 8.0f);
        drawChip (g, on ? right : left, 6.0f, pal);

        g.setFont (textFont());
        const auto idle = over ? pal.ink : pal.idle;
        g.setColour (on ? idle : pal.chipText);
        g.drawText (offText, left, juce::Justification::centred, false);
        g.setColour (on ? pal.chipText : idle);
        g.drawText (onText, right, juce::Justification::centred, false);
    }

private:
    static juce::Font textFont() { return uiFont (9.5f, Weight::semibold, 0.04f); }
    static constexpr float padX = 8.0f;

    const Palette& pal;
    juce::String offText, onText;
    float offWidth = 0, onWidth = 0;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

void drawPillSwitch (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool over, const Palette& pal)
{
    g.setColour (on ? pal.accent : (over ? pal.controlHover : pal.control));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);

    const float d = r.getHeight() - 4.0f;
    const juce::Rectangle<float> thumb (on ? r.getRight() - 2.0f - d : r.getX() + 2.0f, r.getY() + 2.0f, d, d);
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.fillEllipse (thumb.translated (0.0f, 1.0f));
    g.setColour (juce::Colours::white);
    g.fillEllipse (thumb);
}

// On / off switch for a pedal or an effect.
class Stomp final : public juce::Button
{
public:
    Stomp (APVTS& state, int index, const Palette& p) : juce::Button (kBools[index].label), pal (p)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, KaholProcessor::paramId (kBools[index].key), *this);
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        drawPillSwitch (g, getLocalBounds().toFloat(), getToggleState(), over, pal);
    }

private:
    const Palette& pal;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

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

    void setSound (const juce::String& name, bool active, bool armed)
    {
        if (name == sound && active == isActive && armed == isArmed) return;
        sound = name; isActive = active; isArmed = armed;
        setTitle ("Sound " + label + (name.isNotEmpty() ? ": " + name : juce::String()));
        repaint();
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
        g.setColour (lit ? pal.accent : (over || down ? pal.controlHover : pal.control));
        g.fillRoundedRectangle (r, 10.0f);
        if (isArmed && ! lit)
        {
            g.setColour (pal.accent);
            g.drawRoundedRectangle (r.reduced (0.75f), 9.25f, 1.5f);
        }

        auto area = getLocalBounds().reduced (10, 0);
        g.setColour (lit ? pal.onAccent : pal.idle);
        g.setFont (uiFont (12.0f, Weight::bold));
        g.drawText (label, area.removeFromLeft (15), juce::Justification::centredLeft, false);
        g.setColour (lit ? pal.onAccent : (sound.isEmpty() ? pal.idle : pal.ink));
        g.setFont (uiFont (11.5f, Weight::medium));
        g.drawFittedText (flashTicks > 0 ? juce::String ("Stored") : (sound.isEmpty() ? juce::String ("Empty") : sound), area, juce::Justification::centredLeft, 2, 0.85f);
    }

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
        else if (++quiet > 10)
        {
            note.clear();
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (pal.control);
        g.fillRoundedRectangle (r, 10.0f);

        const bool heard = note.isNotEmpty(), inTune = heard && std::abs (cents) < 4.0f;
        auto area = getLocalBounds().reduced (16, 0);
        g.setColour (pal.ink);
        g.setFont (uiFont (20.0f, Weight::bold, -0.01f));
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

// One segment of a segmented control: an amp tab, a guitar, or a bank of the board.
class Segment final : public juce::Button
{
public:
    Segment (const juce::String& title, const juce::String& subtitle, const Palette& p)
        : juce::Button (title), pal (p), sub (subtitle) {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();
        const float radius = sub.isEmpty() ? 7.0f : 8.0f;
        if (on) drawChip (g, r, radius, pal);
        else if (over) { g.setColour (pal.controlHover); g.fillRoundedRectangle (r, radius); }

        g.setColour (on ? pal.chipText : pal.ink);
        if (sub.isEmpty())
        {
            g.setFont (uiFont (12.0f, on ? Weight::semibold : Weight::medium));
            g.drawFittedText (getName(), getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.8f);
            return;
        }
        auto lines = getLocalBounds().withSizeKeepingCentre (getWidth(), 28);
        g.setFont (uiFont (13.5f, Weight::semibold, 0.01f));
        g.drawText (getName(), lines.removeFromTop (16), juce::Justification::centred, false);
        g.setColour (on ? pal.chipText2 : pal.idle);
        g.setFont (uiFont (10.0f));
        g.drawText (sub, lines, juce::Justification::centred, false);
    }

private:
    const Palette& pal;
    juce::String sub;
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
        g.fillRoundedRectangle (r, 10.0f);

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

const std::vector<GuideSection>& guideSections()
{
   #if JUCE_MAC
    static const char* const bankKeys = "Cmd 1, Cmd 2";
   #else
    static const char* const bankKeys = "Ctrl 1, Ctrl 2";
   #endif
    static const std::vector<GuideSection> list = {
        { "How it works", 0, {
            { "", "The signal runs the way a real rig does: guitar, INPUT and GATE, the pedals from left to right, one amp (or three side by side), its cabinet and microphone, then the studio effects and OUTPUT." },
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
            { "Dark Side", "The Dark Side look (click the KAHOL logo) brings its own amp list: STACK and three high-gain amps. Sounds made with any amp load in either look." },
            { "RAZOR", "120 W head, 4x12 closed back. Modern, tight high gain for fast, palm-muted riffs. TIGHT cuts the lows ahead of the gain stages, BRIGHT opens the top at lower gain. Key R." },
            { "IRON", "150 W head, 4x12 closed back. Heavy, saturated and deep. SCOOP is the deep mid cut of the classic heavy sound; FLAT keeps the mids for a thicker rhythm. DEEP adds weight to the low end. Key I." },
            { "VELVET", "50 W, 2x12 closed back. A singing lead amp: mid-forward, smooth on top, and the notes bloom and hold. LONG adds sustain, WARM rounds off the top. Key V." },
            { "DARK STACK", "STACK made for the Dark Side: a copy with its own settings, a hotter preamp and the third stage always in. TIGHT cuts the lows ahead of the gain, BRIGHT opens the top. Key S." },
            { "BLEND", "DARK STACK, RAZOR, IRON and VELVET at once, each with the settings from its own tab, balanced like faders on a mixer. Key B." } } },
        { "Pedals, before the amp", 1, {
            { "LIFT", "Clean boost of up to 20 dB that pushes the amp harder. GRIT adds a little hair of its own." },
            { "SWEEP", "Envelope filter: an auto-wah that opens with every pick stroke. SENS sets how easily, PEAK how sharp, and the switches choose direction, speed and range." },
            { "AMBER", "Transparent low to medium gain overdrive. It keeps the character of the amp and is the most touch sensitive of the drives." },
            { "DUO", "Overdrive with two voices. MID is tight with a mid hump that cuts through for solos. OPEN is fuller and closer to an amp breaking up." },
            { "SLAP", "Short slapback delay in front of the amp." },
            { "BOARD 2", "A second board of colour pedals, the kind a modern rock lead player keeps on the floor. Both boards always play; the switch only chooses which one you see. Swipe sideways over the pedals to move between them. A dot on a board's name means a pedal there is on." },
            { "OCTA", "Octave box. SUB adds a note an octave down, UP an octave up, DRY sets your own note. A little SUB under a solo thickens it. Plays single notes best." },
            { "CRY", "Wah. POSITION is the rocker, heel dark and toe bright; give it to an expression pedal or a MIDI controller to play it with your foot. AUTO rocks it on its own at SPEED." },
            { "PHASE", "Four-stage phaser. Slow SPEED for a wide swirl on riffs, REGEN for a more vocal sweep." },
            { "VIBE", "Lamp-style vibe: a lopsided, throbbing sweep. CHORUS mixes in the dry sound, VIBRATO bends the pitch only." } } },
        { "Cabinet", 1, {
            { "POSITION", "Where the microphone points: 0 is the centre of the speaker (bright), 10 is the edge (round)." },
            { "DISTANCE", "Further away means less bass and more air." },
            { "Load IR", "Replaces the built-in cabinet with an impulse response file of your own." } } },
        { "Effects, after the microphone", 1, {
            { "SQUEEZE", "Compressor. Evens out the dynamics and adds sustain. It also hides some of the touch response, so go easy on it with edge-of-breakup sounds." },
            { "SWAY", "Tremolo. AMP is the classic volume wobble; HARMONIC moves the lows and highs against each other for a softer swirl." },
            { "CHORUS", "Stereo chorus: two copies of the sound, slightly delayed and gently detuned, one to each side. RATE is the speed of the sweep, DEPTH how far it detunes." },
            { "SPRING", "Spring reverb in the style of the sixties combos." },
            { "ECHO", "Clean delay. PING bounces the repeats between left and right." },
            { "ROOM", "Studio reverb, PLATE or HALL. SHIM (shimmer) lays a soft hall over the room, with a warm octave up that slowly blooms out of its tail. S.TONE makes the shimmer darker or brighter. DECAY sets how long it rings." } } },
        { "Sounds, board and banks", 0, {
            { "Sounds", "The list holds the built-in sounds and your own. Save stores everything except INPUT and OUTPUT under a name." },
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
            { "Shift O C F V", "OCTA, CRY, PHASE, VIBE on board 2." },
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
            g.setFont (uiFont (16.0f, Weight::semibold, -0.01f));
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
        g.setFont (uiFont (34.0f, Weight::bold, -0.02f));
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
struct ModuleDef { const char* name; int on; std::vector<int> knobs, switches; };

void layoutSwitches (juce::OwnedArray<Switch>& switches, juce::Rectangle<int> area)
{
    if (switches.isEmpty()) return;
    const int gap = 5;
    int total = -gap;
    for (auto* s : switches) total += s->idealWidth() + gap;
    const float scale = juce::jmin (1.0f, (float) area.getWidth() / (float) total);
    auto row = area.withSizeKeepingCentre (juce::roundToInt ((float) total * scale), juce::jmin (Switch::height, area.getHeight()));
    for (auto* s : switches)
    {
        s->setBounds (row.removeFromLeft (juce::roundToInt ((float) s->idealWidth() * scale)));
        row.removeFromLeft (juce::roundToInt ((float) gap * scale));
    }
}

//==============================================================================
class Module final : public juce::Component
{
public:
    Module (APVTS& state, const ModuleDef& def, const Palette& p) : pal (p), name (def.name), stomp (state, def.on, p)
    {
        for (int k : def.knobs) addAndMakeVisible (*knobs.add (new Knob (state, k, p)));
        for (int s : def.switches) addAndMakeVisible (*switches.add (new Switch (state, s, p)));
        addAndMakeVisible (stomp);
        stomp.onStateChange = [this] { refresh(); };
        refresh();
    }

    void refresh()
    {
        const bool on = stomp.getToggleState();
        if (on == lit && ready) return;
        lit = on; ready = true;
        for (auto* k : knobs) k->setLit (on);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (pal.surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 16.0f);
        g.setColour (pal.ink);
        g.setFont (uiFont (16.0f, Weight::semibold, -0.01f));
        g.drawText (name, juce::Rectangle<int> (14, 11, getWidth() - 70, 22), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        stomp.setBounds (getWidth() - 14 - 36, 12, 36, 21);
        const int count = juce::jmax (1, knobs.size());
        const juce::Rectangle<int> knobArea (0, 40, getWidth(), 70);

        if (switches.size() >= 3)
        {
            // too many for one row: the knobs keep the left, the switches stack beside them at one width
            const int gap = 6, step = Switch::height + 4;
            int sw = 0;
            for (auto* s : switches) sw = juce::jmax (sw, s->idealWidth());
            const int kw = juce::jmin (58, (getWidth() - 16 - gap - sw) / count);
            auto block = knobArea.withSizeKeepingCentre (kw * count + gap + sw, knobArea.getHeight());
            for (auto* k : knobs) k->setBounds (block.removeFromLeft (kw));
            block.removeFromLeft (gap);
            auto column = block.withSizeKeepingCentre (sw, switches.size() * step - 4);
            for (auto* s : switches)
            {
                s->setBounds (column.removeFromTop (Switch::height));
                column.removeFromTop (4);
            }
            return;
        }

        const int kw = juce::jmin (58, (getWidth() - 8) / count);
        auto row = knobArea.withSizeKeepingCentre (kw * count, knobArea.getHeight());
        for (auto* k : knobs) k->setBounds (row.removeFromLeft (kw));
        layoutSwitches (switches, juce::Rectangle<int> (10, 113, getWidth() - 20, Switch::height));
    }

private:
    const Palette& pal;
    juce::String name;
    Stomp stomp;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Switch> switches;
    bool lit = false, ready = false;
};

//==============================================================================
struct AmpDef
{
    enum Set { normal, darkSide, both };
    int amp;                                     // the engine's number for this amp
    Set set;                                     // which amp list shows it: the normal looks, Dark Side, or both
    const char* name; const char* spec; const char* cab;
    juce::uint32 top, deep, glow;
    std::vector<int> knobs, switches;
};

constexpr int numAmpTabs = 10;
const AmpDef ampDefs[numAmpTabs] = {
    { Glass,  AmpDef::normal,   "GLASS",    "40 W / 1x15",        "1x15 OPEN",      0xff1f6ccf, 0xff0a3a8c, 0x29aad7ff, { glassVol, glassBass, glassTreble }, { glassBright } },
    { Head,   AmpDef::normal,   "HEADROOM", "100 W / 2x12",       "2x12 CLOSED",    0xff353a94, 0xff14184a, 0x2eb0a8ff, { headGain, headBass, headMid, headTreble, headMaster }, { headBright, headDeep, headBoost } },
    { Edge,   AmpDef::normal,   "EDGE",     "50 W / 2x12",        "2x12 OPEN",      0xffad4f19, 0xff6f280a, 0x24ffc678, { edgeGain, edgeBass, edgeMid, edgeTreble, edgePres, edgeMaster }, { edgeBright, edgeThick } },
    { Stack,  AmpDef::normal,   "STACK",    "100 W / 4x12",       "4x12 CLOSED",    0xffa81d35, 0xff4f0916, 0x24ffb4a8, { stackGain, stackBass, stackMid, stackTreble, stackPres, stackMaster }, { stackLead, stackTight } },
    { Trio,   AmpDef::normal,   "TRIO",     "3 AMPS IN PARALLEL", "3 MATCHED CABS", 0xff16676d, 0xff09383e, 0x2496eee0, { trioGlass, trioHead, trioEdge }, {} },
    { HiStack, AmpDef::darkSide, "DARK STACK", "100 W / 4x12",     "4x12 CLOSED",    0xff420a18, 0xff140206, 0x20ff8090, { hstackGain, hstackBass, hstackMid, hstackTreble, hstackPres, hstackMaster }, { hstackTight, hstackBright } },
    { Razor,  AmpDef::darkSide, "RAZOR",    "120 W / 4x12",       "4x12 CLOSED",    0xff56606b, 0xff1d2228, 0x26ffb070, { razorGain, razorBass, razorMid, razorTreble, razorPres, razorMaster }, { razorTight, razorBright } },
    { Iron,   AmpDef::darkSide, "IRON",     "150 W / 4x12",       "4x12 DEEP",      0xff4a3b33, 0xff17110e, 0x26ff8a4a, { ironGain, ironBass, ironMid, ironTreble, ironPres, ironMaster }, { ironScoop, ironDeep } },
    { Velvet, AmpDef::darkSide, "VELVET",   "50 W / 2x12",        "2x12 CLOSED",    0xff6a3a5e, 0xff2a1226, 0x26ffb8d8, { velvetGain, velvetBass, velvetMid, velvetTreble, velvetPres, velvetMaster }, { velvetLong, velvetWarm } },
    { Blend,  AmpDef::darkSide, "BLEND",    "4 AMPS IN PARALLEL", "4 MATCHED CABS", 0xff5a4636, 0xff1e1712, 0x26ffa060, { blendStack, blendRazor, blendIron, blendVelvet }, {} }
};

// The coloured tile of one amp: its name, its controls, and the output level at the far edge.
class AmpFace final : public juce::Component
{
public:
    AmpFace (APVTS& state, const AmpDef& d) : def (d), pal (tilePalette (juce::Colour (d.deep))), level (state, ampLevel, pal)
    {
        for (int k : d.knobs) addAndMakeVisible (*knobs.add (new Knob (state, k, pal)));
        for (int s : d.switches) addAndMakeVisible (*switches.add (new Switch (state, s, pal)));
        addAndMakeVisible (level);
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        juce::Path shape;
        shape.addRoundedRectangle (b, 20.0f);

        // a diagonal wash from the lighter tone to the deeper one, like a 165 degree CSS gradient
        const float sx = 0.2588f, sy = 0.9659f, len = b.getWidth() * sx + b.getHeight() * sy;
        const auto mid = b.getCentre();
        g.setGradientFill (juce::ColourGradient (juce::Colour (def.top), mid.x - sx * len * 0.5f, mid.y - sy * len * 0.5f,
                                                 juce::Colour (def.deep), mid.x + sx * len * 0.5f, mid.y + sy * len * 0.5f, false));
        g.fillPath (shape);

        // soft light falling in from the top-left corner
        const juce::Colour glow (def.glow);
        juce::FillType light (juce::ColourGradient (glow, 0.0f, 0.0f, glow.withAlpha (0.0f), 62.0f, 0.0f, true));
        light.transform = juce::AffineTransform::scale (0.7f * b.getWidth() / 100.0f, 1.1f * b.getHeight() / 100.0f);
        g.setFillType (light);
        g.fillPath (shape);

        auto id = juce::Rectangle<int> (padX, 0, idWidth - 8, getHeight()).withSizeKeepingCentre (idWidth - 8, 70);
        g.setColour (pal.ink);
        g.setFont (uiFont (44.0f, Weight::bold, -0.025f));
        g.drawFittedText (def.name, id.removeFromTop (48), juce::Justification::centredLeft, 1, 0.8f);
        id.removeFromTop (6);
        g.setColour (pal.ink2);
        g.setFont (uiFont (11.5f, Weight::semibold, 0.04f));
        g.drawText (def.spec, id, juce::Justification::centredLeft, false);

        g.setColour (pal.hairline);
        const float top = 24.0f, bottom = b.getHeight() - 24.0f;
        g.fillRect (juce::Rectangle<float> ((float) levelRule, top, 1.0f, bottom - top));
        if (! switches.isEmpty()) g.fillRect (juce::Rectangle<float> ((float) switchRule, top, 1.0f, bottom - top));
    }

    void resized() override
    {
        const int kw = 68, kh = 84;
        auto r = getLocalBounds().reduced (padX, 0);
        r.removeFromLeft (idWidth);
        level.setBounds (r.removeFromRight (kw).withSizeKeepingCentre (kw, kh));
        r.removeFromRight (14);
        levelRule = r.getRight();

        auto row = r.removeFromLeft (kw * knobs.size()).withSizeKeepingCentre (kw * knobs.size(), kh);
        for (auto* k : knobs) k->setBounds (row.removeFromLeft (kw));
        if (switches.isEmpty()) return;

        r.removeFromLeft (14);
        switchRule = r.getX();
        r.removeFromLeft (16);
        auto column = r.withSizeKeepingCentre (r.getWidth(), switches.size() * (Switch::height + 6) - 6);
        for (auto* s : switches)
        {
            s->setBounds (column.removeFromTop (Switch::height).withWidth (juce::jmin (s->idealWidth(), r.getWidth())));
            column.removeFromTop (6);
        }
    }

private:
    static constexpr int padX = 24, idWidth = 284;

    const AmpDef& def;
    const Palette pal;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Switch> switches;
    Knob level;
    int switchRule = 0, levelRule = 0;
};

class Meter final : public juce::Component
{
public:
    explicit Meter (const Palette& p) : pal (p) {}

    void push (float in, float out)
    {
        auto step = [] (float& level, float& clip, float v, float limit)
        {
            level = juce::jmax (v, level * 0.82f);
            clip = v > limit ? 1.0f : clip * 0.93f;
        };
        step (inLevel, inClip, in, 0.97f);
        step (outLevel, outClip, out, 0.92f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        auto row = [&] (const char* name, float level, float clip)
        {
            auto line = r.removeFromTop (14);
            g.setFont (uiFont (9.5f, Weight::semibold, 0.06f));
            g.setColour (pal.ink2);
            g.drawText (name, line.removeFromLeft (30), juce::Justification::centredLeft, false);
            const auto dot = line.removeFromRight (14).removeFromRight (7).withSizeKeepingCentre (7, 7).toFloat();
            const auto bar = line.withSizeKeepingCentre (line.getWidth(), 5).toFloat();
            g.setColour (pal.control);
            g.fillRoundedRectangle (bar, 2.5f);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float width = bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f);
            if (width > 1.0f)
            {
                g.setColour (pal.ink);
                g.fillRoundedRectangle (bar.withWidth (juce::jmax (5.0f, width)), 2.5f);
            }
            g.setColour (clip > 0.3f ? pal.hot : pal.control);
            g.fillEllipse (dot);
        };
        row ("IN", inLevel, inClip);
        r.removeFromTop (6);
        row ("OUT", outLevel, outClip);
    }

private:
    const Palette& pal;
    float inLevel = 0, outLevel = 0, inClip = 0, outClip = 0;
};

// The fixed layout grid, in the base size of the editor.
namespace grid
{
const int left = 24, width = 1072, right = left + width;
const int headerHeight = 76;
const int boardRow = 84, boardHeight = 34, bankWidth = 58, slotWidth = 110, slotGap = 6;
const int pedalsTitle = 128, pedalsRow = 156;
const int ampTitle = 306, tabsRow = 334, tileRow = 376;
const int cabTitle = 520, cabRow = 548;
const int effectsTitle = 634, effectsRow = 662;
const int titleHeight = 26, moduleHeight = 140, tabsHeight = 36, tileHeight = 134, cabHeight = 76;
}
} // namespace

//==============================================================================
class KaholEditor::Content final : public juce::Component,
                                   private juce::DarkModeSettingListener
{
public:
    Content (KaholProcessor& p, Look& lk)
        : processor (p), state (p.apvts), look (lk),
          inKnob (state, inGain, pal), gateKnob (state, inGate, pal), outKnob (state, outMaster, pal),
          posKnob (state, cabPos, pal), distKnob (state, cabDist, pal),
          meter (pal), tuner (pal), match (pal), guide (pal),
          ampAttachment (*state.getParameter ("amp_sel"), [this] (float v) { showAmp (juce::roundToInt (v)); })
    {
        static const ModuleDef pre[5] = {
            { "LIFT",  liftOn,  { liftLevel }, { liftGrit } },
            { "SWEEP", sweepOn, { sweepSens, sweepPeak }, { sweepDown, sweepFast, sweepHi } },
            { "AMBER", amberOn, { amberGain, amberTreble, amberLevel }, {} },
            { "DUO",   duoOn,   { duoGain, duoTone, duoLevel }, { duoOpen } },
            { "SLAP",  slapOn,  { slapTime, slapFb, slapBlend }, {} }
        };
        static const ModuleDef post[6] = {
            { "SQUEEZE", compOn,   { compAmt, compLevel }, {} },
            { "SWAY",    tremOn,   { tremSpeed, tremDepth }, { tremHarm } },
            { "CHORUS",  chorusOn, { chorusRate, chorusDepth, chorusMix }, {} },
            { "SPRING",  springOn, { springMix, springTone, springDecay }, {} },
            { "ECHO",    echoOn,   { echoTime, echoFb, echoTone, echoMix }, { echoPing } },
            { "ROOM",    roomOn,   { roomMix, roomDecay, roomShimTone }, { roomHall, roomShimmer } }
        };
        // the second board: the colour pedals of a modern rock lead rig (octave, wah, phaser, vibe)
        static const ModuleDef pre2[4] = {
            { "OCTA",  octaOn,  { octaSub, octaUp, octaDry }, {} },
            { "CRY",   cryOn,   { cryPos, cryPeak, crySpeed }, { cryAuto } },
            { "PHASE", phaseOn, { phaseSpeed, phaseDepth, phaseRegen }, {} },
            { "VIBE",  vibeOn,  { vibeSpeed, vibeInt }, { vibeVib } }
        };
        pedalClip.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (pedalClip);
        slideTicker.tick = [this] { slideStep(); };
        for (auto& d : pre)
        {
            auto* m = preModules.add (new Module (state, d, pal));
            pedalClip.addAndMakeVisible (*m);
        }
        for (auto& d : pre2)
        {
            auto* m = preModules2.add (new Module (state, d, pal));
            pedalClip.addChildComponent (*m);
        }
        for (int i = 0; i < 2; ++i)
        {
            auto* choice = boardBtns.add (new Segment (i == 0 ? "BOARD 1" : "BOARD 2", {}, pal));
            choice->setRadioGroupId (10);
            choice->setClickingTogglesState (true);
            choice->setTitle (i == 0 ? "Pedal board 1: boost, envelope filter, drives, slapback" : "Pedal board 2: octave, wah, phaser, vibe");
            choice->setToggleState (i == 0, juce::dontSendNotification);
            choice->onClick = [this, i] { if (boardBtns[i]->getToggleState()) showPedalBoard (i); };
            addAndMakeVisible (*choice);
        }
        for (auto& d : post)
        {
            auto* m = postModules.add (new Module (state, d, pal));
            addAndMakeVisible (*m);
        }

        for (int i = 0; i < numAmpTabs; ++i)
        {
            auto* tab = tabs.add (new Segment (ampDefs[i].name, ampDefs[i].spec, pal));
            tab->setRadioGroupId (7);
            tab->setClickingTogglesState (true);
            tab->onClick = [this, i] { if (tabs[i]->getToggleState()) ampAttachment.setValueAsCompleteGesture ((float) ampDefs[i].amp); };
            addChildComponent (*tab);
            addChildComponent (*faces.add (new AmpFace (state, ampDefs[i])));
        }

        // guitars: one click changes INPUT to suit the guitar in your hands
        for (int i = 0; i < KaholProcessor::numGuitars; ++i)
        {
            auto* choice = guitarBtns.add (new Segment (processor.getGuitarName (i), {}, pal));
            choice->setRadioGroupId (8);
            choice->setClickingTogglesState (true);
            choice->onClick = [this, i] { if (guitarBtns[i]->getToggleState()) { processor.setGuitar (i); sync(); } };
            addAndMakeVisible (*choice);
        }

        // the two banks of the board
        for (int i = 0; i < KaholProcessor::numBanks; ++i)
        {
            auto* choice = bankBtns.add (new Segment (i == 0 ? "A" : "B", {}, pal));
            choice->setRadioGroupId (9);
            choice->setClickingTogglesState (true);
            choice->setTitle (juce::String ("Bank ") + (i == 0 ? "A" : "B"));
            choice->onClick = [this, i] { if (bankBtns[i]->getToggleState()) { processor.setBank (i); sync(); } };
            addAndMakeVisible (*choice);
        }

        for (auto* k : { &inKnob, &gateKnob, &outKnob, &posKnob, &distKnob }) addAndMakeVisible (*k);
        addAndMakeVisible (meter);

        // sounds: the list, saving under a name, deleting one of your own
        presetBox.setTextWhenNothingSelected ("Choose a sound");
        presetBox.setTitle ("Sound");
        presetBox.onChange = [this] { choosePreset(); };
        addAndMakeVisible (presetBox);
        rebuildPresetList();

        saveBtn.onClick = [this] { if (naming == Naming::sound) commitName(); else beginNaming (Naming::sound); };
        deleteBtn.onClick = [this] { if (naming == Naming::sound) endNaming(); else deleteCurrent(); };
        addAndMakeVisible (saveBtn);
        addChildComponent (deleteBtn);
        nameEditor.setFont (uiFont (13.0f));
        nameEditor.setIndents (10, 6);
        nameEditor.setInputRestrictions (40);
        nameEditor.setSelectAllWhenFocused (true);
        nameEditor.setTitle ("Name");
        nameEditor.onReturnKey = [this] { commitName(); };
        nameEditor.onEscapeKey = [this] { endNaming(); };
        nameEditor.onFocusLost = [this] { if (naming == Naming::guitar) commitName(); };
        addChildComponent (nameEditor);

        // board
        for (int i = 0; i < KaholProcessor::numSlots; ++i)
        {
            auto* slot = slots.add (new SlotButton (i + 1, pal));
            slot->onLoad = [this, i] { pressSlot (i); };
            slot->onStore = [this, i] { processor.storeSlot (i); sync(); };
            addAndMakeVisible (*slot);
        }
        storeBtn.setButtonText ("Store");
        storeBtn.setClickingTogglesState (true);
        storeBtn.setTitle ("Store the current sound in a button");
        storeBtn.onClick = [this] { sync(); };
        addAndMakeVisible (storeBtn);

        // tuner
        tunerBtn.setButtonText ("Tuner");
        tunerBtn.setClickingTogglesState (true);
        tunerBtn.onClick = [this] { showTuner (tunerBtn.getToggleState()); };
        addAndMakeVisible (tunerBtn);
        tuner.onMuteChanged = [this] (bool mute) { processor.setTuner (tunerBtn.getToggleState(), mute); };
        tuner.onTune = [this] (int step)
        {
            const int st = juce::jlimit (-12, 12, kahol::semitonesOf (processor.apvts.getRawParameterValue ("in_tune")->load()) + step);
            if (auto* prm = processor.apvts.getParameter ("in_tune"))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 (0.5f + (float) st / 24.0f));
                prm->endChangeGesture();
            }
            sync();
        };
        addChildComponent (tuner);

        // input matching, the guide, and the menu with the things that are rarely needed
        match.onCancel = [this] { endMatch(); };
        addChildComponent (match);
        guideBtn.setButtonText ("Guide");
        guideBtn.onClick = [this] { showGuide (true); };
        addAndMakeVisible (guideBtn);
        moreBtn.setButtonText ("More");
        moreBtn.onClick = [this] { showMore(); };
        addAndMakeVisible (moreBtn);
        guide.onClose = [this] { showGuide (false); };
        addChildComponent (guide);

        loadIr.setButtonText ("Load IR");
        loadIr.onClick = [this] { chooseIr(); };
        clearIr.setButtonText ("Built-in cab");
        clearIr.onClick = [this] { processor.clearCabIR(); sync(); };
        addAndMakeVisible (loadIr);
        addChildComponent (clearIr);
        irNames = KaholProcessor::builtInIrNames();
        for (int i = 0; i < irNames.size(); ++i)
            irBox.addItem (irNames[i].dropLastCharacters (4).replaceCharacter ('-', ' '), i + 1);
        irBox.setTextWhenNothingSelected ("Built-in IR");
        irBox.onChange = [this] { const int id = irBox.getSelectedId(); if (id > 0) { processor.loadBuiltInIR (irNames[id - 1]); sync(); } };
        addAndMakeVisible (irBox);
        addChildComponent (irLabel);
        irLabel.setJustificationType (juce::Justification::centredRight);
        irLabel.setMinimumHorizontalScale (1.0f);
        irLabel.setBorderSize (juce::BorderSize<int> (0));

        processor.reloadBoard();
        processor.reloadGuitars();
        juce::Desktop::getInstance().addDarkModeSettingListener (this);
        applyTheme();
        ampAttachment.sendInitialUpdate();
        sync();
    }

    ~Content() override
    {
        processor.cancelMatch();
        processor.setTuner (false, tuner.muted());
        juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    }

    juce::Colour background() const { return pal.bg; }

    // Keys: 1 to 8 press the board's buttons, Cmd 1 and Cmd 2 change bank, a letter picks an amp, 0 takes the next guitar.
    bool handleKey (const juce::KeyPress& key)
    {
        if (naming != Naming::none) return false;
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();

        if (code == juce::KeyPress::escapeKey)
        {
            if (guide.isVisible()) { showGuide (false); return true; }
            if (matchTicks >= 0) { endMatch(); return true; }
            return false;
        }
        // 9 switches between the normal look and Dark Side, each side coming back with the sound you left it on.
        // (Not Space: inside a DAW that is Play.)
        if (code == '9' && ! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
        {
            processor.toggleDarkSide();
            applyTheme();
            sync();
            return true;
        }
        // Ori's factory editing, deliberately not in any menu: Cmd (Ctrl) + Shift + F writes the sound playing now over the
        // factory sound it came from, Cmd (Ctrl) + Shift + R puts the original back. (Hebrew layout: the same keys.)
        if (mods.isCommandDown() && mods.isShiftDown() && ! mods.isAltDown())
        {
            const bool write = code == 'F' || code == 'f' || code == 0x05db, undo = code == 'R' || code == 'r' || code == 0x05e8;
            if (write || undo)
            {
                const auto name = write ? processor.overwriteFactorySound() : processor.restoreFactorySound();
                notice (name.isEmpty() ? juce::String ("Not saved: this sound has no factory sound of the same name.")
                                       : write ? "Factory sound \"" + name + "\" now plays the way it sounds now."
                                               : "Factory sound \"" + name + "\" is back to the original.");
                sync();
                return true;
            }
        }
        if (mods.isCommandDown() && ! mods.isAltDown() && ! mods.isShiftDown() && (code == '1' || code == '2'))
        {
            processor.setBank (code - '1');
            sync();
            return true;
        }
        // Shift with a pedal's letter switches that pedal on or off.
        if (mods.isShiftDown() && ! mods.isCommandDown() && ! mods.isAltDown() && ! mods.isCtrlDown())
        {
            static const struct { juce::juce_wchar letter; const char* id; } pedalKeys[] = {
                { 'L', "lift_on" }, { 'W', "sweep_on" }, { 'A', "amber_on" }, { 'D', "duo_on" }, { 'P', "slap_on" },
                { 'O', "octa_on" }, { 'C', "cry_on" }, { 'F', "phase_on" }, { 'V', "vibe_on" } };
            const auto upper = juce::CharacterFunctions::toUpperCase (key.getTextCharacter());
            for (const auto& k : pedalKeys)
                if (upper == k.letter)
                {
                    const bool on = processor.apvts.getRawParameterValue (k.id)->load() > 0.5f;
                    if (auto* prm = processor.apvts.getParameter (k.id))
                    {
                        prm->beginChangeGesture();
                        prm->setValueNotifyingHost (on ? 0.0f : 1.0f);
                        prm->endChangeGesture();
                    }
                    if ((&k - pedalKeys >= 5) != (pedalBoard == 1)) showPedalBoard (&k - pedalKeys >= 5 ? 1 : 0);   // show the board the pedal sits on
                    sync();
                    return true;
                }
            return false;
        }
        if (mods.isAnyModifierKeyDown()) return false;

        // U opens and closes the tuner (in Hebrew, the same key is vav).
        {
            const auto t = key.getTextCharacter();
            if (juce::CharacterFunctions::toLowerCase (t) == 'u' || t == 0x05d5)
            {
                tunerBtn.triggerClick();
                return true;
            }
        }

        const auto c = key.getTextCharacter();
        if (c >= '1' && c < '1' + KaholProcessor::numSlots)
        {
            pressSlot ((int) (c - '1'));
            return true;
        }
        if (c == '0')
        {
            processor.setGuitar ((processor.getGuitar() + 1) % KaholProcessor::numGuitars);
            sync();
            return true;
        }

        // amps by their first letter. The second character of each pair is the same key with the keyboard set to Hebrew.
        static const struct { juce::juce_wchar latin, hebrew; int amp; } ampKeys[] = {
            { 'g', 0x05e2, Glass }, { 'h', 0x05d9, Head }, { 'e', 0x05e7, Edge }, { 's', 0x05d3, Stack }, { 't', 0x05d0, Trio },
            { 'r', 0x05e8, Razor }, { 'i', 0x05df, Iron }, { 'v', 0x05d4, Velvet }, { 'b', 0x05e0, Blend }, { 's', 0x05d3, HiStack } };
        const auto lower = juce::CharacterFunctions::toLowerCase (c);
        for (const auto& k : ampKeys)
            if ((lower == k.latin || c == k.hebrew) && isDarkSideOnly (k.amp) == (processor.getSoundSet() == 1))   // only the look's own amps
            {
                processor.setAmp (k.amp);
                return true;
            }
        return false;
    }

    void showGuide (bool on)
    {
        if (on) guide.refresh();
        guide.setVisible (on);
        if (on) guide.toFront (false);
    }

    // Listens for a few seconds while the loudest playing comes in, then sets INPUT for the guitar that is selected.
    void beginMatch()
    {
        if (naming != Naming::none) endNaming();
        if (tunerBtn.getToggleState()) { tunerBtn.setToggleState (false, juce::dontSendNotification); showTuner (false); }
        showGuide (false);
        processor.startMatch();
        matchTicks = 0;
        match.listening (processor.getGuitarName (processor.getGuitar()), -100.0f, 0.0f);
        showBoard();
    }

    void renameGuitar()
    {
        showGuide (false);
        beginNaming (Naming::guitar);
    }

    void sync()
    {
        if (processor.uiTheme.load() != themeMode) applyTheme();

        // the sound shown in the list
        const auto name = processor.getPresetName();
        const bool user = processor.isUserPreset();
        if (naming == Naming::none && (name != shownName || user != shownUser))
        {
            shownName = name; shownUser = user;
            const int index = user ? userNames.indexOf (name) : processor.getPresetIndex();
            if (index >= 0) presetBox.setSelectedId ((user ? userBase : 1) + index, juce::dontSendNotification);
            else { presetBox.setSelectedId (0, juce::dontSendNotification); if (name.isNotEmpty()) presetBox.setText (name, juce::dontSendNotification); }
            deleteBtn.setVisible (user);
        }

        refreshBoardMarks();

        // board
        const int active = processor.getActiveSlot();
        const bool armed = storeBtn.getToggleState();
        for (int i = 0; i < slots.size(); ++i) slots[i]->setSound (processor.getSlotName (i), i == active, armed);
        storeBtn.setButtonText (armed ? "Pick" : "Store");
        for (int i = 0; i < bankBtns.size(); ++i) bankBtns[i]->setToggleState (i == processor.getBank(), juce::dontSendNotification);

        // guitars
        for (int i = 0; i < guitarBtns.size(); ++i)
        {
            const auto guitarName = processor.getGuitarName (i);
            if (guitarBtns[i]->getName() != guitarName) { guitarBtns[i]->setName (guitarName); guitarBtns[i]->setTitle ("Guitar: " + guitarName); guitarBtns[i]->repaint(); }
            guitarBtns[i]->setToggleState (i == processor.getGuitar(), juce::dontSendNotification);
        }

        // input matching: listen for a while, set INPUT, show what happened, then give the row back to the board
        if (matchTicks >= 0)
        {
            ++matchTicks;
            if (matchTicks < matchListen)
            {
                match.listening (processor.getGuitarName (processor.getGuitar()), processor.getMatchPeakDb(), (float) matchTicks / (float) matchListen);
            }
            else if (matchTicks == matchListen)
            {
                float db = 0.0f;
                if (processor.finishMatch (db))
                    match.finished ("INPUT for " + processor.getGuitarName (processor.getGuitar()) + " is now " + juce::String (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB");
                else
                    match.finished ("No signal came in. Check the audio input and try again.");
            }
            else if (matchTicks > matchListen + matchHold)
            {
                endMatch();
            }
        }

        if (noticeTicks > 0 && --noticeTicks == 0) repaint();
        if (tuner.isVisible() && ++tunerTick % 2 == 0) tuner.setReading (processor.readTunerPitch());
        {
            // TUNE shows on the tuner strip, and on the Tuner button while it is away from 0
            const int st = kahol::semitonesOf (processor.apvts.getRawParameterValue ("in_tune")->load());
            tuner.setTune (st);
            const auto text = st == 0 ? juce::String ("Tuner") : (st > 0 ? "Tune +" : "Tune -") + juce::String (std::abs (st));
            if (tunerBtn.getButtonText() != text) tunerBtn.setButtonText (text);
        }

        const auto ir = processor.getCabIRName();
        if (ir != irName)
        {
            irName = ir;
            irLabel.setText (ir, juce::dontSendNotification);
            irLabel.setVisible (ir.isNotEmpty());
            irBox.setSelectedId (irNames.indexOf (ir) >= 0 ? irNames.indexOf (ir) + 1 : 0, juce::dontSendNotification);
            clearIr.setVisible (ir.isNotEmpty());
            layoutCab();
            repaint();
        }
        meter.push (processor.inMeter.exchange (0.0f), processor.outMeter.exchange (0.0f));
    }

    // A click on the KAHOL logo switches the look between Dark Side and the normal theme.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.y < grid::headerHeight && e.x < 180)
        {
            processor.toggleDarkSide();
            applyTheme();
            sync();
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace grid;
        g.fillAll (pal.bg);

        g.setColour (pal.ink);
        g.setFont (uiFont (34.0f, Weight::bold, -0.02f));
        if (themeMode == 3)
        {
            g.drawText ("KAHOL", juce::Rectangle<int> (left, -7, 140, headerHeight), juce::Justification::centredLeft, false);
            g.setColour (pal.accent);
            g.setFont (uiFont (11.0f, Weight::bold, 0.32f));
            g.drawText ("DARK SIDE", juce::Rectangle<int> (left + 2, 52, 136, 14), juce::Justification::centredLeft, false);
        }
        else
            g.drawText ("KAHOL", juce::Rectangle<int> (left, 0, 140, headerHeight), juce::Justification::centredLeft, false);
        g.setColour (pal.hairline);
        g.fillRect (juce::Rectangle<float> ((float) left, (float) headerHeight - 0.5f, (float) width, 1.0f));

        // a notice (factory sound written or restored) takes the place of the Pedals hint for a few seconds; the board stays usable
        if (noticeTicks > 0) section (g, "Pedals", noticeText, pedalsTitle, true);
        else section (g, "Pedals", pedalBoard == 0 ? "Before the amp, signal runs left to right" : "OCTA and CRY run first, PHASE and VIBE after the drives", pedalsTitle);
        g.setColour (pal.control);
        g.fillRoundedRectangle (boardBtns.getFirst()->getBounds().getUnion (boardBtns.getLast()->getBounds()).expanded (2).toFloat(), 9.0f);
        section (g, "Amp", themeMode == 3 ? "High gain, from tight to singing" : "One amp, or three in parallel", ampTitle);
        section (g, "Cabinet", "Cabinet and microphone", cabTitle);
        section (g, "Effects", "After the microphone", effectsTitle);

        // tracks of the segmented controls
        g.setColour (pal.control);
        g.fillRoundedRectangle (juce::Rectangle<int> (left, tabsRow, width, tabsHeight).toFloat(), 11.0f);
        const auto guitarTrack = guitarBtns.getFirst()->getBounds().getUnion (guitarBtns.getLast()->getBounds()).expanded (2);
        if (naming != Naming::guitar) g.fillRoundedRectangle (guitarTrack.toFloat(), 9.0f);
        if (bankBtns.getFirst()->isVisible())
            g.fillRoundedRectangle (bankBtns.getFirst()->getBounds().getUnion (bankBtns.getLast()->getBounds()).expanded (2).toFloat(), 9.0f);
        g.setColour (pal.ink2);
        g.setFont (uiFont (9.5f, Weight::semibold, 0.05f));
        g.drawText (naming == Naming::guitar ? "ENTER TO KEEP" : "GUITAR", guitarTrack.withY (52).withHeight (11), juce::Justification::centred, false);

        // cabinet strip
        g.setColour (pal.surface);
        g.fillRoundedRectangle (juce::Rectangle<int> (left, cabRow, width, cabHeight).toFloat(), 16.0f);
        const int mid = cabRow + cabHeight / 2;
        g.setColour (pal.ink2);
        g.setFont (uiFont (9.5f, Weight::semibold, 0.06f));
        g.drawText ("CABINET", juce::Rectangle<int> (184, mid - 19, 170, 12), juce::Justification::centredLeft, false);
        g.setColour (pal.ink);
        g.setFont (uiFont (15.0f, Weight::semibold));
        g.drawText (irName.isEmpty() ? juce::String (ampDefs[shown].cab) : juce::String ("IR FILE"), juce::Rectangle<int> (184, mid - 3, 180, 20), juce::Justification::centredLeft, false);
        g.setColour (pal.ink2);
        g.setFont (uiFont (11.5f));
        g.drawFittedText ("Position: 0 is the centre of the speaker (bright), 10 is the edge (round). Distance: further away means less bass.",
                          juce::Rectangle<int> (372, cabRow + 12, 330, cabHeight - 24), juce::Justification::centredLeft, 3, 1.0f);
    }

    void resized() override
    {
        using namespace grid;
        presetBox.setBounds (164, 23, 158, 30);
        saveBtn.setBounds (328, 24, 48, 28);
        deleteBtn.setBounds (382, 24, 58, 28);
        auto guitarRow = juce::Rectangle<int> (458, 22, 138, 24);
        for (auto* c : guitarBtns) c->setBounds (guitarRow.removeFromLeft (46));
        inKnob.setBounds (606, 8, 60, 62); gateKnob.setBounds (666, 8, 60, 62); outKnob.setBounds (726, 8, 60, 62);
        tunerBtn.setBounds (800, 24, 58, 28);
        guideBtn.setBounds (864, 24, 56, 28);
        moreBtn.setBounds (926, 24, 50, 28);
        meter.setBounds (990, 21, right - 990, 34);

        auto bankRow = juce::Rectangle<int> (left + 2, boardRow + 4, bankWidth - 4, boardHeight - 8);
        for (auto* c : bankBtns) c->setBounds (bankRow.removeFromLeft ((bankWidth - 4) / 2));
        const int boardStart = left + bankWidth + 8;
        for (int i = 0; i < slots.size(); ++i) slots[i]->setBounds (boardStart + i * (slotWidth + slotGap), boardRow, slotWidth, boardHeight);
        const int boardEnd = boardStart + slots.size() * (slotWidth + slotGap) - slotGap;
        storeBtn.setBounds (boardEnd + 8, boardRow + 3, right - boardEnd - 8, boardHeight - 6);
        tuner.setBounds (left, boardRow, width, boardHeight);
        match.setBounds (left, boardRow, width, boardHeight);
        guide.setBounds (getLocalBounds());

        pedalClip.setBounds (left, pedalsRow, width, moduleHeight);
        placeRow (preModules, pedalClip.getLocalBounds());
        placeRow (preModules2, pedalClip.getLocalBounds());
        placeBoards();
        auto boardRow = juce::Rectangle<int> (left + 86, pedalsTitle + 2, 148, titleHeight - 4);
        for (auto* c : boardBtns) c->setBounds (boardRow.removeFromLeft (74));
        placeRow (postModules, juce::Rectangle<int> (left, effectsRow, width, moduleHeight));

        layoutTabs();
        for (auto* f : faces) f->setBounds (left, tileRow, width, tileHeight);

        posKnob.setBounds (left + 14, cabRow + 6, 64, 64); distKnob.setBounds (left + 80, cabRow + 6, 64, 64);
        layoutCab();
    }

private:
    void section (juce::Graphics& g, const char* title, const juce::String& note, int y, bool strong = false) const
    {
        const juce::Rectangle<int> row (grid::left, y, grid::width, grid::titleHeight);
        g.setColour (pal.ink);
        g.setFont (uiFont (19.0f, Weight::semibold, -0.02f));
        g.drawText (title, row, juce::Justification::centredLeft, false);
        if (strong)   // a notice: a filled pill, so it is seen
        {
            const auto font = uiFont (13.0f, Weight::semibold);
            g.setFont (font);
            const float w = juce::GlyphArrangement::getStringWidth (font, note) + 28.0f;
            const auto pill = row.toFloat().removeFromRight (w).withSizeKeepingCentre (w, 26.0f);
            g.setColour (pal.accent);
            g.fillRoundedRectangle (pill, 13.0f);
            g.setColour (pal.onAccent);
            g.drawText (note, pill, juce::Justification::centred, false);
            return;
        }
        g.setColour (pal.ink2);
        g.setFont (uiFont (12.0f));
        g.drawText (note, row, juce::Justification::centredRight, false);
    }

    static void placeRow (juce::OwnedArray<Module>& modules, juce::Rectangle<int> row)
    {
        const int gap = 10, w = (row.getWidth() - gap * (modules.size() - 1)) / modules.size();
        for (auto* m : modules)
        {
            m->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (gap);
        }
    }

    // Right-hand end of the cabinet strip: one button on its own, or two buttons with the file name under them.
    void layoutCab()
    {
        using namespace grid;
        const bool external = irName.isNotEmpty();
        const int edge = right - 18, y = cabRow + (external ? 13 : (cabHeight - 28) / 2);
        if (external)
        {
            clearIr.setBounds (edge - 104, y, 104, 28);
            loadIr.setBounds (edge - 104 - 8 - 84, y, 84, 28);
            irBox.setBounds (edge - 104 - 8 - 84 - 8 - 170, y, 170, 28);
            irLabel.setBounds (edge - 330, y + 33, 330, 16);
        }
        else
        {
            loadIr.setBounds (edge - 84, y, 84, 28);
            irBox.setBounds (edge - 84 - 8 - 170, y, 170, 28);
        }
    }

    //========================================================================== sounds
    static constexpr int userBase = 1001;

    void rebuildPresetList()
    {
        presetBox.clear (juce::dontSendNotification);
        int id = 1;
        // two sections, normal and Dark Side, the look's own first. Each holds its factory sounds, then the user's sounds saved in that look.
        // A factory sound on STACK sits in the normal section unless it was made for the Dark Side board.
        const int own = processor.getSoundSet();
        // The list opens wide instead of tall: each section starts a new column, and a column holds at most rowsPerColumn rows.
        userNames.clear(); userSets.clear();
        constexpr int rowsPerColumn = 13;
        int rows = 0;
        auto row = [this, &rows] { if (rows == rowsPerColumn) { presetBox.getRootMenu()->addColumnBreak(); rows = 0; } ++rows; };
        for (int k = 0; k < 2; ++k)
        {
            const int set = k == 0 ? own : 1 - own;
            if (k > 0) { presetBox.getRootMenu()->addColumnBreak(); rows = 0; }
            row(); presetBox.addSectionHeading (set == 1 ? "Dark Side" : "Normal");
            id = 1;
            for (auto& pr : kahol::presets())
            {
                if (isDarkSideOnly (pr.amp) == (set == 1)) { row(); presetBox.addItem (pr.name, id); }
                ++id;
            }
            const auto mine = processor.getUserPresetNames (set);
            if (! mine.isEmpty())
            {
                row(); presetBox.addSectionHeading (set == 1 ? "My Dark Side sounds" : "My sounds");
                for (const auto& n : mine) { row(); presetBox.addItem (n, userBase + userNames.size()); userNames.add (n); userSets.add (set); }
            }
        }
        shownName = juce::String ("\n");   // forces the next sync to show the current sound again
    }

    void choosePreset()
    {
        const int id = presetBox.getSelectedId();
        if (id < 1) return;
        const bool user = id >= userBase;
        const auto userName = user ? userNames[id - userBase] : juce::String();
        // a sound from the other side's section takes you to that side first, so the amps always match the look
        const int set = user ? userSets[id - userBase] : (isDarkSideOnly (kahol::presets()[(size_t) (id - 1)].amp) ? 1 : 0);
        if (set != processor.getSoundSet()) { processor.toggleDarkSide(); applyTheme(); }
        if (user) processor.loadUserPreset (userName);
        else if (id - 1 != processor.getPresetIndex()) processor.applyPreset (id - 1);
        sync();
    }

    // The same small text field names a sound to save, or renames the guitar that is selected.
    enum class Naming { none, sound, guitar };

    void beginNaming (Naming what)
    {
        if (naming != Naming::none) endNaming();
        naming = what;
        if (what == Naming::guitar)
        {
            // typed in place of the guitar buttons: Enter or a click elsewhere keeps the name, Esc drops it
            nameEditor.setInputRestrictions (8);
            nameEditor.setText (processor.getGuitarName (processor.getGuitar()), juce::dontSendNotification);
            nameEditor.setBounds (guitarBtns.getFirst()->getBounds().getUnion (guitarBtns.getLast()->getBounds()).expanded (2));
            for (auto* b : guitarBtns) b->setVisible (false);
        }
        else
        {
            nameEditor.setInputRestrictions (40);
            nameEditor.setText (processor.isUserPreset() ? processor.getPresetName() : juce::String ("My sound"), juce::dontSendNotification);
            nameEditor.setBounds (presetBox.getBounds());
            presetBox.setVisible (false);
            saveBtn.setButtonText ("OK");
            deleteBtn.setButtonText ("Cancel");
            deleteBtn.setVisible (true);
        }
        nameEditor.setVisible (true);
        nameEditor.grabKeyboardFocus();
        repaint();
    }

    void endNaming()
    {
        naming = Naming::none;
        nameEditor.setVisible (false);
        for (auto* b : guitarBtns) b->setVisible (true);
        presetBox.setVisible (true);
        saveBtn.setButtonText ("Save");
        deleteBtn.setButtonText ("Delete");
        shownName = juce::String ("\n");
        sync();
    }

    void commitName()
    {
        auto name = nameEditor.getText().trim();
        if (naming == Naming::guitar)
        {
            processor.setGuitarName (processor.getGuitar(), name);
            endNaming();
            return;
        }
        for (auto& pr : kahol::presets())
            if (name.equalsIgnoreCase (pr.name)) name << " (mine)";   // the factory sounds keep their names
        if (name.isNotEmpty() && processor.saveUserPreset (name)) rebuildPresetList();
        endNaming();
    }

    void deleteCurrent()
    {
        if (! processor.isUserPreset()) return;
        processor.deleteUserPreset (processor.getPresetName());
        rebuildPresetList();
        sync();
    }

    void showTuner (bool on)
    {
        if (on && matchTicks >= 0) { processor.cancelMatch(); matchTicks = -1; }
        processor.setTuner (on, tuner.muted());
        if (on) tuner.setReading (0.0f);
        showBoard();
    }

    // The row under the header holds the board, or the tuner, or the input matching read-out.
    void showBoard()
    {
        // hiding a component that has keyboard focus drops focus out of the plugin window (in a host the keys then go to the
        // host), so hand it back to the editor when it was inside before
        auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>();
        const bool hadFocus = editor != nullptr && editor->hasKeyboardFocus (true);
        const juce::ScopeGuard keepKeys { [editor, hadFocus] {
            if (hadFocus && editor->isShowing() && ! editor->hasKeyboardFocus (true)) editor->grabKeyboardFocus(); } };
        const bool tuning = tunerBtn.getToggleState(), matching = matchTicks >= 0, board = ! tuning && ! matching;
        tuner.setVisible (tuning);
        match.setVisible (matching);
        for (auto* slot : slots) slot->setVisible (board);
        for (auto* b : bankBtns) b->setVisible (board);
        storeBtn.setVisible (board);
        repaint();
    }

    // A short message where the Pedals hint is, gone after a few seconds. It does not cover the board (it used to borrow the
    // board row, which hid the slots for 3 seconds and took keyboard focus away from a clicked slot, so the next shortcut got lost).
    void notice (const juce::String& text)
    {
        noticeText = text;
        noticeTicks = 24 * 5;
        repaint();
    }

    void endMatch()
    {
        processor.cancelMatch();
        matchTicks = -1;
        showBoard();
    }

    void pressSlot (int i)
    {
        if (storeBtn.getToggleState())
        {
            processor.storeSlot (i);
            storeBtn.setToggleState (false, juce::dontSendNotification);
            slots[i]->flash();
        }
        else
            processor.loadSlot (i);
        sync();
    }

    // The things that are rarely needed: matching and renaming the guitar, and the appearance.
    void showMore()
    {
        const auto guitarName = processor.getGuitarName (processor.getGuitar());
        juce::PopupMenu menu;
        menu.addItem (1, "Match input level for " + guitarName);
        menu.addItem (2, "Rename " + guitarName);
        menu.addSeparator();
        menu.addItem (20, "Export my sounds...");
        menu.addItem (21, "Import sounds...");
        menu.addSeparator();
        menu.addSectionHeader ("Appearance");
        menu.addItem (10, "Follow the system", true, themeMode == 0);
        menu.addItem (11, "Light", true, themeMode == 1);
        menu.addItem (12, "Dark", true, themeMode == 2);
        menu.addItem (13, "Dark Side", true, themeMode == 3);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreBtn),
                            [safe = juce::Component::SafePointer<Content> (this)] (int result)
        {
            if (safe == nullptr || result == 0) return;
            if (result == 1) safe->beginMatch();
            else if (result == 2) safe->renameGuitar();
            else if (result == 20) safe->exportSounds();
            else if (result == 21) safe->importSounds();
            else if (result >= 10 && result <= 13) { safe->processor.setLook (result - 10); safe->applyTheme(); safe->sync(); }
        });
    }

    //========================================================================== sharing your sounds
    void exportSounds()
    {
        chooser = std::make_unique<juce::FileChooser> ("Export your sounds",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("kahol-sounds.kahol"), "*.kahol");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe = juce::Component::SafePointer<Content> (this)] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe == nullptr || file == juce::File()) return;
            const bool ok = safe->processor.exportUserPresets (file.withFileExtension ("kahol"));
            juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                "KAHOL", ok ? "Your sounds were exported." : "The sounds could not be exported.");
        });
    }

    void importSounds()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import sounds", juce::File(), "*.kahol");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<Content> (this)] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe == nullptr || file == juce::File()) return;
            const int added = safe->processor.importUserPresets (file);
            juce::AlertWindow::showMessageBoxAsync (added >= 0 ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                "KAHOL", added < 0 ? "That file is not a KAHOL sound file." : "Imported " + juce::String (added) + " sound(s).");
            safe->sync();
        });
    }

    //========================================================================== appearance
    void darkModeSettingChanged() override { applyTheme(); }

    void applyTheme()
    {
        themeMode = juce::jlimit (0, 3, processor.uiTheme.load());
        const bool dark = themeMode == 2 || (themeMode == 0 && juce::Desktop::getInstance().isDarkModeActive());

        pal = themeMode == 3 ? darkSidePalette() : dark ? darkPalette() : lightPalette();
        look.apply (pal);
        layoutTabs();
        rebuildPresetList();
        nameEditor.applyColourToAllText (pal.ink);
        if (guide.isVisible()) guide.refresh();
        if (auto* parent = getParentComponent())
        {
            parent->sendLookAndFeelChange();
            parent->repaint();
        }
        else
        {
            sendLookAndFeelChange();
        }
        repaint();
    }

    // Shows one amp's tile. Changing amp fades the new tile in instead of cutting to it.
    void showAmp (int ampNumber)
    {
        int next = 0;
        for (int i = 0; i < numAmpTabs; ++i)
            if (ampDefs[i].amp == ampNumber) next = i;

        auto& animator = juce::Desktop::getInstance().getAnimator();
        const bool fade = isShowing() && next != shown;
        shown = next;
        for (int i = 0; i < numAmpTabs; ++i)
        {
            tabs[i]->setToggleState (i == shown, juce::dontSendNotification);
            animator.cancelAnimation (faces[i], false);
            if (i != shown) { faces[i]->setVisible (false); faces[i]->setAlpha (1.0f); }
        }
        if (fade) animator.fadeIn (faces[shown], 200);
        else { faces[shown]->setAlpha (1.0f); faces[shown]->setVisible (true); }
        layoutTabs();
        repaint();
    }

    // The amp list follows the look: Dark Side shows its own five (DARK STACK, RAZOR, IRON, VELVET, BLEND), the other looks the original five.
    // An amp from the other list that a loaded sound brings along gets a tab at the end, so the amp in use always has one.
    void layoutTabs()
    {
        const bool darkSet = themeMode == 3;
        auto inSet = [darkSet] (const AmpDef& d) { return d.set == AmpDef::both || (d.set == AmpDef::darkSide) == darkSet; };
        juce::Array<int> order;
        for (int i = 0; i < numAmpTabs; ++i) if (inSet (ampDefs[i])) order.add (i);
        if (! order.contains (shown)) order.add (shown);

        auto tabRow = juce::Rectangle<int> (grid::left, grid::tabsRow, grid::width, grid::tabsHeight).reduced (3);
        const int tabWidth = tabRow.getWidth() / order.size();
        for (int i = 0; i < numAmpTabs; ++i) tabs[i]->setVisible (order.contains (i));
        for (int i : order) tabs[i]->setBounds (tabRow.removeFromLeft (tabWidth));
    }

    void chooseIr()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a cabinet impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile()) { processor.loadCabIR (file); sync(); }
        });
    }

    KaholProcessor& processor;
    APVTS& state;
    Look& look;
    Palette pal = lightPalette();   // declared before every control that draws with it
    juce::OwnedArray<Module> preModules, preModules2, postModules;
    juce::OwnedArray<Segment> boardBtns;
    int pedalBoard = 0;

    // A sideways swipe or scroll over the pedals moves between the boards: left shows BOARD 2, right BOARD 1.
    // A mouse without a sideways wheel can do the same with Shift and the wheel.
    float swipeSum = 0.0f;
    bool swipeDone = false;
    juce::uint32 swipeLast = 0;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const auto area = juce::Rectangle<int> (grid::left, grid::pedalsTitle, grid::width, grid::pedalsRow + grid::moduleHeight - grid::pedalsTitle);
        const bool sideways = std::abs (w.deltaX) > 0.7f * std::abs (w.deltaY);
        if ((! sideways && ! e.mods.isShiftDown()) || ! area.contains (e.getEventRelativeTo (this).getPosition())) return;
        const float dx = sideways ? w.deltaX : w.deltaY;
        const auto now = juce::Time::getMillisecondCounter();
        if (now - swipeLast > 350) { swipeSum = 0.0f; swipeDone = false; }   // a new gesture
        swipeLast = now;
        if (swipeDone) return;                                               // one switch per gesture, momentum included
        swipeSum += dx;                                                      // fingers left reveal BOARD 2, like turning a page
        if (w.isSmooth && std::abs (swipeSum) < 0.012f) return;              // a wheel notch switches at once, a trackpad after a short swipe
        swipeDone = true;
        showPedalBoard (swipeSum < 0.0f ? 1 : 0);
    }

    // The pedals sit on two boards that share the row. A board with a pedal switched on while the other is shown gets a dot.
    // The two boards sit side by side in a clipped strip and slide across when the shown board changes.
    struct SlideTicker : juce::Timer { std::function<void()> tick; void timerCallback() override { tick(); } };
    juce::Component pedalClip;
    SlideTicker slideTicker;
    float slidePos = 0.0f;    // 0 shows BOARD 1, 1 shows BOARD 2, in between while sliding
    float slideFrom = 0.0f;
    double slideStart = 0.0;
    static constexpr double slideMs = 380.0;

    void placeBoards()
    {
        const float shift = (float) (pedalClip.getWidth() + 10) * slidePos;
        for (auto* m : preModules)  m->setTransform (juce::AffineTransform::translation (-shift, 0.0f));
        for (auto* m : preModules2) m->setTransform (juce::AffineTransform::translation ((float) (pedalClip.getWidth() + 10) - shift, 0.0f));
        const bool moving = slideTicker.isTimerRunning();
        for (auto* m : preModules)  m->setVisible (moving || pedalBoard == 0);
        for (auto* m : preModules2) m->setVisible (moving || pedalBoard == 1);
    }

    void slideStep()
    {
        const float target = (float) pedalBoard;
        const float t = (float) juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - slideStart) / slideMs);
        const float ease = 1.0f - std::pow (1.0f - t, 4.0f);                   // quick start, long soft landing
        slidePos = slideFrom + (target - slideFrom) * ease;
        if (t >= 1.0f) { slidePos = target; slideTicker.stopTimer(); }
        placeBoards();
    }

    void showPedalBoard (int which)
    {
        pedalBoard = juce::jlimit (0, 1, which);
        if (std::abs ((float) pedalBoard - slidePos) > 0.003f)
        {
            slideFrom = slidePos;
            slideStart = juce::Time::getMillisecondCounterHiRes();
            slideTicker.startTimerHz (60);
        }
        placeBoards();
        for (int i = 0; i < boardBtns.size(); ++i) boardBtns[i]->setToggleState (i == pedalBoard, juce::dontSendNotification);
        refreshBoardMarks();
        repaint();
    }
    void refreshBoardMarks()
    {
        static const int ons[2][5] = { { liftOn, sweepOn, amberOn, duoOn, slapOn }, { octaOn, cryOn, phaseOn, vibeOn, -1 } };
        for (int i = 0; i < 2; ++i)
        {
            bool any = false;
            for (int id : ons[i])
                if (id >= 0 && state.getRawParameterValue (KaholProcessor::paramId (kBools[id].key))->load() > 0.5f) any = true;
            const juce::String label = juce::String ("BOARD ") + juce::String (i + 1) + (any && i != pedalBoard ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa2")) : juce::String());
            if (boardBtns[i]->getName() != label) { boardBtns[i]->setName (label); boardBtns[i]->repaint(); }
        }
    }
    juce::OwnedArray<Segment> tabs, guitarBtns, bankBtns;
    juce::OwnedArray<AmpFace> faces;
    juce::OwnedArray<SlotButton> slots;
    Knob inKnob, gateKnob, outKnob, posKnob, distKnob;
    Meter meter;
    TunerStrip tuner;
    MatchStrip match;
    GuidePanel guide;
    juce::ComboBox presetBox;
    juce::TextEditor nameEditor;
    juce::TextButton saveBtn { "Save" }, deleteBtn { "Delete" }, storeBtn, tunerBtn, guideBtn, moreBtn, loadIr, clearIr;
    juce::ComboBox irBox;
    juce::StringArray irNames;
    juce::Label irLabel;
    juce::String irName, shownName;
    juce::StringArray userNames;
    juce::Array<int> userSets;   // the side each of userNames belongs to
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ParameterAttachment ampAttachment;
    static constexpr int matchListen = 24 * 5, matchHold = 24 * 3;   // sync runs 24 times a second
    int shown = 0, themeMode = -1, tunerTick = 0, matchTicks = -1, noticeTicks = 0;
    juce::String noticeText;
    bool shownUser = false;
    Naming naming = Naming::none;
};

//==============================================================================
KaholEditor::KaholEditor (KaholProcessor& p)
    : AudioProcessorEditor (&p)
{
    auto ownLook = std::make_unique<Look>();
    auto& lookRef = *ownLook;
    look = std::move (ownLook);
    setLookAndFeel (look.get());
    content = std::make_unique<Content> (p, lookRef);
    addAndMakeVisible (*content);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setResizeLimits (896, 659, 1680, 1236);
    setSize (baseWidth, baseHeight);
    startTimerHz (24);
}

KaholEditor::~KaholEditor()
{
    stopTimer();
    content.reset();
    setLookAndFeel (nullptr);
}

void KaholEditor::paint (juce::Graphics& g)
{
    g.fillAll (content != nullptr ? content->background() : juce::Colours::black);
}

void KaholEditor::resized()
{
    if (content == nullptr) return;
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    content->setBounds (0, 0, baseWidth, baseHeight);
}

bool KaholEditor::keyPressed (const juce::KeyPress& key)
{
    return content != nullptr && content->handleKey (key);
}

bool KaholEditor::handleShortcut (const juce::KeyPress& key)
{
    return keyPressed (key);
}

void KaholEditor::showGuide()                    { if (content != nullptr) content->showGuide (true); }
void KaholEditor::matchInputLevel()              { if (content != nullptr) content->beginMatch(); }
void KaholEditor::renameGuitar()                 { if (content != nullptr) content->renameGuitar(); }
void KaholEditor::refresh()                      { if (content != nullptr) content->sync(); }

void KaholEditor::timerCallback()
{
    if (content != nullptr) content->sync();
}
