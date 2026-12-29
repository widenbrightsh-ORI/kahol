// The look of the editor: colours, type, and the menus, fields and buttons that JUCE draws for it.
#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <BinaryData.h>

namespace kahol_ui
{
//==============================================================================
// Colours and shape. The normal look is light or dark, rounded, with a colour for every pedal. Dark Side is its own world:
// black, sharp corners, narrow type, and light that comes from what is switched on.
struct Palette
{
    juce::Colour bg, surface, ink, ink2, ink3, hairline, accent, onAccent, control, controlHover, idle, chip, chipText, hot, good;
    // a pedal that is switched off
    juce::Colour off, offInk, offArc, offTrack, offKnob, offPill, offChip, offChipText, offPillText, offRing;
    bool side = false;              // Dark Side
    float radius = 10.0f, card = 20.0f;
};

inline Palette lightPalette()
{
    Palette p;
    p.bg = juce::Colour (0xffe9ebf0);       p.surface = juce::Colour (0xffffffff);
    p.ink = juce::Colour (0xff1d1d1f);      p.ink2 = juce::Colour (0xff56585f);          p.ink3 = juce::Colour (0xff8b909b);
    p.hairline = juce::Colour (0xffc9cdd4); p.accent = juce::Colour (0xff1f6ccf);        p.onAccent = juce::Colour (0xffffffff);
    p.control = juce::Colour (0xffd9dde5);  p.controlHover = juce::Colour (0xffccd1db);  p.idle = p.ink2;
    p.chip = juce::Colour (0xffffffff);     p.chipText = p.ink;
    p.hot = juce::Colour (0xffd70015);      p.good = juce::Colour (0xff1d8a3c);
    p.off = juce::Colour (0xffdfe2e9);      p.offInk = juce::Colour (0xff5b5f68);        p.offArc = juce::Colour (0xff8b909b);
    p.offTrack = juce::Colour (0xffc6cbd4); p.offKnob = juce::Colour (0xffeef0f4);       p.offPill = juce::Colour (0xffcfd3dc);
    p.offChip = juce::Colour (0xffeef0f4);  p.offChipText = p.offInk;                    p.offPillText = juce::Colour (0xff50545c);
    p.offRing = juce::Colour (0xffb4bac5);
    return p;
}

inline Palette darkPalette()
{
    Palette p;
    p.bg = juce::Colour (0xff101114);       p.surface = juce::Colour (0xff1d1f24);
    p.ink = juce::Colour (0xfff5f5f7);      p.ink2 = juce::Colour (0xffa6a9b1);          p.ink3 = juce::Colour (0xff71757e);
    p.hairline = juce::Colour (0xff3a3d45); p.accent = juce::Colour (0xff4c9bff);        p.onAccent = juce::Colour (0xff001a36);
    p.control = juce::Colour (0xff282a30);  p.controlHover = juce::Colour (0xff353840);  p.idle = p.ink2;
    p.chip = juce::Colour (0xff5a5e68);     p.chipText = p.ink;
    p.hot = juce::Colour (0xffff453a);      p.good = juce::Colour (0xff30d158);
    p.off = juce::Colour (0xff1d1f24);      p.offInk = juce::Colour (0xffa6a9b1);        p.offArc = juce::Colour (0xff80848e);
    p.offTrack = juce::Colour (0xff363941); p.offKnob = juce::Colour (0xff43464f);       p.offPill = juce::Colour (0xff2c2e35);
    p.offChip = juce::Colour (0xff4a4d57);  p.offChipText = juce::Colour (0xffeceef2);   p.offPillText = p.ink2;
    p.offRing = juce::Colour (0xff4a4d57);
    return p;
}

inline Palette darkSidePalette()
{
    Palette p;
    p.bg = juce::Colour (0xff0a090b);       p.surface = juce::Colour (0xff141216);
    p.ink = juce::Colour (0xffefebe8);      p.ink2 = juce::Colour (0xffa39da0);          p.ink3 = juce::Colour (0xff77717a);
    p.hairline = juce::Colour (0xff2e2b31); p.accent = p.ink;                            p.onAccent = p.bg;
    p.control = juce::Colour (0xff1a181c);  p.controlHover = juce::Colour (0xff2a262d);  p.idle = p.ink2;
    p.chip = p.ink;                         p.chipText = p.bg;
    p.hot = juce::Colour (0xffff3b30);      p.good = juce::Colour (0xff6fcf7a);
    p.off = juce::Colour (0xff100f12);      p.offInk = juce::Colour (0xff8f898e);        p.offArc = juce::Colour (0xff77717a);
    p.offTrack = juce::Colour (0xff3b383f); p.offKnob = juce::Colour (0xff1d1c20);       p.offPill = juce::Colours::black;
    p.offChip = juce::Colour (0xff4a454d);  p.offChipText = juce::Colour (0xffe8e3e6);   p.offPillText = p.offInk;
    p.offRing = juce::Colour (0xff2e2a31);
    p.side = true; p.radius = 3.0f; p.card = 4.0f;
    return p;
}

//==============================================================================
// Type. Two families travel inside the plugin (Assets/fonts, SIL Open Font License), so it looks the same everywhere. Letters
// they lack, such as Hebrew in the name of a sound, come from the system.
enum class Weight { regular, medium, semibold, bold };

// The typefaces are held by every open editor (Look keeps a pointer) and let go with the last one: a static would outlive JUCE and
// crash when the host unloads the plugin.
struct Faces
{
    static juce::Typeface::Ptr load (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }
    using P = juce::Typeface::Ptr;
    const P medium      = load (BinaryData::KaholTextMedium_ttf,         BinaryData::KaholTextMedium_ttfSize),
            semibold    = load (BinaryData::KaholTextSemiBold_ttf,       BinaryData::KaholTextSemiBold_ttfSize),
            bold        = load (BinaryData::KaholTextBold_ttf,           BinaryData::KaholTextBold_ttfSize),
            wide        = load (BinaryData::KaholDisplayWide_ttf,        BinaryData::KaholDisplayWide_ttfSize),
            wideBlack   = load (BinaryData::KaholDisplayWideBlack_ttf,   BinaryData::KaholDisplayWideBlack_ttfSize),
            narrow      = load (BinaryData::KaholDisplayNarrow_ttf,      BinaryData::KaholDisplayNarrow_ttfSize),
            narrowBlack = load (BinaryData::KaholDisplayNarrowBlack_ttf, BinaryData::KaholDisplayNarrowBlack_ttfSize);
};

inline juce::Font fontFrom (const juce::Typeface::Ptr& face, float px, float tracking)
{
    return juce::Font (juce::FontOptions (face).withPointHeight (px).withKerningFactor (tracking));
}

inline juce::Font uiFont (float px, Weight weight = Weight::regular, float tracking = 0.0f)
{
    const juce::SharedResourcePointer<Faces> f;
    return fontFrom (weight == Weight::bold ? f->bold : weight == Weight::semibold ? f->semibold : f->medium, px, tracking);
}

// Names of pedals and amps: wide in the normal look, narrow on the Dark Side.
inline juce::Font displayFont (float px, bool side, bool black = false)
{
    const juce::SharedResourcePointer<Faces> f;
    return side ? fontFrom (black ? f->narrowBlack : f->narrow, px, 0.02f) : fontFrom (black ? f->wideBlack : f->wide, px, -0.02f);
}

inline float textWidth (const juce::Font& f, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (f, text);
}

// Text over a drawing. A halo in the colour of the ground keeps it readable where lines pass behind it.
inline void drawOver (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification just, juce::Colour ink, juce::Colour halo)
{
    if (! halo.isTransparent())
    {
        g.setColour (halo.withMultipliedAlpha (0.34f));
        for (float r : { 1.0f, 2.2f })
            for (int i = 0; i < 8; ++i)
                g.drawText (text, area.translated (r * std::cos ((float) i * juce::MathConstants<float>::pi / 4.0f), r * std::sin ((float) i * juce::MathConstants<float>::pi / 4.0f)), just, false);
    }
    g.setColour (ink);
    g.drawText (text, area, just, false);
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
        setColour (juce::Label::textColourId, p.ink);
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
        g.fillRoundedRectangle (r, pal.radius);
        g.setColour (pal.hairline);
        g.drawRoundedRectangle (r.reduced (0.5f), pal.radius - 0.5f, 1.0f);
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
            g.fillRoundedRectangle (area.reduced (5, 0).toFloat(), juce::jmin (6.0f, pal.radius));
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
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f), pal.radius);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        const bool focused = editor.hasKeyboardFocus (true);
        g.setColour (editor.findColour (focused ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) width, (float) height).reduced (focused ? 0.75f : 0.5f), pal.radius, focused ? 1.5f : 1.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> ((float) width, (float) height).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, pal.radius);
        const bool focused = box.hasKeyboardFocus (true);
        if (focused || pal.side)
        {
            g.setColour (box.findColour (focused ? juce::ComboBox::focusedOutlineColourId : juce::ComboBox::outlineColourId));
            g.drawRoundedRectangle (r, pal.radius, 1.0f);
        }

        const float cx = (float) width - 16.0f, cy = (float) height * 0.5f;
        juce::Path chevron;
        chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
        chevron.lineTo (cx, cy + 2.0f);
        chevron.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.strokePath (chevron, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setMinimumHorizontalScale (0.75f);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool plain = base == pal.control;   // the ones with a colour of their own only shift it a little
        g.setColour (! (over || down) || b.getToggleState() ? base : plain ? hover : base.interpolatedWith (pal.bg, 0.18f));
        g.fillRoundedRectangle (r, pal.radius);
        if (pal.side && plain)
        {
            g.setColour (pal.hairline);
            g.drawRoundedRectangle (r.reduced (0.5f), pal.radius, 1.0f);
        }
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override       { return uiFont (13.0f, Weight::semibold); }
    juce::Font getComboBoxFont (juce::ComboBox& box) override             { return uiFont (box.getHeight() > 36 ? 15.0f : 13.0f, Weight::semibold); }
    juce::Font getPopupMenuFont() override                               { return uiFont (13.0f); }
    juce::Font getLabelFont (juce::Label& label) override
    {
        auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent());
        return box != nullptr ? getComboBoxFont (*box) : uiFont (11.5f, Weight::medium);
    }

private:
    juce::SharedResourcePointer<Faces> faces;
    Palette pal = lightPalette();
    juce::Colour hover;
};
} // namespace kahol_ui
