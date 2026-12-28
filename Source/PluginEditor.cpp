// The window of the plugin. The controls it is made of live in EditorControls.h, the big pieces in EditorPanels.h.
#include "PluginEditor.h"
#include "EditorPanels.h"

using namespace kahol_ui;

namespace
{
// The fixed layout grid, in the base size of the editor.
namespace grid
{
const int left = 24, width = 1152, right = left + width;
const int headerRow = 18, headerHeight = 52;
const int stripRow = 82, stripHeight = 38;
const int pedalsRow = 132, pedalsHeight = 214;
const int ampRow = 358, ampHeight = 302, tabsHeight = 40, cabWidth = 312, faceWidth = width - cabWidth - 12;
const int effectsRow = 672, effectsHeight = 208;
}

constexpr int ticksPerSecond = 30;   // how often the window follows the sound
}

//==============================================================================
class KaholEditor::Content final : public juce::Component,
                                   private juce::DarkModeSettingListener
{
public:
    Content (KaholProcessor& p, Look& lk)
        : processor (p), state (p.apvts), look (lk),
          inKnob (state, inGain, Knob::Text::beside, 10.0f, 14.0f), gateKnob (state, inGate, Knob::Text::beside, 10.0f, 14.0f), outKnob (state, outMaster, Knob::Text::beside, 10.0f, 14.0f),
          meter (pal), tuner (pal), match (pal), guide (pal),
          pedals (state, pedalDefs(), true, pal), effects (state, effectDefs(), false, pal), addBtn (pal), flow (pal), tray (pal),
          cab (state, pal), distance (pal),
          ampAttachment (*state.getParameter ("amp_sel"), [this] (float v) { showAmp (juce::roundToInt (v)); })
    {
        setOpaque (true);
        addAndMakeVisible (ground);

        // the two rows: drag, right click and the board of pedals
        pedals.onReorder = [this] (const juce::Array<int>& order) { reorder (true, order); };
        effects.onReorder = [this] (const juce::Array<int>& order) { reorder (false, order); };
        pedals.onRemove = [this] (int id) { showPedal (id, false); };
        addAndMakeVisible (pedals);
        addAndMakeVisible (effects);
        addBtn.onClick = [this] { openTray(); };
        addAndMakeVisible (addBtn);
        tray.onPick = [this] (int id) { showPedal (id, (processor.getChain().board >> id & 1u) == 0); };
        tray.onClose = [this] { closeTray(); };

        for (int i = 0; i < numAmpTabs; ++i)
        {
            auto* tab = tabs.add (new AmpTab (ampDef (i), pal));
            tab->setRadioGroupId (7);
            tab->setClickingTogglesState (true);
            tab->onClick = [this, i] { if (tabs[i]->getToggleState()) ampAttachment.setValueAsCompleteGesture ((float) ampDef (i).amp); };
            addChildComponent (*tab);
            addChildComponent (*faces.add (new AmpPanel (state, ampDef (i), pal)));
        }

        // guitars: one click changes INPUT to suit the guitar in your hands
        for (int i = 0; i < KaholProcessor::numGuitars; ++i)
        {
            auto* choice = guitarBtns.add (new Segment (juce::String (i + 1), pal));
            choice->setRadioGroupId (8);
            choice->setClickingTogglesState (true);
            choice->onClick = [this, i] { if (guitarBtns[i]->getToggleState()) { processor.setGuitar (i); sync(); } };
            addAndMakeVisible (*choice);
        }

        // the two banks of the board
        for (int i = 0; i < KaholProcessor::numBanks; ++i)
        {
            auto* choice = bankBtns.add (new Segment (i == 0 ? "A" : "B", pal));
            choice->setRadioGroupId (9);
            choice->setClickingTogglesState (true);
            choice->setTitle (juce::String ("Bank ") + (i == 0 ? "A" : "B"));
            choice->onClick = [this, i] { if (bankBtns[i]->getToggleState()) { processor.setBank (i); sync(); } };
            addAndMakeVisible (*choice);
        }

        for (auto* k : { &inKnob, &gateKnob, &outKnob }) { k->setDialSize (40); addAndMakeVisible (*k); }
        addAndMakeVisible (meter);

        // sounds: the list, saving under a name, deleting one of your own
        presetBox.setTextWhenNothingSelected ("Choose a sound");
        presetBox.setTitle ("Sound");
        presetBox.onChange = [this] { choosePreset(); };
        addAndMakeVisible (presetBox);
        rebuildPresetList();

        saveBtn.onClick = [this] { if (naming == Naming::sound) commitName(); else beginNaming (Naming::sound); };
        cancelBtn.setTitle ("Cancel");
        cancelBtn.onClick = [this] { endNaming(); };
        addAndMakeVisible (saveBtn);
        addChildComponent (cancelBtn);
        nameEditor.setFont (uiFont (15.0f, Weight::semibold));
        nameEditor.setIndents (10, 10);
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
        moreBtn.setButtonText ("More");
        moreBtn.onClick = [this] { showMore(); };
        addAndMakeVisible (moreBtn);
        sideBtn.onClick = [this] { switchSide(); };
        addAndMakeVisible (sideBtn);
        guide.onClose = [this] { showGuide (false); };
        addChildComponent (guide);

        // the cabinet: its microphone, and the impulse response that can take its place
        cab.onMoved = [this] { ground.repaint (cabArea()); };
        addAndMakeVisible (cab);
        distance.setTitle ("Microphone distance");
        distance.onValueChange = [this] { ground.repaint (cabArea()); };
        addAndMakeVisible (distance);
        distanceAttachment = std::make_unique<APVTS::SliderAttachment> (state, KaholProcessor::paramId (kFloats[cabDist].key), distance);
        loadIr.setButtonText ("Load IR");
        loadIr.onClick = [this] { chooseIr(); };
        addAndMakeVisible (loadIr);
        irNames = KaholProcessor::builtInIrNames();
        irBox.setTitle ("Cabinet");
        irBox.addItem ("Amp's own cabinet", 1);
        irBox.addSeparator();
        for (int i = 0; i < irNames.size(); ++i)
            irBox.addItem (irNames[i].dropLastCharacters (4).replaceCharacter ('-', ' '), i + 2);
        irBox.setSelectedId (1, juce::dontSendNotification);
        irBox.onChange = [this]
        {
            const int id = irBox.getSelectedId();
            if (id == 1) processor.clearCabIR(); else if (id > 1) processor.loadBuiltInIR (irNames[id - 2]);
            sync();
        };
        addAndMakeVisible (irBox);

        pedals.onMove = effects.onMove = [this] { routeFlow(); };
        addAndMakeVisible (flow);
        addChildComponent (tray);
        addChildComponent (toast);
        // On a Mac everything between two moving things is drawn again with them. What stands still is kept as a picture, so that costs little.
        for (auto* child : getChildren())
            if (child != &pedals && child != &effects && child != &flow && child != &meter && child != &nameEditor && dynamic_cast<AmpPanel*> (child) == nullptr)
                StillPicture::set (*child, true);
        guide.toFront (false);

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
            if (tray.isVisible()) { closeTray(); return true; }
            if (matchTicks >= 0) { endMatch(); return true; }
            return false;
        }
        // 9 switches between the normal look and Dark Side, each side coming back with the sound you left it on.
        // (Not Space: inside a DAW that is Play.)
        if (code == '9' && ! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
        {
            switchSide();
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
                { 'O', "octa_on" }, { 'C', "cry_on" }, { 'F', "phase_on" }, { 'V', "vibe_on" }, { 'Z', "fuzz_on" } };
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
                    sync();   // brings the pedal onto the board if it was not there
                    for (int id = 0; id < NumPedals; ++id)
                        if (KaholProcessor::paramId (kBools[kPedalOn[id]].key) == k.id) pedals.bringIntoView (id);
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

    // Follows everything that can change behind the window's back: the host, the keys, another window.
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
        }

        syncChain();

        // board
        const int active = processor.getActiveSlot();
        const bool armed = storeBtn.getToggleState();
        bool renamed = false;
        for (int i = 0; i < slots.size(); ++i) renamed = slots[i]->setSound (processor.getSlotName (i), i == active, armed) || renamed;
        storeBtn.setButtonText (armed ? "Pick" : "Store");
        for (int i = 0; i < bankBtns.size(); ++i) bankBtns[i]->setToggleState (i == processor.getBank(), juce::dontSendNotification);
        if (renamed) layoutSlots();

        // guitars
        for (int i = 0; i < guitarBtns.size(); ++i)
        {
            const auto guitarName = processor.getGuitarName (i);
            const bool picked = i == processor.getGuitar();
            // the guitar in your hands shows the name you gave it, the others their numbers
            const auto label = picked && guitarName != "GTR " + juce::String (i + 1) ? guitarName : juce::String (i + 1);
            guitarBtns[i]->setTitle ("Guitar: " + guitarName);
            if (guitarBtns[i]->getName() != label) { guitarBtns[i]->setName (label); layoutHeader(); ground.repaint(); }
            guitarBtns[i]->setToggleState (picked, juce::dontSendNotification);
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

        if (noticeTicks > 0 && --noticeTicks == 0) toast.setVisible (false);
        if (tuner.isVisible() && ++tunerTick % 2 == 0) tuner.setReading (processor.readTunerPitch());
        {
            // TUNE shows on the tuner strip, and on the Tuner button while it is away from 0
            const int st = kahol::semitonesOf (processor.apvts.getRawParameterValue ("in_tune")->load());
            tuner.setTune (st);
            const auto text = st == 0 ? juce::String ("Tuner") : (st > 0 ? "Tune +" : "Tune -") + juce::String (std::abs (st));
            if (tunerBtn.getButtonText() != text) { tunerBtn.setButtonText (text); layoutHeader(); }
        }

        const auto ir = processor.getCabIRName();
        if (ir != irName)
        {
            irName = ir;
            const int builtIn = irNames.indexOf (ir);
            if (ir.isEmpty()) irBox.setSelectedId (1, juce::dontSendNotification);
            else if (builtIn >= 0) irBox.setSelectedId (builtIn + 2, juce::dontSendNotification);
            else { irBox.setSelectedId (0, juce::dontSendNotification); irBox.setText (ir, juce::dontSendNotification); }
            distance.setEnabled (ir.isEmpty());
            ground.repaint (cabArea());
        }
        cab.show (ampDef (shown).cones, juce::Colour (ampDef (shown).light), ir.isNotEmpty());

        // the light of the amp breathes with the guitar, the drawings of the pedals run
        const float in = processor.inMeter.exchange (0.0f), out = processor.outMeter.exchange (0.0f);
        meter.push (in, out);
        const float loud = juce::jlimit (0.22f, 1.0f, (juce::Decibels::gainToDecibels (in, -60.0f) + 42.0f) / 38.0f);
        playing = motion ? juce::jmax (loud, playing * 0.965f) : 0.22f;
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jlimit (0.0, 0.1, (now - lastTick) / 1000.0);
        lastTick = now;
        // Nobody plays: the drawings come to rest after a few seconds, so an open window costs next to nothing. Only playing sets them going
        // again (a knob that is turned redraws its own card). The hum of a guitar that hangs there is not playing: hum follows the quietest
        // the input gets, and a note has to stand well above it. While they run they move 15 times a second, enough for patterns this slow.
        hum = in < hum ? hum + (in - hum) * juce::jmin (1.0f, 4.0f * dt) : juce::jmin (0.01f, hum + 0.002f * dt);
        const bool played = motion && in > juce::jmax (0.008f, 4.0f * hum);
        awake = played ? 3.0f : juce::jmax (0.0f, awake - dt);
        heard = played ? 1.0f : juce::jmax (0.0f, heard - dt);
        drawingTime += dt;
        if (++drawingTick % 2 == 0)
        {
            faces[shown]->follow (playing);
            const float step = motion ? drawingTime * juce::jmin (1.0f, awake) : 0.0f;   // the last second slows down
            pedals.follow (step);
            effects.follow (step);
            flow.follow (motion && (heard > 0.0f || pedals.isDragging() || effects.isDragging()), drawingTime);   // with the drawings, in the same repaint
            drawingTime = 0.0f;
        }
    }

    // A click on the KAHOL logo switches the look between Dark Side and the normal theme.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (logoArea().contains (e.getPosition())) switchSide();
    }

    // Everything that lies under the controls.
    void paintGround (juce::Graphics& g)
    {
        using namespace grid;
        const auto& amp = ampDef (shown);
        g.fillAll (pal.bg);
        if (pal.side)   // the room is lit by the amp
        {
            const juce::Colour light (amp.light);
            juce::ColourGradient glow (light.withAlpha (0.17f), 0.0f, 0.0f, light.withAlpha (0.0f), 100.0f, 0.0f, true);
            juce::FillType fill (glow);
            fill.transform = juce::AffineTransform::scale (7.0f, 3.2f).translated (530.0f, 490.0f);
            g.setFillType (fill);
            g.fillRect (getLocalBounds());
        }

        g.setColour (pal.ink);
        g.setFont (logoFont());
        g.drawText ("KAHOL", logoArea(), juce::Justification::centredLeft, false);

        // tracks of the segmented controls
        const auto guitarTrack = guitarBtns.getFirst()->getBounds().getUnion (guitarBtns.getLast()->getBounds()).expanded (4).withTrimmedLeft (-gtrLabel);
        if (naming == Naming::none)
        {
            g.setColour (pal.control);
            g.fillRoundedRectangle (guitarTrack.toFloat(), pal.radius);
            g.setColour (pal.ink2);
            g.setFont (uiFont (10.0f, Weight::bold));
            if (gtrLabel > 0) g.drawText ("GTR", guitarTrack.withWidth (gtrLabel + 4), juce::Justification::centred, false);
        }
        if (bankBtns.getFirst()->isVisible())
        {
            g.setColour (pal.control);
            g.fillRoundedRectangle (bankBtns.getFirst()->getBounds().getUnion (bankBtns.getLast()->getBounds()).expanded (3).toFloat(), pal.radius);
        }

        // cabinet
        const auto area = cabArea();
        g.setColour (pal.surface);
        g.fillRoundedRectangle (area.toFloat(), pal.card);
        if (pal.side) { g.setColour (pal.hairline); g.drawRoundedRectangle (area.toFloat().reduced (0.5f), pal.card, 1.0f); }
        auto inner = area.reduced (14, 0);
        const bool external = irName.isNotEmpty();
        const auto top = inner.withTrimmedTop (12).withHeight (24);
        g.setColour (pal.ink);
        g.setFont (displayFont (pal.side ? 22.0f : 16.0f, pal.side));
        g.drawText (external ? juce::String ("IMPULSE RESPONSE") : juce::String (amp.cab), top, juce::Justification::centredLeft, false);
        auto pair = [&] (juce::Rectangle<int> row, const juce::String& label, const juce::String& value)
        {
            const auto big = uiFont (14.0f, Weight::bold);
            const int w = (int) std::ceil (textWidth (big, value));
            g.setColour (pal.ink); g.setFont (big);
            g.drawText (value, row.removeFromRight (w + 1), juce::Justification::centredRight, false);
            g.setColour (pal.ink2); g.setFont (uiFont (12.0f, Weight::semibold));
            g.drawText (label, row.withTrimmedRight (4), label == "Distance" ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
        };
        if (! external) pair (top, "Position", juce::String (cab.getPosition() * 10.0f, 1));
        const juce::Graphics::ScopedSaveState save (g);
        if (external) g.setOpacity (0.45f);
        pair (inner.withTop (distance.getY()).withHeight (distance.getHeight()), "Distance", external ? juce::String ("-") : juce::String (distance.getValue() * 10.0, 1));
    }

    void resized() override
    {
        using namespace grid;
        layoutHeader();
        layoutSlots();
        const auto strip = juce::Rectangle<int> (left, stripRow, width, stripHeight);
        tuner.setBounds (strip);
        match.setBounds (strip);
        guide.setBounds (getLocalBounds());
        ground.setBounds (getLocalBounds());
        flow.setBounds (getLocalBounds());
        tray.setBounds (getLocalBounds());

        constexpr int s = CardRow::spill;
        pedals.setBounds (left - s, pedalsRow - s, width - 46 - CardRow::gap + 2 * s, pedalsHeight + 2 * s);
        effects.setBounds (left - s, effectsRow - s, width + 2 * s, effectsHeight + 2 * s);
        placeAddButton();

        layoutTabs();
        for (auto* f : faces) f->setBounds (left, ampRow + tabsHeight + 8, faceWidth, ampHeight - tabsHeight - 8);

        const auto area = cabArea().reduced (14, 0);
        cab.setBounds (area.getX(), area.getY() + 41, area.getWidth(), 172);
        distance.setBounds (area.getX() + 60, area.getY() + 219, area.getWidth() - 60 - 36, 24);
        loadIr.setBounds (area.getRight() - 76, area.getY() + 252, 76, 34);
        irBox.setBounds (area.getX(), area.getY() + 252, area.getWidth() - 84, 34);
        toast.setCentrePosition (getWidth() / 2, 846);
        routeFlow();
    }

private:
    // The cable goes where the cards stand, in the colour of the amp.
    void routeFlow()
    {
        using namespace grid;
        const auto& amp = ampDef (shown);
        flow.setRoute (pedals.standing(), effects.standing(), { left, ampRow + tabsHeight + 8, faceWidth, ampHeight - tabsHeight - 8 }, cabArea(),
                       juce::Colour (pal.side || amp.darkSide ? amp.light : pal.bg.getBrightness() < 0.5f ? juce::Colour (amp.top).brighter (0.5f).getARGB() : amp.top));
    }

    juce::Font logoFont() const { return displayFont (pal.side ? 44.0f : 33.0f, pal.side, true); }
    juce::Rectangle<int> logoArea() const { return { grid::left, grid::headerRow, (int) std::ceil (textWidth (logoFont(), "KAHOL")), grid::headerHeight }; }
    static juce::Rectangle<int> cabArea() { return { grid::right - grid::cabWidth, grid::ampRow, grid::cabWidth, grid::ampHeight }; }

    void layoutHeader()
    {
        using namespace grid;
        const auto font = uiFont (13.0f, Weight::semibold);
        const int y = headerRow + 6, h = 40;
        auto wide = [&font] (const juce::TextButton& b) { return (int) std::ceil (textWidth (font, b.getButtonText())) + 27; };

        int x = logoArea().getRight() + 8;
        presetBox.setBounds (x, y, 150, h);
        nameEditor.setBounds (presetBox.getBounds());
        x = presetBox.getRight() + 8;
        saveBtn.setBounds (x, y, 59, h);
        x = saveBtn.getRight() + 8;
        cancelBtn.setBounds (x, y, 40, h);
        gtrLabel = 34;
        for (auto* c : guitarBtns) if (c->getName().length() > 1) gtrLabel = 0;
        x += gtrLabel + 4;
        for (auto* c : guitarBtns)
        {
            const int w = juce::jlimit (30, 84, (int) std::ceil (textWidth (font, c->getName())) + 16);
            c->setBounds (x, y + 4, w, h - 8);
            x += w + 1;
        }
        const int leftEnd = x + 3;

        meter.setBounds (right - 82, headerRow + 9, 82, 34);
        x = right - 82 - 8;
        for (auto* b : { &sideBtn, &moreBtn, &tunerBtn }) { const int w = wide (*b); x -= w; b->setBounds (x, y, w, h); x -= 8; }
        const int knob = 101, start = (leftEnd + x + 8) / 2 - (3 * knob) / 2 + 2;
        int k = start;
        for (auto* c : { &inKnob, &gateKnob, &outKnob }) { c->setBounds (k, y, knob, h); k += knob; }
        ground.repaint();   // it draws the tracks under the buttons
    }

    // The slots share the strip by the length of their names.
    void layoutSlots()
    {
        using namespace grid;
        int x = left + 3;
        for (auto* c : bankBtns) { c->setBounds (x, stripRow + 3, 31, stripHeight - 6); x += 31; }
        storeBtn.setBounds (right - 65, stripRow, 65, stripHeight);
        const int from = x + 3 + 6, room = right - 65 - 6 - from - 6 * (slots.size() - 1);
        int total = 0;
        for (auto* s : slots) total += s->idealWidth();
        const float extra = (float) (room - total) / (float) slots.size();
        float at = (float) from;
        for (auto* s : slots)
        {
            const float w = total <= room ? (float) s->idealWidth() + extra : (float) (s->idealWidth() * room) / (float) total;
            s->setBounds (juce::roundToInt (at), stripRow, juce::roundToInt (at + w) - juce::roundToInt (at), stripHeight);
            at += w + 6.0f;
        }
    }

    void placeAddButton()
    {
        const int x = pedals.order().isEmpty() ? grid::left : pedals.getX() + pedals.cardsRight() + CardRow::gap;
        addBtn.setBounds (x, grid::pedalsRow, grid::right - x, grid::pedalsHeight);
    }

    //========================================================================== order of the chain
    void syncChain()
    {
        auto chain = processor.getChain();
        unsigned missing = 0;
        for (int id = 0; id < NumPedals; ++id) if (chain.b[kPedalOn[id]] && (chain.board >> id & 1u) == 0) missing |= 1u << id;
        if (missing != 0) { processor.setChain (chain); chain = processor.getChain(); }   // switched on by a key or by the host: it joins the board

        juce::Array<int> row, fx;
        for (int id : chain.pedals) if ((chain.board >> id & 1u) != 0) row.add (id);
        for (int id : chain.effects) fx.add (id);
        const int before = pedals.order().size();
        pedals.show (row);
        effects.show (fx);
        if (pedals.order().size() != before) { placeAddButton(); tray.setBoard (row); }
    }

    // Takes over the order of the cards that show. A pedal that is not on the board keeps its place in the chain.
    void reorder (bool isPedals, const juce::Array<int>& order)
    {
        auto chain = processor.getChain();
        int next = 0;
        if (isPedals) { for (auto& id : chain.pedals) if ((chain.board >> id & 1u) != 0 && next < order.size()) id = (unsigned char) order[next++]; }
        else for (auto& id : chain.effects) if (next < order.size()) id = (unsigned char) order[next++];
        processor.setChain (chain);
        sync();
    }

    void showPedal (int id, bool on)
    {
        const KeepKeys keys (*this);
        if (! on)
            if (auto* prm = state.getParameter (KaholProcessor::paramId (kBools[kPedalOn[id]].key)))
                if (prm->getValue() > 0.5f) { prm->beginChangeGesture(); prm->setValueNotifyingHost (0.0f); prm->endChangeGesture(); }
        auto chain = processor.getChain();
        chain.board = on ? chain.board | 1u << id : chain.board & ~(1u << id);
        processor.setChain (chain);
        sync();
        if (on) pedals.bringIntoView (id);
    }

    void standardOrder()
    {
        auto chain = processor.getChain();
        const Params standard;
        std::copy (std::begin (standard.pedals), std::end (standard.pedals), std::begin (chain.pedals));
        std::copy (std::begin (standard.effects), std::end (standard.effects), std::begin (chain.effects));
        processor.setChain (chain);
        sync();
    }

    void openTray()
    {
        if (tray.isVisible()) { closeTray(); return; }
        tray.setBoard (pedals.order());
        tray.openAt ({ juce::jlimit (grid::left + 318, grid::right - 56, addBtn.getX() - 10), grid::pedalsRow + 12 });
    }

    void closeTray() { const KeepKeys keys (*this); tray.setVisible (false); }

    // Hiding a component that has keyboard focus drops focus out of the plugin window (in a host the keys then go to the host).
    // This hands it back to the editor if it was inside before.
    struct KeepKeys
    {
        explicit KeepKeys (juce::Component& c) : editor (c.findParentComponentOfClass<juce::AudioProcessorEditor>()), had (editor != nullptr && editor->hasKeyboardFocus (true)) {}
        ~KeepKeys() { if (had && editor->isShowing() && ! editor->hasKeyboardFocus (true)) editor->grabKeyboardFocus(); }
        juce::AudioProcessorEditor* editor;
        bool had;
        JUCE_DECLARE_NON_COPYABLE (KeepKeys)
    };

    void switchSide()
    {
        processor.toggleDarkSide();
        applyTheme();
        sync();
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
        // typed in place of the list of sounds: Enter or OK keeps the name, Esc or x drops it
        const bool guitar = what == Naming::guitar;
        nameEditor.setInputRestrictions (guitar ? 8 : 40);
        nameEditor.setText (guitar ? processor.getGuitarName (processor.getGuitar()) : processor.isUserPreset() ? processor.getPresetName() : juce::String ("My sound"), juce::dontSendNotification);
        presetBox.setVisible (false);
        saveBtn.setButtonText ("OK");
        cancelBtn.setVisible (true);
        cancelBtn.toFront (false);
        for (auto* b : guitarBtns) b->setVisible (false);
        nameEditor.setVisible (true);
        nameEditor.grabKeyboardFocus();
        ground.repaint();
    }

    void endNaming()
    {
        if (naming == Naming::none) return;
        const KeepKeys keys (*this);
        naming = Naming::none;
        nameEditor.setVisible (false);
        cancelBtn.setVisible (false);
        for (auto* b : guitarBtns) b->setVisible (true);
        presetBox.setVisible (true);
        saveBtn.setButtonText ("Save");
        shownName = juce::String ("\n");
        ground.repaint();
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
        const KeepKeys keys (*this);
        const bool tuning = tunerBtn.getToggleState(), matching = matchTicks >= 0, board = ! tuning && ! matching;
        tuner.setVisible (tuning);
        match.setVisible (matching);
        for (auto* slot : slots) slot->setVisible (board);
        for (auto* b : bankBtns) b->setVisible (board);
        storeBtn.setVisible (board);
        ground.repaint();
    }

    // A short message over the effects, gone after a few seconds. The board and the keys stay as they are.
    void notice (const juce::String& text)
    {
        toast.show (text, pal);
        toast.setCentrePosition (getWidth() / 2, 846);
        toast.toFront (false);
        noticeTicks = ticksPerSecond * 5;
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

    // The things that are rarely needed.
    void showMore()
    {
        const auto guitarName = processor.getGuitarName (processor.getGuitar());
        juce::PopupMenu menu;
        const auto standard = Params(), now = processor.getChain();
        const bool moved = ! std::equal (std::begin (now.pedals), std::end (now.pedals), std::begin (standard.pedals))
                        || ! std::equal (std::begin (now.effects), std::end (now.effects), std::begin (standard.effects));
        menu.addItem (3, "Guide");
        menu.addSeparator();
        menu.addItem (4, "Put the pedals and effects back in the standard order", moved);
        menu.addItem (5, processor.isUserPreset() ? "Delete \"" + processor.getPresetName() + "\"" : juce::String ("Delete this sound"), processor.isUserPreset());
        menu.addSeparator();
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
        menu.addSeparator();
        menu.addItem (14, "Moving graphics (off saves CPU)", true, motion);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreBtn),
                            [safe = juce::Component::SafePointer<Content> (this)] (int result)
        {
            if (safe == nullptr || result == 0) return;
            if (result == 1) safe->beginMatch();
            else if (result == 2) safe->renameGuitar();
            else if (result == 3) safe->showGuide (true);
            else if (result == 4) safe->standardOrder();
            else if (result == 5) safe->deleteCurrent();
            else if (result == 14) { safe->motion = ! safe->motion; KaholProcessor::setMotion (safe->motion); }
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
        KnobStyle knob;
        knob.side = pal.side; knob.ink = pal.ink; knob.ink2 = pal.ink2;
        knob.body = pal.side ? juce::Colour (0xff1d1c20) : dark ? juce::Colour (0xffeceef2) : juce::Colours::white;
        knob.pointer = juce::Colour (0xff1d1d1f); knob.arc = pal.accent;
        knob.track = pal.side ? juce::Colour (0xff3b383f) : dark ? juce::Colour (0xff363941) : juce::Colour (0xffcdd2db);
        headKnob = knob;
        lightHeader();
        pedals.restyle(); effects.restyle();
        for (auto* f : faces) f->restyle();
        irBox.setColour (juce::ComboBox::backgroundColourId, pal.control);   // it sits on the white of the cabinet
        sideBtn.setButtonText (pal.side ? "Light Side" : "Dark Side");
        sideBtn.setColour (juce::TextButton::buttonColourId, pal.ink);
        sideBtn.setColour (juce::TextButton::textColourOffId, pal.bg);
        layoutHeader();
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
        ground.repaint();
    }

    // What the amp in use lights up: the knobs and meters of the header on the Dark Side, the distance of the microphone.
    void lightHeader()
    {
        const auto& amp = ampDef (shown);
        auto knob = headKnob;
        if (pal.side) knob.arc = knob.pointer = juce::Colour (amp.light);
        for (auto* k : { &inKnob, &gateKnob, &outKnob }) k->setStyle (knob);
        meter.light = juce::Colour (amp.light);
        distance.colour = pal.side || amp.darkSide ? juce::Colour (amp.light) : juce::Colour (amp.top);
        distance.repaint();
        routeFlow();
    }

    // Shows the front of one amp. Changing amp fades the new one in instead of cutting to it.
    void showAmp (int ampNumber)
    {
        int next = 0;
        for (int i = 0; i < numAmpTabs; ++i)
            if (ampDef (i).amp == ampNumber) next = i;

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
        lightHeader();
        layoutTabs();
        ground.repaint();
    }

    // The amp list follows the look: Dark Side shows its own five (DARK STACK, RAZOR, IRON, VELVET, BLEND), the other looks the original five.
    // An amp from the other list that a loaded sound brings along gets a tab at the end, so the amp in use always has one.
    void layoutTabs()
    {
        juce::Array<int> order;
        for (int i = 0; i < numAmpTabs; ++i) if (ampDef (i).darkSide == pal.side) order.add (i);
        if (! order.contains (shown)) order.add (shown);

        const float w = (float) (grid::faceWidth - 6 * (order.size() - 1)) / (float) order.size();
        for (int i = 0; i < numAmpTabs; ++i) tabs[i]->setVisible (order.contains (i));
        for (int k = 0; k < order.size(); ++k)
        {
            const int x = juce::roundToInt ((float) k * (w + 6.0f));
            tabs[order[k]]->setBounds (grid::left + x, grid::ampRow, juce::roundToInt ((float) k * (w + 6.0f) + w) - x, grid::tabsHeight);
        }
    }

    void chooseIr()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a cabinet impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<Content> (this)] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe != nullptr && file.existsAsFile()) { safe->processor.loadCabIR (file); safe->sync(); }
        });
    }

    struct Ground final : juce::Component
    {
        explicit Ground (Content& c) : content (c) { setOpaque (true); setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { content.paintGround (g); }
        Content& content;
    };

    // a message in a pill
    struct Toast final : juce::Component
    {
        Toast() { setInterceptsMouseClicks (false, false); }
        void show (const juce::String& words, const Palette& p)
        {
            text = words; ground = p.ink; ink = p.bg; radius = p.side ? 3.0f : 19.0f;
            setSize ((int) textWidth (uiFont (14.0f, Weight::semibold), text) + 44, 38);
            setVisible (true);
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (ground);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), radius);
            g.setColour (ink);
            g.setFont (uiFont (14.0f, Weight::semibold));
            g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
        }
        juce::String text;
        juce::Colour ground, ink;
        float radius = 19.0f;
    };

    Ground ground { *this };
    int gtrLabel = 34;   // room for the word GTR, which steps aside for a name

    KaholProcessor& processor;
    APVTS& state;
    Look& look;
    Palette pal = lightPalette();   // declared before every control that draws with it
    KnobStyle headKnob;
    juce::OwnedArray<AmpTab> tabs;
    juce::OwnedArray<Segment> guitarBtns, bankBtns;
    juce::OwnedArray<AmpPanel> faces;
    juce::OwnedArray<SlotButton> slots;
    Knob inKnob, gateKnob, outKnob;
    Meter meter;
    TunerStrip tuner;
    MatchStrip match;
    GuidePanel guide;
    CardRow pedals, effects;
    AddButton addBtn;
    SignalFlow flow;
    Tray tray;
    CabView cab;
    Fader distance;
    std::unique_ptr<APVTS::SliderAttachment> distanceAttachment;
    Toast toast;
    juce::ComboBox presetBox, irBox;
    juce::TextEditor nameEditor;
    juce::TextButton saveBtn { "Save" }, cancelBtn { juce::String::fromUTF8 ("\xc3\x97") }, storeBtn, tunerBtn, moreBtn, sideBtn { "Dark Side" }, loadIr;
    juce::StringArray irNames;
    juce::String irName, shownName;
    juce::StringArray userNames;
    juce::Array<int> userSets;   // the side each of userNames belongs to
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ParameterAttachment ampAttachment;
    static constexpr int matchListen = ticksPerSecond * 5, matchHold = ticksPerSecond * 3;
    int shown = 0, themeMode = -1, tunerTick = 0, matchTicks = -1, noticeTicks = 0;
    float playing = 0.22f, awake = 3.0f, heard = 0.0f, hum = 0.0f, drawingTime = 0.0f;   // awake: seconds until the drawings rest; heard: until the light in the cable goes out
    int drawingTick = 0;
    double lastTick = juce::Time::getMillisecondCounterHiRes();
    bool shownUser = false, motion = KaholProcessor::getMotion();   // motion: off, nothing moves by itself, and the drawings still follow the knobs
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
    setResizeLimits (900, 675, 1800, 1350);
    float scale = 1.0f;   // on a small screen the window opens smaller, so all of it shows
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        scale = juce::jlimit (0.75f, 1.0f, juce::jmin (0.88f * (float) display->userArea.getHeight() / (float) baseHeight, 0.96f * (float) display->userArea.getWidth() / (float) baseWidth));
    setSize (juce::roundToInt ((float) baseWidth * scale), juce::roundToInt ((float) baseHeight * scale));
    startTimerHz (ticksPerSecond);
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
    if (content == nullptr) return;
    const auto* peer = getPeer();
    if (peer != nullptr && peer->isMinimised()) return;   // nobody is looking
    content->sync();
}
