// The big pieces of the editor: the cards of the pedals and effects, the rows they are dragged in, the amp and the cabinet.
#pragma once

#include "EditorControls.h"
#include "PedalArt.h"
#include "SignalFlow.h"
#include "StillPicture.h"

namespace kahol_ui
{
inline float valueOf (const APVTS& state, const char* key) { return state.getRawParameterValue (KaholProcessor::paramId (key))->load(); }

//==============================================================================
struct CardDef
{
    int id;                              // kahol::Pedal or kahol::Effect
    const char* name; int on;
    juce::uint32 colour; bool darkInk; juce::uint32 ink, glow;
    std::vector<int> knobs, switches;    // the first knob is the big one
    int choice = -1;                     // a parameter with several named positions, in place of the switches
    juce::StringArray positions {};
};

inline const std::vector<CardDef>& pedalDefs()   // by kahol::Pedal
{
    static const std::vector<CardDef> defs = {
        { PedalOcta,  "OCTA",  octaOn,  0xff3d45c4, false, 0xffffffff, 0xff8c93ff, { octaSub, octaUp, octaDry }, {} },
        { PedalCry,   "CRY",   cryOn,   0xff2b2d33, false, 0xffffffff, 0xffd9dce6, { cryPos, cryPeak, crySpeed }, { cryAuto } },
        { PedalFuzz,  "FUZZ",  fuzzOn,  0xff58b947, true,  0xff071f02, 0xff86f06d, { fuzzAmt, fuzzBias, fuzzLevel }, { fuzzSi } },
        { PedalLift,  "LIFT",  liftOn,  0xfff4c52e, true,  0xff1e1700, 0xffffd34a, { liftLevel }, { liftGrit } },
        { PedalSweep, "SWEEP", sweepOn, 0xff7b46d6, false, 0xffffffff, 0xffb78bff, { sweepSens, sweepPeak, sweepVoice }, { sweepDown, sweepFast, sweepHi } },
        { PedalAmber, "AMBER", amberOn, 0xfff08a24, true,  0xff1f0f00, 0xffffa24a, { amberGain, amberTreble, amberLevel }, {} },
        { PedalDuo,   "DUO",   duoOn,   0xffd2325f, false, 0xffffffff, 0xffff5c8a, { duoGain, duoTone, duoLevel }, { duoOpen } },
        { PedalPhase, "PHASE", phaseOn, 0xff8fd3b6, true,  0xff06251a, 0xff8ff0c8, { phaseSpeed, phaseDepth, phaseRegen }, {} },
        { PedalVibe,  "VIBE",  vibeOn,  0xffa03a8c, false, 0xffffffff, 0xfff07adb, { vibeSpeed, vibeInt }, { vibeVib } },
        { PedalSlap,  "SLAP",  slapOn,  0xff0f7672, false, 0xffffffff, 0xff3fd6cc, { slapTime, slapFb, slapBlend }, {} } };
    return defs;
}

inline const std::vector<CardDef>& effectDefs()   // by kahol::Effect
{
    static const std::vector<CardDef> defs = {
        { FxSqueeze, "SQUEEZE", compOn,   0xff33527a, false, 0xffffffff, 0xff7fb0ee, { compAmt, compLevel }, {} },
        { FxSway,    "SWAY",    tremOn,   0xffb9d65a, true,  0xff1b2400, 0xffcfef6a, { tremSpeed, tremDepth }, { tremHarm } },
        { FxSpring,  "SPRING",  springOn, 0xff0e7fa6, false, 0xffffffff, 0xff4cc9f2, { springMix, springDwell, springTone, springDecay }, {} },
        { FxChorus,  "CHORUS",  chorusOn, 0xffa9b4f2, true,  0xff10163a, 0xffb4c0ff, { chorusRate, chorusDepth, chorusMix }, { chorusVib } },
        { FxEcho,    "ECHO",    echoOn,   0xffe4573d, true,  0xff1c0500, 0xffff7a5c, { echoTime, echoFb, echoTone, echoMix }, { echoHeads, echoPing } },
        { FxShimmer, "SHIMMER", shimOn,   0xffead9b0, true,  0xff241a02, 0xffffdf9a, { shimMix, shimBloom, shimTone }, {}, shimVoice, { kBloomNames, NumBlooms } },
        { FxRoom,    "ROOM",    roomOn,   0xff5a4fa8, false, 0xffffffff, 0xffa79bff, { roomMix, roomDecay }, { roomHall } } };
    return defs;
}

// One pedal or effect.
class Card final : public juce::Component
{
public:
    Card (APVTS& s, const CardDef& d, bool isPedal, const Palette& p)
        : def (d), pedal (isPedal), pal (p), footswitch (s, d.on, p, juce::Colour (d.glow)),
          main (s, d.knobs.front(), Knob::Text::below, 10.0f, 15.0f)
    {
        for (size_t i = 0; i < d.knobs.size(); ++i) knobValues[i] = s.getRawParameterValue (KaholProcessor::paramId (kFloats[d.knobs[i]].key));
        for (size_t i = 0; i < d.switches.size(); ++i) switchValues[i] = s.getRawParameterValue (KaholProcessor::paramId (kBools[d.switches[i]].key));
        addAndMakeVisible (main);
        for (size_t i = 1; i < d.knobs.size(); ++i)
        {
            auto* k = small.add (new Knob (s, d.knobs[i], Knob::Text::beside, 9.5f, 13.0f));
            k->setDialSize (34);
            addAndMakeVisible (*k);
        }
        for (int b : d.switches)
        {
            auto* w = switches.add (new Switch (s, b, d.switches.size() == 1, PillStyle()));
            w->onWidthChange = [this] { placeSwitches(); };
            addAndMakeVisible (*w);
        }
        if (d.choice >= 0)
        {
            knobValues[3] = s.getRawParameterValue (KaholProcessor::paramId (kFloats[d.choice].key));   // the drawing sees it as a fourth knob
            choice = std::make_unique<Choice> (s, d.choice, d.positions, PillStyle());
            addAndMakeVisible (*choice);
        }
        footswitch.onStateChange = [this] { restyle(); };
        addAndMakeVisible (footswitch);
        for (auto* child : getChildren()) StillPicture::set (*child, true);   // the drawing moves under them
        setTitle (d.name);
        setRepaintsOnMouseActivity (false);
        restyle();
        follow (0.0f);
    }

    const CardDef& def;
    const bool pedal;
    std::function<void (Card&, const juce::MouseEvent&)> onGrab, onDrag, onDrop, onMenu;

    bool isOn() const { return footswitch.getToggleState(); }
    juce::Colour colour() const { return juce::Colour (def.colour); }

    void setHeld (bool h) { if (held != h) { held = h; repaint(); } }

    void restyle()
    {
        const bool on = isOn();
        const juce::Colour glow (def.glow), ink = on ? (pal.side ? juce::Colour (0xfff6f1ee) : juce::Colour (def.ink)) : pal.offInk;
        KnobStyle k;
        k.ink = k.ink2 = ink; k.side = pal.side;
        k.arc = on ? (pal.side ? glow : juce::Colour (def.ink)) : pal.offArc;
        k.track = pal.side ? pal.offTrack : on ? (def.darkInk ? juce::Colours::black.withAlpha (0.2f) : juce::Colours::white.withAlpha (0.28f)) : pal.offTrack;
        k.body = pal.side ? pal.offKnob : on ? juce::Colours::white : pal.offKnob;
        k.pointer = pal.side ? k.arc : on ? juce::Colour (0xff1d1d1f) : pal.offArc;
        k.halo = pal.side ? juce::Colour (0xff17141a) : juce::Colours::transparentBlack;
        main.setStyle (k);
        for (auto* s : small) s->setStyle (k);

        PillStyle w;
        w.ground = on ? (pal.side ? juce::Colours::black : def.darkInk ? juce::Colours::white.withAlpha (0.4f) : juce::Colours::black.withAlpha (0.32f)) : pal.offPill;
        w.chip = on ? (pal.side ? glow : juce::Colours::white) : pal.offChip;
        w.chipText = on ? (pal.side ? pal.bg : juce::Colour (0xff1d1d1f)) : pal.offChipText;
        w.text = on ? (pal.side ? juce::Colour (0xffc9c3c7) : juce::Colour (def.ink)) : pal.offPillText;
        w.radius = pal.side ? 2.0f : 13.0f; w.chipRadius = pal.side ? 1.0f : 10.0f;
        for (auto* s : switches) s->setStyle (w);
        if (choice != nullptr) choice->setStyle (w);
        repaint();
        if (auto* row = getParentComponent()) row->repaint();   // the shadow lies on the row
    }

    // Keeps the drawing with the settings, and moves it on while the block is on. dt in seconds, 0 while the drawings rest.
    void follow (float dt)
    {
        pedalart::Settings now;
        for (size_t i = 0; i < knobValues.size(); ++i) if (knobValues[i] != nullptr) now.k[i] = knobValues[i]->load();
        for (size_t i = 0; i < def.switches.size(); ++i) now.s[i] = switchValues[i]->load() > 0.5f;
        const float step = isOn() ? dt * (pedal ? pedalart::pedalTurns (def.id, now) : pedalart::effectTurns (def.id, now)) : 0.0f;
        StillPicture::set (*this, step <= 0.0f);   // a card at rest is a picture
        if (now == settings && step <= 0.0f && ! art.path.isEmpty()) return;
        settings = now;
        turn += step;
        if (turn > 1000.0f) turn -= 1000.0f;
        art = pedal ? pedalart::pedal (def.id, settings, turn) : pedalart::effect (def.id, settings, turn);
        art.path.setUsingNonZeroWinding (false);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = isOn();
        const juce::Colour glow (def.glow);
        juce::Path shape;
        shape.addRoundedRectangle (r, pal.card);
        {
            const juce::Graphics::ScopedSaveState save (g);
            g.setColour (on ? (pal.side ? juce::Colour (0xff17141a) : colour()) : pal.off);
            g.fillPath (shape);
            g.reduceClipRegion (shape);

            const auto centre = main.getBounds().toFloat().getCentre().withY ((float) main.getY() + (float) main.getDialSize() * 0.5f);
            const auto place = juce::AffineTransform::translation (centre.x - pedalart::mid, centre.y - pedalart::mid);
            const bool lines = art.stroke > 0.0f;
            const auto ink = on ? (pal.side ? glow : juce::Colour (def.ink)) : pal.offInk;
            const float strength = pal.side ? (on ? (lines ? 0.36f : 0.24f) : 0.13f) : on ? 0.17f : (pal.bg.getBrightness() < 0.5f ? 0.09f : 0.06f);
            const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::curved;
            if (on && pal.side)   // the light spills a little
            {
                g.setColour (ink.withAlpha (strength * 0.22f));
                g.strokePath (art.path, juce::PathStrokeType (art.stroke + 9.0f, joint), place);
            }
            g.setColour (ink.withAlpha (strength));
            if (lines) g.strokePath (art.path, juce::PathStrokeType (art.stroke, joint), place);
            else g.fillPath (art.path, place);
        }

        if (pal.side || held)
        {
            g.setColour (held ? (pal.side ? pal.ink : juce::Colour (def.ink)) : on ? glow : juce::Colour (0xff29262c));
            if (pal.side || held) g.drawRoundedRectangle (r.reduced (held ? 1.0f : 0.5f), pal.card, held ? 2.0f : 1.0f);
        }

        const auto ink = on ? (pal.side ? juce::Colour (0xfff6f1ee) : juce::Colour (def.ink)) : pal.offInk;
        g.setColour (ink.withAlpha (grip ? 1.0f : 0.6f));   // the grip
        for (int i = 0; i < 4; ++i) g.fillRect (juce::Rectangle<float> (14.0f + 6.0f * (float) i, 5.0f, 3.0f, 3.0f));
        g.setFont (nameFont());
        drawOver (g, def.name, { 14.0f, 14.0f, r.getWidth() - 56.0f, 28.0f }, juce::Justification::centredLeft, ink, pal.side ? juce::Colour (0xff17141a) : juce::Colours::transparentBlack);
    }

    void resized() override
    {
        footswitch.setBounds (getWidth() - 46, 8, 40, 40);
        const bool tight = isTight();
        const int big = tight ? 62 : pedal && getWidth() >= 196 ? 88 : 74, dial = tight ? 26 : 34, top = tight ? 54 : 50, bottom = getHeight() - 48;
        const int inset = tight ? 5 : 8;
        main.setDialSize (big);
        main.setBounds (inset, top, big + 12, big + 34);
        const int x = inset + 6 + big + (tight ? 2 : 10), step = juce::jmin (39, (bottom - top + 5) / juce::jmax (1, small.size()));
        int y = (top + bottom) / 2 - (step * small.size() - 5) / 2;
        for (auto* k : small) { k->setDialSize (dial); k->setBounds (x, y, getWidth() - x - (tight ? 1 : 4), 34); y += step; }
        placeSwitches();
    }

    void mouseMove (const juce::MouseEvent& e) override { setGrip (e.y < 48); }
    void mouseExit (const juce::MouseEvent&) override   { setGrip (false); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu (*this, e); }
        else if (onGrab) onGrab (*this, e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && onDrag) onDrag (*this, e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (onDrop) onDrop (*this, e); }

    const pedalart::Art& drawing() const { return art; }

private:
    bool isTight() const { return getWidth() < 178; }   // seven effects share the row: smaller dials
    juce::Font nameFont() const { return displayFont (pal.side ? (isTight() ? 25.0f : 27.0f) : isTight() ? 15.5f : getWidth() < 180 && def.name[5] != 0 ? 17.0f : 19.0f, pal.side); }

    void setGrip (bool g)
    {
        if (g == grip) return;
        grip = g;
        setMouseCursor (g ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint (0, 0, 60, 14);
    }

    void placeSwitches()
    {
        int x = isTight() ? 9 : 14;
        for (auto* s : switches) { s->setBounds (x, getHeight() - 40, s->idealWidth(), 26); x += s->idealWidth() + 5; }
        if (choice != nullptr) choice->setBounds (isTight() ? 5 : 9, getHeight() - 40, juce::jmin (getWidth() - (isTight() ? 10 : 18), choice->idealWidth()), 26);
    }

    std::array<std::atomic<float>*, 4> knobValues {};
    std::array<std::atomic<float>*, 3> switchValues {};
    const Palette& pal;
    Footswitch footswitch;
    Knob main;
    juce::OwnedArray<Knob> small;
    juce::OwnedArray<Switch> switches;
    std::unique_ptr<Choice> choice;
    pedalart::Settings settings;
    pedalart::Art art;
    float turn = 0.0f;
    bool held = false, grip = false;
};

//==============================================================================
// A row of cards. They share the width; when there are more than fit, the row scrolls sideways. Dragging a card moves it along the
// row while the others make room, and the new order is taken over when it is let go.
class CardRow final : public juce::Component,
                      private juce::Timer
{
public:
    CardRow (APVTS& state, const std::vector<CardDef>& defs, bool pedals, const Palette& p) : pal (p), narrowest (pedals ? 182.0f : 150.0f)
    {
        setInterceptsMouseClicks (false, true);
        for (const auto& d : defs)
        {
            auto* c = cards.add (new Card (state, d, pedals, p));
            c->onGrab = [this] (Card& card, const juce::MouseEvent& e) { grabbed = &card; grabX = e.getEventRelativeTo (this).x - card.getX(); lifted = false; };
            c->onDrag = [this] (Card& card, const juce::MouseEvent& e) { drag (card, e); };
            c->onDrop = [this] (Card&, const juce::MouseEvent&) { drop(); };
            c->onMenu = [this] (Card& card, const juce::MouseEvent&) { menu (card); };
            addChildComponent (*c);
        }
    }

    std::function<void (const juce::Array<int>&)> onReorder;   // the cards that show, by id, in their new order
    std::function<void (int)> onRemove;                         // only for a row that cards can leave
    std::function<void()> onMove;                               // the cards stand somewhere else than before

    static constexpr int gap = 12, spill = 12;   // spill: room around the cards for their shadows

    // The cards to show, by id, first to last.
    void show (const juce::Array<int>& order)
    {
        if (order == shown || lifted) return;
        const bool same = order.size() == shown.size();
        shown = order;
        place (same && isShowing());
    }

    const juce::Array<int>& order() const { return shown; }
    Card& card (int id) const { return *cards[id]; }
    int cardsRight() const { return spill + juce::jmin (viewWidth(), contentWidth()); }
    bool overflows() const { return contentWidth() > viewWidth(); }

    // Where the cards stand now, in the coordinates of the parent.
    SignalFlow::Row standing() const
    {
        SignalFlow::Row row;
        for (int id : shown) row.cards.add (cards[id]->getBounds() + getPosition());
        row.view = getBounds().reduced (spill);
        if (lifted && grabbed != nullptr) row.held = grabbed->getBounds() + getPosition();
        return row;
    }
    bool isDragging() const { return lifted; }

    void restyle() { for (auto* c : cards) c->restyle(); repaint(); }
    void follow (float dt) { for (int id : shown) cards[id]->follow (dt); }

    void bringIntoView (int id)
    {
        const int at = shown.indexOf (id);
        if (at < 0) return;
        const float left = (float) at * pitch();
        scrollTo (juce::jlimit (left + (float) cardWidth() - (float) viewWidth(), left, scroll));
    }

    void resized() override { place (false); }

    void paint (juce::Graphics& g) override
    {
        if (pal.side) return;
        for (int id : shown)
        {
            const auto& c = *cards[id];
            if (! c.isOn() && &c != grabbed) continue;
            const auto r = c.getBounds().toFloat();
            const bool up = &c == grabbed && lifted;
            const auto colour = up ? juce::Colours::black : c.colour();
            for (int i = 5; i > 0; --i)
            {
                g.setColour (colour.withAlpha (up ? 0.07f : 0.055f));
                g.fillRoundedRectangle (r.translated (0.0f, 5.0f).expanded ((float) i * 1.4f, (float) i * 1.2f), pal.card + (float) i);
            }
        }
    }

    // Where the row goes on past its end, it fades out.
    void paintOverChildren (juce::Graphics& g) override
    {
        const float reach = 34.0f, w = (float) getWidth(), h = (float) getHeight(), edge = (float) spill - 2.0f;
        const int more = contentWidth() - viewWidth();
        const auto clear = pal.bg.withAlpha (0.0f);
        if (scroll > 1.0f)
        {
            g.setGradientFill (juce::ColourGradient (pal.bg, edge, 0.0f, clear, edge + reach, 0.0f, false));
            g.fillRect (juce::Rectangle<float> (0.0f, 0.0f, edge + reach, h));
        }
        if (more > 0 && scroll < (float) more - 1.0f)
        {
            g.setGradientFill (juce::ColourGradient (clear, w - edge - reach, 0.0f, pal.bg, w - edge, 0.0f, false));
            g.fillRect (juce::Rectangle<float> (w - edge - reach, 0.0f, edge + reach, h));
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const bool sideways = std::abs (w.deltaX) > 0.7f * std::abs (w.deltaY);
        if (! overflows() || (! sideways && ! e.mods.isShiftDown())) { juce::Component::mouseWheelMove (e, w); return; }
        scrollTo (scroll - (sideways ? w.deltaX : w.deltaY) * (w.isSmooth ? 900.0f : 600.0f));
        place (false);
    }

    void moveBy (int id, int step)
    {
        const int from = shown.indexOf (id), to = from + step;
        if (from < 0 || to < 0 || to >= shown.size()) return;
        shown.move (from, to);
        place (isShowing());
        bringIntoView (id);
        if (onReorder) onReorder (shown);
    }

private:
    void moved() { repaint(); if (onMove) onMove(); }
    int viewWidth() const { return getWidth() - 2 * spill; }
    float share() const
    {
        const int n = juce::jmax (1, shown.size());
        return juce::jlimit (narrowest, 300.0f, (float) (viewWidth() - gap * (n - 1)) / (float) n);
    }
    int cardWidth() const { return juce::roundToInt (share()); }
    float pitch() const { return share() + (float) gap; }
    int contentWidth() const { return shown.isEmpty() ? 0 : juce::roundToInt ((float) shown.size() * pitch()) - gap; }
    void scrollTo (float to) { scroll = juce::jlimit (0.0f, (float) juce::jmax (0, contentWidth() - viewWidth()), to); }
    int homeOf (int at) const { return spill + juce::roundToInt ((float) at * pitch() - scroll); }

    void place (bool glide)
    {
        if (getWidth() == 0) return;
        scrollTo (scroll);
        for (int i = 0; i < cards.size(); ++i) if (! shown.contains (i)) cards[i]->setVisible (false);
        for (int i = 0; i < shown.size(); ++i)
        {
            auto* c = cards[shown[i]];
            const int x = glide && c->isVisible() ? c->getX() : homeOf (i);
            if (c != grabbed || ! lifted) c->setBounds (x, spill, cardWidth(), getHeight() - 2 * spill);
            c->setVisible (true);
        }
        if (glide) startTimerHz (60);
        moved();
    }

    void drag (Card& card, const juce::MouseEvent& e)
    {
        if (grabbed != &card) return;
        if (! lifted)
        {
            if (e.getDistanceFromDragStart() < 5) return;
            lifted = true;
            card.setHeld (true);
            card.toFront (false);
        }
        dragX = (float) (e.getEventRelativeTo (this).x - grabX);
        settleDragged();
        startTimerHz (60);
    }

    void settleDragged()
    {
        const int limit = spill + juce::jmin (viewWidth(), contentWidth()) - cardWidth();
        grabbed->setTopLeftPosition (juce::jlimit (spill - 6, limit + 6, juce::roundToInt (dragX)), spill);
        const int to = juce::jlimit (0, shown.size() - 1, juce::roundToInt (((float) (grabbed->getX() - spill) + scroll) / pitch()));
        const int from = shown.indexOf (grabbed->def.id);
        if (from != to) shown.move (from, to);
        moved();
    }

    void drop()
    {
        if (grabbed == nullptr) return;
        const bool moved = lifted;
        grabbed->setHeld (false);
        grabbed = nullptr; lifted = false;
        if (! moved) return;
        startTimerHz (60);
        if (onReorder) onReorder (shown);
    }

    void menu (Card& card)
    {
        const int id = card.def.id, at = shown.indexOf (id);
        juce::PopupMenu m;
        m.addItem (1, "Move left", at > 0);
        m.addItem (2, "Move right", at < shown.size() - 1);
        if (onRemove) { m.addSeparator(); m.addItem (3, juce::String ("Take ") + card.def.name + " off the board"); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&card).withMousePosition(), [safe = juce::Component::SafePointer<CardRow> (this), id] (int result)
        {
            if (safe == nullptr || result == 0) return;
            if (result == 3) safe->onRemove (id); else safe->moveBy (id, result == 1 ? -1 : 1);
        });
    }

    void timerCallback() override
    {
        bool moving = false;
        if (lifted && overflows())   // held against an edge, the row scrolls on
        {
            const float before = scroll;
            if (dragX < (float) spill) scrollTo (scroll - 9.0f);
            else if (dragX > (float) (spill + viewWidth() - cardWidth())) scrollTo (scroll + 9.0f);
            if (before != scroll) { settleDragged(); moving = true; }
        }
        for (int i = 0; i < shown.size(); ++i)
        {
            auto* c = cards[shown[i]];
            if (c == grabbed && lifted) continue;
            const int home = homeOf (i), d = home - c->getX();
            if (d == 0) continue;
            const int step = juce::roundToInt ((float) d * 0.3f);
            c->setTopLeftPosition (step == 0 ? home : c->getX() + step, spill);
            moving = true;
        }
        if (moving) moved();
        else if (! lifted) stopTimer();
    }

    const Palette& pal;
    const float narrowest;   // a row with more cards than fit at this width scrolls
    juce::OwnedArray<Card> cards;   // by id
    juce::Array<int> shown;
    float scroll = 0.0f, dragX = 0.0f;
    Card* grabbed = nullptr;
    int grabX = 0;
    bool lifted = false;
};

//==============================================================================
// The dashed button at the end of the pedals.
class AddButton final : public juce::Button
{
public:
    explicit AddButton (const Palette& p) : juce::Button ("Choose pedals"), pal (p) { setTooltip ("Choose the pedals on the board"); }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        juce::Path edge, dashed;
        edge.addRoundedRectangle (r, pal.card);
        const float dash[] = { 5.0f, 4.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, edge, dash, 2);
        if (over) { g.setColour (pal.control); g.fillPath (edge); }
        g.setColour (pal.side ? juce::Colour (0xff4a464e) : pal.bg.getBrightness() < 0.5f ? juce::Colour (0xff4a4d57) : juce::Colour (0xffa9afbb));
        g.fillPath (dashed);
        const auto c = r.getCentre();
        g.setColour (pal.ink);
        const bool words = r.getWidth() > 150.0f;
        const float y = words ? c.y - 12.0f : c.y;
        g.fillRect (juce::Rectangle<float> (16.0f, 2.4f).withCentre ({ c.x, y }));
        g.fillRect (juce::Rectangle<float> (2.4f, 16.0f).withCentre ({ c.x, y }));
        if (! words) return;
        g.setColour (pal.ink2);
        g.setFont (uiFont (13.0f, Weight::semibold));
        g.drawText ("Add a pedal", r.withTop (c.y + 4.0f).withHeight (20.0f), juce::Justification::centred, false);
    }

private:
    const Palette& pal;
};

// The tray of all ten pedals. It covers the window while open, so a click anywhere else closes it.
class Tray final : public juce::Component
{
public:
    explicit Tray (const Palette& p) : pal (p)
    {
        for (const auto& d : pedalDefs())
        {
            auto* b = buttons.add (new Item (d, p));
            b->onClick = [this, id = d.id] { if (onPick) onPick (id); };
            addAndMakeVisible (*b);
        }
    }

    std::function<void (int)> onPick;
    std::function<void()> onClose;

    void openAt (juce::Point<int> topRight) { panel = juce::Rectangle<int> (topRight.x - 318, topRight.y, 318, 262); resized(); setVisible (true); toFront (false); }

    void setBoard (const juce::Array<int>& on)
    {
        for (int i = 0; i < buttons.size(); ++i)
            if (buttons[i]->getToggleState() != on.contains (i)) buttons[i]->setToggleState (on.contains (i), juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = panel.toFloat();
        for (int i = 10; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (0.028f)); g.fillRoundedRectangle (r.translated (0.0f, 9.0f).expanded ((float) i * 2.4f), pal.card + (float) i * 2.4f); }
        g.setColour (pal.side ? juce::Colour (0xff1d1b20) : pal.surface);
        g.fillRoundedRectangle (r, pal.card);
        if (pal.side) { g.setColour (juce::Colour (0xff3a363e)); g.drawRoundedRectangle (r.reduced (0.5f), pal.card, 1.0f); }
    }

    void resized() override
    {
        const auto inner = panel.reduced (14);
        const int w = (inner.getWidth() - 16) / 3, rows = (buttons.size() + 2) / 3, h = (inner.getHeight() - 8 * (rows - 1)) / rows;
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setBounds (inner.getX() + (i % 3) * (w + 8), inner.getY() + (i / 3) * (h + 8), w, h);
    }

    void mouseDown (const juce::MouseEvent& e) override { if (! panel.contains (e.getPosition()) && onClose) onClose(); }

private:
    struct Item final : juce::Button
    {
        Item (const CardDef& d, const Palette& p) : juce::Button (d.name), def (d), pal (p) {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const bool on = getToggleState();
            auto ground = on ? juce::Colour (pal.side ? def.glow : def.colour) : pal.side ? juce::Colour (0xff2b282f) : pal.bg.getBrightness() < 0.5f ? pal.control : juce::Colour (0xffe4e7ed);
            if (over) ground = ground.interpolatedWith (pal.ink, 0.08f);
            g.setColour (ground);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), pal.radius);
            g.setColour (on ? (pal.side ? pal.bg : juce::Colour (def.ink)) : pal.side ? juce::Colour (0xffb5afb3) : pal.ink2);
            g.setFont (displayFont (pal.side ? 19.0f : 13.0f, pal.side));
            g.drawText (def.name, getLocalBounds(), juce::Justification::centred, false);
        }
        const CardDef& def;
        const Palette& pal;
    };

    const Palette& pal;
    juce::OwnedArray<Item> buttons;
    juce::Rectangle<int> panel;
};

//==============================================================================
struct AmpDef
{
    int amp;                                     // the engine's number for this amp
    bool darkSide;                               // which list shows it
    const char* name; const char* spec; const char* cab; int cones;
    juce::uint32 top, deep, light;
    std::vector<int> knobs, switches;
};

constexpr int numAmpTabs = 10;
inline const AmpDef& ampDef (int tab)
{
    static const AmpDef defs[numAmpTabs] = {
        { Glass,   false, "GLASS",      "40 W / 1x15",        "1x15 OPEN",      1, 0xff1f6ccf, 0xff0a3a8c, 0xffbfe2ff, { glassVol, glassBass, glassTreble }, { glassBright } },
        { Head,    false, "HEADROOM",   "100 W / 2x12",       "2x12 CLOSED",    2, 0xff3f45b0, 0xff181c5c, 0xffc9c4ff, { headGain, headBass, headMid, headTreble, headMaster }, { headBright, headDeep, headBoost } },
        { Edge,    false, "EDGE",       "50 W / 2x12",        "2x12 OPEN",      2, 0xffbc5418, 0xff6a2508, 0xffffd08a, { edgeGain, edgeBass, edgeMid, edgeTreble, edgePres, edgeMaster }, { edgeBright, edgeThick } },
        { Stack,   false, "STACK",      "100 W / 4x12",       "4x12 CLOSED",    4, 0xffb51f39, 0xff560a19, 0xffffb9a6, { stackGain, stackBass, stackMid, stackTreble, stackPres, stackMaster }, { stackLead, stackTight } },
        { Trio,    false, "TRIO",       "3 AMPS IN PARALLEL", "3 MATCHED CABS", 2, 0xff16737a, 0xff083a40, 0xffa6f5ea, { trioGlass, trioHead, trioEdge }, {} },
        { HiStack, true,  "DARK STACK", "100 W / 4x12",       "4x12 CLOSED",    4, 0xff1c0d10, 0xff0c0708, 0xffff3b4e, { hstackGain, hstackBass, hstackMid, hstackTreble, hstackPres, hstackMaster }, { hstackTight, hstackBright } },
        { Razor,   true,  "RAZOR",      "120 W / 4x12",       "4x12 CLOSED",    4, 0xff11161b, 0xff090b0d, 0xffbfe3ff, { razorGain, razorBass, razorMid, razorTreble, razorPres, razorMaster }, { razorTight, razorBright } },
        { Iron,    true,  "IRON",       "150 W / 4x12",       "4x12 DEEP",      4, 0xff1b110c, 0xff0b0807, 0xffff6a2b, { ironGain, ironBass, ironMid, ironTreble, ironPres, ironMaster }, { ironScoop, ironDeep } },
        { Velvet,  true,  "VELVET",     "50 W / 2x12",        "2x12 CLOSED",    2, 0xff1a0f19, 0xff0b080b, 0xfff58ad0, { velvetGain, velvetBass, velvetMid, velvetTreble, velvetPres, velvetMaster }, { velvetLong, velvetWarm } },
        { Blend,   true,  "BLEND",      "4 AMPS IN PARALLEL", "4 MATCHED CABS", 4, 0xff17130c, 0xff0a0907, 0xffffc98a, { blendStack, blendRazor, blendIron, blendVelvet }, {} } };
    return defs[juce::jlimit (0, numAmpTabs - 1, tab)];
}

class AmpTab final : public juce::Button
{
public:
    AmpTab (const AmpDef& d, const Palette& p) : juce::Button (d.name), def (d), pal (p) { setTooltip (d.spec); }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = getToggleState(), dark = pal.bg.getBrightness() < 0.5f;
        const juce::Colour own (def.darkSide ? def.light : def.top);
        g.setColour (on ? (pal.side ? juce::Colour (0xff2a262d) : juce::Colour (def.top)) : over ? pal.controlHover : pal.side ? pal.surface : dark ? pal.control : juce::Colour (0xffdadee6));
        g.fillRoundedRectangle (r, pal.radius);
        const auto font = displayFont (pal.side ? 20.0f : 14.0f, pal.side);
        const float mark = pal.side ? 14.0f : 10.0f, w = textWidth (font, getName()), x = (r.getWidth() - w - mark - 8.0f) * 0.5f;
        g.setColour (pal.side ? juce::Colour (def.light) : on ? juce::Colours::white : dark ? own.brighter (0.4f) : own);
        if (pal.side) g.fillRect (juce::Rectangle<float> (x, r.getCentreY() - 1.5f, mark, 3.0f));
        else g.fillEllipse (x, r.getCentreY() - 5.0f, mark, mark);
        g.setColour (on ? juce::Colours::white : pal.side ? pal.ink2 : dark ? pal.ink2 : juce::Colour (0xff3c3f46));
        g.setFont (font);
        g.drawText (getName(), r.withTrimmedLeft (x + mark + 8.0f), juce::Justification::centredLeft, false);
    }

private:
    const AmpDef& def;
    const Palette& pal;
};

// The front of one amp. A light behind it grows with the gain and moves with the playing.
class AmpPanel final : public juce::Component
{
public:
    AmpPanel (APVTS& s, const AmpDef& d, const Palette& p) : state (s), def (d), pal (p), level (s, ampLevel, Knob::Text::below, 11.0f, 18.0f)
    {
        mixer = d.amp == Trio || d.amp == Blend;
        const bool full = d.knobs.size() > 5;
        for (size_t i = 0; i < d.knobs.size(); ++i)
        {
            auto* k = knobs.add (new Knob (s, d.knobs[i], Knob::Text::below, 11.0f, 18.0f));
            k->setDialSize (i == 0 && ! mixer ? (full ? 100 : 114) : full ? 80 : d.knobs.size() == 5 ? 88 : 102);
            addAndMakeVisible (*k);
        }
        for (int b : d.switches) addAndMakeVisible (*switches.add (new Switch (s, b, true, PillStyle())));
        level.setDialSize (66);
        addAndMakeVisible (level);
        for (auto* child : getChildren()) StillPicture::set (*child, true);   // the light moves under them
        restyle();
    }

    void restyle()
    {
        const juce::Colour light (def.light);
        KnobStyle k;
        k.ink = k.ink2 = juce::Colours::white; k.side = pal.side;
        k.body = pal.side ? juce::Colour (0xff1d1c20) : juce::Colours::white;
        k.pointer = pal.side ? light : juce::Colour (def.deep);
        k.arc = pal.side ? light : juce::Colours::white;
        k.track = pal.side ? juce::Colour (0xff3b383f) : juce::Colours::white.withAlpha (0.22f);
        for (auto* n : knobs) n->setStyle (k);
        level.setStyle (k);
        PillStyle w;
        w.ground = pal.side ? juce::Colours::black : juce::Colours::black.withAlpha (0.42f);
        w.chip = pal.side ? light : juce::Colours::white;
        w.chipText = pal.side ? juce::Colour (0xff0a090b) : juce::Colour (def.deep);
        w.text = juce::Colours::white;
        w.height = 34.0f; w.font = 11.0f; w.pad = 8.0f; w.radius = pal.side ? 2.0f : 17.0f; w.chipRadius = pal.side ? 1.0f : 14.0f;
        for (auto* s : switches) s->setStyle (w);
        layers = {};
        resized(); repaint();
    }

    // playing: 0 to 1, how loud the guitar is right now
    void follow (float playing)
    {
        float heat = 0.0f;
        if (mixer) { for (int k : def.knobs) heat += valueOf (state, kFloats[k].key) / (float) def.knobs.size(); }
        else heat = valueOf (state, kFloats[def.knobs.front()].key);
        const float next = (0.3f + 0.7f * heat);
        if (std::abs (next - warmth) < 0.004f && std::abs (playing - glow) < 0.015f) return;
        warmth = next; glow = playing;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float w = r.getWidth();
        const float scale = juce::jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto past = pastPixel (*this, scale);
        if (layers[0].isNull() || std::abs (scale - layerScale) > 0.0001f || past != layerPast) drawLayers (scale, past);
        const float strength[3] = { 1.0f, warmth * (0.25f + 0.6f * glow), warmth * (0.35f + 0.65f * glow) };
        for (size_t i = 0; i < layers.size(); ++i)
        {
            g.setOpacity (juce::jlimit (0.0f, 1.0f, strength[i]));
            g.drawImageTransformed (layers[i], fromPixels (layerPast, layerScale));
        }

        g.setColour (pal.side ? juce::Colour (0xfffff6f0) : juce::Colours::white);
        const float size = pal.side ? 72.0f : 54.0f;
        const float room = (switches.isEmpty() ? w : (float) switches.getFirst()->getX()) - 25.0f - 24.0f;   // a long name keeps clear of the switches
        const auto nameFont = displayFont (size, pal.side, true);
        g.setFont (nameFont.withPointHeight (size * juce::jmin (1.0f, room / textWidth (nameFont, def.name))));
        g.drawText (def.name, juce::Rectangle<float> (25.0f, 14.0f, w - 50.0f, size * 0.95f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::white);
        g.setFont (uiFont (13.0f, Weight::semibold, 0.03f));
        g.drawText (def.spec, juce::Rectangle<float> (26.0f, 16.0f + size * 0.9f + 5.0f, 400.0f, 18.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> ((float) level.getX() - 20.0f, (float) level.getY() - 1.0f, 1.0f, (float) level.getHeight() + 1.0f));
    }

    void resized() override
    {
        const int bottom = getHeight() - 13, words = 40;
        int right = getWidth() - 26;
        for (int i = switches.size(); --i >= 0;) { const int w = switches[i]->idealWidth(); switches[i]->setBounds (right - w, 16, w, 34); right -= w + 8; }
        const int lw = juce::jmax (66, level.idealWidth());
        level.setBounds (getWidth() - 26 - lw, bottom - 66 - words, lw, 66 + words);
        int x = 26;
        const int gap = knobs.size() > 5 ? 14 : knobs.size() == 5 ? 30 : 48;
        for (auto* k : knobs)
        {
            const int w = k->idealWidth(), h = k->getDialSize() + words;
            k->setBounds (x, bottom - h, w, h);
            x += w + gap;
        }
    }

private:
    // The ground, and the two layers of light at full strength: the glow, and the slats it falls through. Each is drawn once, at the size
    // of the screen's own pixels, so following the guitar only means laying three pictures over each other.
    void drawLayers (float scale, juce::Point<float> past)
    {
        layerScale = scale; layerPast = past;
        const auto r = getLocalBounds().toFloat();
        const float w = r.getWidth(), h = r.getHeight();
        const juce::Colour light (def.light);
        juce::Path shape;
        shape.addRoundedRectangle (r, pal.side ? 4.0f : 26.0f);
        auto falloff = [&] (float cx, float cy, float rx, float ry, float end)
        {
            juce::ColourGradient grad (light, 0.0f, 0.0f, light.withAlpha (0.0f), 1000.0f * end, 0.0f, true);
            juce::FillType fill (grad);
            fill.transform = juce::AffineTransform::scale (rx * w / 1000.0f, ry * h / 1000.0f).translated (cx * w, cy * h);
            return fill;
        };
        auto draw = [&] (juce::Image& image, auto&& content)
        {
            image = juce::Image (juce::Image::ARGB, (int) std::ceil (w * scale + past.x), (int) std::ceil (h * scale + past.y), true);
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale).translated (past));
            g.reduceClipRegion (shape);
            content (g);
        };
        draw (layers[0], [&] (juce::Graphics& g)
        {
            const float sx = 0.342f, sy = 0.94f, len = w * sx + h * sy;   // a gradient at 160 degrees
            const auto c = r.getCentre();
            g.setGradientFill (juce::ColourGradient (juce::Colour (def.top), c.x - sx * len * 0.5f, c.y - sy * len * 0.5f, juce::Colour (def.deep), c.x + sx * len * 0.5f, c.y + sy * len * 0.5f, false));
            g.fillRect (r);
            if (pal.side) { g.setColour (juce::Colour (0xff3a353c)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f); }
        });
        draw (layers[1], [&] (juce::Graphics& g)
        {
            g.setFillType (pal.side ? falloff (0.5f, 1.08f, 0.62f, 0.85f, 0.75f) : falloff (0.72f, 0.0f, 0.6f, 1.0f, 0.72f));
            g.fillRect (r);
        });
        draw (layers[2], [&] (juce::Graphics& g)
        {
            g.setFillType (pal.side ? falloff (0.5f, 1.0f, 0.7f, 0.9f, 0.85f) : falloff (0.72f, 0.0f, 0.75f, 1.2f, 0.78f));
            if (pal.side) for (float y = 0.0f; y < h; y += 13.0f) g.fillRect (juce::Rectangle<float> (0.0f, y, w, 2.0f));
            else for (float x = 0.0f; x < w; x += 14.0f) g.fillRect (juce::Rectangle<float> (x, 0.0f, 3.0f, h));
        });
    }

    APVTS& state;
    const AmpDef& def;
    const Palette& pal;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Switch> switches;
    Knob level;
    std::array<juce::Image, 3> layers;
    float layerScale = 1.0f;
    juce::Point<float> layerPast;
    float warmth = 0.5f, glow = 0.3f;
    bool mixer = false;
};

//==============================================================================
// The cabinet: the speakers, and the microphone that is dragged across the one it listens to.
class CabView final : public juce::Component
{
public:
    CabView (APVTS& state, const Palette& p)
        : pal (p),
          position (*state.getParameter (KaholProcessor::paramId (kFloats[cabPos].key)), [this] (float v) { pos = v; moved(); }),
          distance (*state.getParameter (KaholProcessor::paramId (kFloats[cabDist].key)), [this] (float v) { dist = v; moved(); })
    {
        position.sendInitialUpdate(); distance.sendInitialUpdate();
        setTitle ("Microphone position");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    std::function<void()> onMoved;
    float getPosition() const { return pos; }

    void show (int cones, juce::Colour lightColour, bool irInUse)
    {
        if (cones == count && lightColour == light && irInUse == ir) return;
        count = cones; light = lightColour; ir = irInUse;
        setMouseCursor (ir ? juce::MouseCursor::NormalCursor : juce::MouseCursor::DraggingHandCursor);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        juce::Path shape;
        shape.addRoundedRectangle (r, pal.side ? 2.0f : 12.0f);
        g.reduceClipRegion (shape);
        g.fillAll (juce::Colour (pal.side ? 0xff08070a : 0xff23262c));
        if (ir) g.beginTransparencyLayer (0.4f);

        const float scale = count == 1 ? 1.06f : 0.8f, step = 144.0f, cx = coneX(), cy = r.getCentreY();
        cone (g, cx, cy, scale);
        if (count > 1) cone (g, cx + step, cy, scale);
        if (count > 2) { cone (g, cx, cy + step, scale); cone (g, cx + step, cy + step, scale); }
        if (ir)
        {
            g.endTransparencyLayer();
            g.setColour (juce::Colours::white);
            g.setFont (uiFont (13.0f, Weight::semibold));
            g.drawText ("The microphone is part of this IR", r, juce::Justification::centred, false);
            return;
        }

        const auto mic = micAt();
        juce::Path string;
        const float dash[] = { 3.0f, 4.0f };
        juce::Path straight; straight.startNewSubPath (cx, cy); straight.lineTo (mic);
        juce::PathStrokeType (1.5f).createDashedStroke (string, straight, dash, 2);
        g.setColour (juce::Colours::white);
        g.fillPath (string);

        // further away, the microphone comes towards you: bigger, with its shadow falling longer
        const float d = dist * 10.0f, ms = 1.0f + d * 0.035f;
        g.setColour (juce::Colours::black.withAlpha (0.6f - d * 0.035f));
        g.fillEllipse (juce::Rectangle<float> (34.0f * ms, 34.0f * ms).withCentre ({ mic.x + 3.0f + d * 1.6f, mic.y + 4.0f + d * 2.0f }));
        g.setColour (juce::Colour (pal.side ? 0xffefebe8 : 0xffffffff));
        g.fillEllipse (juce::Rectangle<float> (34.0f * ms, 34.0f * ms).withCentre (mic));
        g.setColour (juce::Colour (0xff17181b));
        g.fillEllipse (juce::Rectangle<float> (26.0f * ms, 26.0f * ms).withCentre (mic));
        g.setColour (juce::Colour (0xff8b9099));
        const float grille[6][4] = { { -9, -5, 9, -5 }, { -11, 0, 11, 0 }, { -9, 5, 9, 5 }, { -5, -10, -5, 10 }, { 0, -12, 0, 12 }, { 5, -10, 5, 10 } };
        for (const auto& l : grille) g.drawLine (mic.x + l[0] * ms, mic.y + l[1] * ms, mic.x + l[2] * ms, mic.y + l[3] * ms, 1.2f * ms);
    }

    void mouseDown (const juce::MouseEvent& e) override        { if (! ir) { position.beginGesture(); held = true; aim (e); } }
    void mouseDrag (const juce::MouseEvent& e) override        { if (held) aim (e); }
    void mouseUp (const juce::MouseEvent&) override            { if (held) { held = false; position.endGesture(); } }
    void mouseDoubleClick (const juce::MouseEvent&) override   { if (! ir) position.setValueAsCompleteGesture (kFloats[cabPos].def); }

private:
    float coneX() const { return count == 1 ? (float) getWidth() * 0.5f : 92.0f; }
    float reach() const { return count == 1 ? 80.0f : 60.0f; }
    juce::Point<float> micAt() const { return { coneX() + std::cos (angle) * pos * reach(), (float) getHeight() * 0.5f + std::sin (angle) * pos * reach() }; }

    void aim (const juce::MouseEvent& e)
    {
        const auto v = e.position - juce::Point<float> (coneX(), (float) getHeight() * 0.5f);
        if (v.getDistanceFromOrigin() > 1.0f) angle = std::atan2 (v.y, v.x);   // only the distance from the centre is heard; the angle is where you left it
        position.setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, v.getDistanceFromOrigin() / reach()));
        repaint();
    }

    void moved() { repaint(); if (onMoved) onMoved(); }

    void cone (juce::Graphics& g, float x, float y, float s) const
    {
        auto disc = [&] (float r) { return juce::Rectangle<float> (2.0f * r * s, 2.0f * r * s).withCentre ({ x, y }); };
        g.setColour (juce::Colour (pal.side ? 0xff131116 : 0xff30343c)); g.fillEllipse (disc (86.0f));
        g.setColour (juce::Colour (pal.side ? 0xff39343c : 0xff4b505a)); g.drawEllipse (disc (86.0f), 2.0f * s);
        g.setColour (juce::Colour (pal.side ? 0xff1b181e : 0xff3c414b)); g.fillEllipse (disc (75.0f));
        g.setColour (juce::Colour (pal.side ? 0xff2c2830 : 0xff525864));
        for (float r : { 66.0f, 54.0f, 42.0f }) g.drawEllipse (disc (r), 2.0f * s);
        g.setColour (light.withAlpha (pal.side ? 0.55f : 0.9f)); g.fillEllipse (disc (27.0f));
        g.setColour (light.withAlpha (0.5f)); g.fillEllipse (disc (18.0f));
    }

    const Palette& pal;
    int count = 1;
    juce::Colour light = juce::Colours::white;
    bool ir = false, held = false;
    float pos = 0.35f, dist = 0.2f, angle = -0.6f;
    juce::ParameterAttachment position, distance;
};

// A plain horizontal slider.
class Fader final : public juce::Slider
{
public:
    explicit Fader (const Palette& p) : juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox), pal (p) {}
    juce::Colour colour;

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float x = getPositionOfValue (getValue()), y = r.getCentreY();
        const auto track = juce::Rectangle<float> (0.0f, y - 3.0f, r.getWidth(), 6.0f);
        g.setColour (pal.side ? juce::Colour (0xff3b383f) : pal.control);
        g.fillRoundedRectangle (track, 3.0f);
        g.setColour (isEnabled() ? colour : pal.ink3);
        g.fillRoundedRectangle (track.withRight (x), 3.0f);
        g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre ({ x, y }));
    }

private:
    const Palette& pal;
};
} // namespace kahol_ui
