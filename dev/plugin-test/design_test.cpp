// Development check: the order of the chain and the board travel with every sound, and pictures of the editor.
//   cmake -S . -B build -DKAHOL_JUCE_DIR=<JUCE> -DKAHOL_COPY_AFTER_BUILD=OFF -DKAHOL_BUILD_DESIGN_TEST=ON
//   cmake --build build --target KaholDesignTest
//   HOME=<an empty folder> KaholDesignTest <folder for the pictures>
// It writes sounds into the user's KAHOL folder, so it only runs when that folder is not there yet.
#include "EditorPanels.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

using namespace kahol;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++failures;
}

static void setParam (KaholProcessor& p, const char* key, float value)
{
    if (auto* prm = p.apvts.getParameter (KaholProcessor::paramId (key))) prm->setValueNotifyingHost (value);
}

static bool sameChain (const Params& a, const Params& b)
{
    return std::equal (std::begin (a.pedals), std::end (a.pedals), std::begin (b.pedals))
        && std::equal (std::begin (a.effects), std::end (a.effects), std::begin (b.effects)) && a.board == b.board;
}

// An order that is not the standard one, with a board of its own.
static Params shuffled (KaholProcessor& p)
{
    auto c = p.getChain();
    std::reverse (std::begin (c.pedals), std::end (c.pedals));
    std::rotate (std::begin (c.effects), std::begin (c.effects) + FxRoom, std::end (c.effects));   // ROOM first
    c.board = 1u << PedalCry | 1u << PedalDuo | 1u << PedalVibe;
    for (int i = 0; i < NumPedals; ++i) if (c.b[kPedalOn[i]]) c.board |= 1u << i;
    return c;
}

static std::vector<float> render (KaholProcessor& p, int blocks)
{
    p.setPlayConfigDetails (2, 2, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    juce::Thread::sleep (400);   // the reverb loads on its own thread
    std::vector<float> out;
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < 256; ++i)
        {
            const double t = (b * 256 + i) / 48000.0, beat = std::fmod (t, 0.5);
            const float v = (float) (0.3 * std::exp (-5.0 * beat) * (std::sin (691.0 * t) + 0.5 * std::sin (1382.0 * t) + 0.3 * std::sin (2073.0 * t)));
            buffer.setSample (0, i, v); buffer.setSample (1, i, v);
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < 256; ++i) { out.push_back (buffer.getSample (0, i)); out.push_back (buffer.getSample (1, i)); }
    }
    return out;
}

static double difference (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0.0, s = 1.0e-12;
    for (size_t i = 0; i < a.size(); ++i) { d += (double) (a[i] - b[i]) * (a[i] - b[i]); s += (double) a[i] * a[i]; }
    return std::sqrt (d / s);
}

// Every component of one kind inside an editor.
template <typename T> static juce::Array<T*> all (juce::Component& c)
{
    juce::Array<T*> found;
    if (auto* t = dynamic_cast<T*> (&c)) found.add (t);
    for (auto* child : c.getChildren()) found.addArray (all<T> (*child));
    return found;
}

static kahol_ui::Card* card (juce::Component& c, const char* name)
{
    for (auto* found : all<kahol_ui::Card> (c)) if (juce::String (name) == found->def.name) return found;
    return nullptr;
}

// A mouse on a component: 0 presses in its middle (the name row of a card), 1 moves by (dx, dy), 2 lets go.
static void mouse (juce::Component& c, int what, int dx, int dy)
{
    static juce::Point<float> at, down;   // on the screen of the parent, since a held card moves under the mouse
    auto* parent = c.getParentComponent();
    if (what == 0) down = at = c.getPosition().toFloat() + (dynamic_cast<kahol_ui::Card*> (&c) != nullptr ? juce::Point<float> (40.0f, 24.0f) : c.getLocalBounds().toFloat().getCentre());
    at += { (float) dx, (float) dy };
    const auto local = c.getLocalPoint (parent, at), start = c.getLocalPoint (parent, down);
    const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), local, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                              &c, &c, juce::Time::getCurrentTime(), start, juce::Time::getCurrentTime(), 1, what > 0);
    if (what == 0) c.mouseDown (e); else if (what == 1) c.mouseDrag (e); else c.mouseUp (e);
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File pictures = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "pictures");
    pictures.createDirectory();
    const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                         #if JUCE_MAC
                          .getChildFile ("Application Support")
                         #endif
                          .getChildFile ("KAHOL");
    if (data.exists()) { std::printf ("%s is there already: run this with HOME set to an empty folder\n", data.getFullPathName().toRawUTF8()); return 2; }

    {
        KaholProcessor p;
        const Params standard;
        check (sameChain (p.getChain(), standard), "a new instance has the standard order");

        // a sound of the user's own
        p.applyPreset (0);
        const auto wanted = shuffled (p);
        p.setChain (wanted);
        const juce::String hebrew = juce::String::fromUTF8 ("\xd7\xa1\xd7\x95\xd7\x9c\xd7\x95 \xd7\x97\xd7\x9d");
        check (p.saveUserPreset (hebrew), "saves a sound");
        p.applyPreset (1);
        const auto factory = p.getChain();
        check (std::equal (std::begin (standard.pedals), std::end (standard.pedals), std::begin (factory.pedals)), "a factory sound brings the standard order back");
        check (! sameChain (p.getChain(), wanted), "and not the one before it");
        p.loadUserPreset (hebrew);
        check (sameChain (p.getChain(), wanted), "loading the sound brings its order and board back");

        // a button of the board
        p.storeSlot (7);
        p.loadSlot (0);
        check (! sameChain (p.getChain(), wanted), "another slot has its own order");
        p.loadSlot (7);
        check (sameChain (p.getChain(), wanted), "a stored slot keeps the order");
        {
            KaholProcessor other;
            other.reloadBoard();
            other.loadSlot (7);
            check (sameChain (other.getChain(), wanted), "and another instance reads it from the disk");
        }

        // a session of the host
        juce::MemoryBlock session;
        p.getStateInformation (session);
        {
            KaholProcessor other;
            other.setStateInformation (session.getData(), (int) session.getSize());
            check (sameChain (other.getChain(), wanted), "a session keeps the order");
        }

        // the two sides
        p.toggleDarkSide();
        check (! sameChain (p.getChain(), wanted), "Dark Side has its own sound and order");
        p.toggleDarkSide();
        check (sameChain (p.getChain(), wanted), "coming back brings the order back");

        // sharing
        const auto file = data.getChildFile ("shared.kahol");
        check (p.exportUserPresets (file), "exports");
        p.deleteUserPreset (hebrew);
        check (p.importUserPresets (file) == 1, "imports");
        p.applyPreset (1);
        p.loadUserPreset (hebrew);
        check (sameChain (p.getChain(), wanted), "a shared sound keeps the order");

        // a file from before the order existed, and one with a block this version does not know
        auto text = file.loadFileAsString();
        for (const char* name : { "pedalOrder", "effectOrder", "pedalBoard" })
        {
            const int at = text.indexOf (juce::String (" ") + name + "=\"");
            check (at >= 0, name);
            const int end = text.indexOf (text.indexOf (at, "\"") + 1, "\"");
            text = text.substring (0, at) + text.substring (end + 1);
        }
        p.deleteUserPreset (hebrew);
        file.replaceWithText (text);
        p.importUserPresets (file);
        p.loadUserPreset (hebrew);
        const auto old = p.getChain();
        check (std::equal (std::begin (old.pedals), std::end (old.pedals), std::begin (standard.pedals)) && std::equal (std::begin (old.effects), std::end (old.effects), std::begin (standard.effects)),
               "an older file gets the standard order");

        // SHIMMER used to be a switch of ROOM: a sound and a session from then get the pedal
        {
            const auto was = [] (juce::String t)
            {
                for (const char* name : { "shimmer_on", "shimmer_mix", "shimmer_tone" })
                {
                    const int at = t.indexOf (juce::String (" ") + name + "=\"");
                    t = t.substring (0, at) + t.substring (t.indexOf (t.indexOf (at, "\"") + 1, "\"") + 1);
                }
                return t.replace ("room_on=\"0\"", "room_on=\"1\"").replace ("<KAHOLSOUND ", "<KAHOLSOUND room_shimmer=\"1\" room_shimtone=\"0.8\" ");
            };
            p.deleteUserPreset (hebrew);
            file.replaceWithText (was (text));
            p.importUserPresets (file);
            p.loadUserPreset (hebrew);
            const auto n = p.getChain();
            check (n.b[shimOn] && std::abs (n.f[shimTone] - 0.8f) < 0.001f && std::abs (n.f[shimMix] - n.f[roomMix]) < 0.001f, "an older sound with ROOM's shimmer gets the SHIMMER pedal");

            setParam (p, "shimmer.voice", 1.0f);
            juce::MemoryBlock now, then;
            p.getStateInformation (now);
            {
                KaholProcessor other;
                other.setStateInformation (now.getData(), (int) now.getSize());
                check (bloomOf (other.getChain().f[shimVoice]) == BloomDark && other.getChain().b[shimOn], "a session keeps the character of SHIMMER");
            }
            auto xml = juce::AudioProcessor::getXmlFromBinary (now.getData(), (int) now.getSize());
            for (const char* id : { "shimmer_on", "shimmer_mix", "shimmer_tone", "shimmer_bloom", "shimmer_voice" })
                if (auto* e = xml->getChildByAttribute ("id", id)) xml->removeChildElement (e, true);
            auto* e = xml->createNewChildElement ("PARAM"); e->setAttribute ("id", "room_shimmer"); e->setAttribute ("value", 1.0);
            juce::AudioProcessor::copyXmlToBinary (*xml, then);
            {
                KaholProcessor other;
                other.setStateInformation (then.getData(), (int) then.getSize());
                check (other.getChain().b[shimOn], "an older session with ROOM's shimmer gets the SHIMMER pedal");
            }
            setParam (p, "shimmer.on", 0.0f);
        }

        // a pedal that is on always shows
        auto c = p.getChain();
        c.board = 0;
        setParam (p, "cry.on", 1.0f);
        p.setChain (c);
        check ((p.getChain().board >> PedalCry & 1u) != 0, "a pedal that is on is on the board");
        setParam (p, "cry.on", 0.0f);
        p.setChain (standard);
    }

    {
        // the order is heard, ROOM included, and nothing blows up
        KaholProcessor p;
        p.applyPreset (0);
        for (const char* on : { "cry.on", "duo.on", "echo.on", "room.on", "trem.on" }) setParam (p, on, 1.0f);
        setParam (p, "duo.gain", 0.8f); setParam (p, "cry.pos", 0.4f); setParam (p, "room.mix", 0.6f); setParam (p, "trem.depth", 0.9f);
        const auto a = render (p, 400), again = render (p, 400);
        auto c = p.getChain();
        std::reverse (std::begin (c.pedals), std::end (c.pedals));
        p.setChain (c);
        const auto b = render (p, 400);
        c = p.getChain();
        std::rotate (std::begin (c.effects), std::begin (c.effects) + FxRoom, std::end (c.effects));
        p.setChain (c);
        const auto d = render (p, 400);
        const double same = difference (a, again), pedals = difference (a, b), room = difference (b, d);
        std::printf ("      twice the same %.4f   pedals turned round %.4f   ROOM first %.4f\n", same, pedals, room);
        check (pedals > 0.05 && pedals > 4.0 * same, "the order of the pedals is heard");
        check (room > 0.05 && room > 2.0 * same, "the order of the effects is heard");
        bool finite = true;
        for (float v : d) finite = finite && std::isfinite (v) && std::abs (v) < 8.0f;
        check (finite, "the output stays finite");
    }

    // pictures
    auto picture = [&] (KaholProcessor& p, const juce::String& name, std::function<void (KaholEditor&)> before = {})
    {
        KaholEditor editor (p);
        editor.setSize (KaholEditor::baseWidth, KaholEditor::baseHeight);
        editor.addToDesktop (0);
        editor.setVisible (true);
        if (before) before (editor);
        p.inMeter = 0.5f; p.outMeter = 0.4f;
        pump (400);
        p.inMeter = 0.5f; p.outMeter = 0.4f;
        pump (60);
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
        const auto file = pictures.getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    };
    {
        KaholProcessor p;
        p.setLook (1);
        p.applyPreset (0);
        auto c = p.getChain();
        c.board = 1u << PedalLift | 1u << PedalAmber | 1u << PedalDuo | 1u << PedalVibe | 1u << PedalSlap;
        for (const char* on : { "amber.on", "vibe.on", "slap.on", "comp.on", "spring.on" }) setParam (p, on, 1.0f);
        p.setChain (c);
        picture (p, "normal");
        picture (p, "tray", [] (KaholEditor& e)
        {
            for (auto* b : all<juce::Button> (e)) if (b->getName() == "Choose pedals") b->onClick();
        });
        // the drawings move for a note, not for hum, and not at all with moving graphics off. A knob always redraws its card.
        setParam (p, "shimmer.on", 1.0f);
        for (const bool motion : { true, false })
        for (const char* name : { "VIBE", "SHIMMER" })
        {
            const juce::String who = juce::String (name) + ": ";
            const bool shimmer = juce::String (name) == "SHIMMER";
            KaholProcessor::setMotion (motion);
            KaholEditor e (p);
            e.addToDesktop (0); e.setVisible (true);
            auto run = [&] (float level, int times) { for (int i = 0; i < times; ++i) { p.inMeter = level; pump (30); } };
            auto drawing = [&e, name] { return card (e, name)->drawing().path.toString(); };
            run (0.0f, 120);
            auto before = drawing();
            run (0.006f, 60);
            check (drawing() == before, (who + "hum leaves the drawing at rest").toRawUTF8());
            run (0.3f, 20);
            check ((drawing() != before) == motion, (who + (motion ? "a note sets the drawing going" : "moving graphics off: a note moves nothing")).toRawUTF8());
            run (0.0f, 120);
            before = drawing();
            pump (400);
            check (drawing() == before, (who + "the drawing comes to rest again").toRawUTF8());
            setParam (p, shimmer ? "shimmer.voice" : "vibe.int", 0.9f);
            run (0.0f, 10);
            check (drawing() != before, (who + (shimmer ? "another character redraws its card" : "a knob redraws its card")).toRawUTF8());
            setParam (p, "vibe.int", 0.6f); setParam (p, "shimmer.voice", 0.0f);
        }
        setParam (p, "shimmer.on", 0.0f);
        check (! KaholProcessor::getMotion(), "the choice is kept");
        KaholProcessor::setMotion (true);
        // what stands still is kept as pictures: after any change, the window must look the same as when everything is drawn afresh
        {
            KaholEditor e (p);
            e.setSize (1130, 848);
            e.addToDesktop (0); e.setVisible (true);
            auto press = [&e] (const juce::String& text) { for (auto* b : all<juce::TextButton> (e)) if (b->getButtonText() == text) { b->setToggleState (! b->getToggleState(), juce::dontSendNotification); b->onClick(); return; } };
            auto fresh = [&] (const char* after)
            {
                p.inMeter = 0.0f; p.outMeter = 0.0f;
                pump (4500);
                const auto kept = e.createComponentSnapshot (e.getLocalBounds(), true, 2.0f);
                e.sendLookAndFeelChange();
                const auto drawn = e.createComponentSnapshot (e.getLocalBounds(), true, 2.0f);
                int off = 0;
                juce::Rectangle<int> where;
                for (int y = 0; y < kept.getHeight(); ++y) for (int x = 0; x < kept.getWidth(); ++x) if (kept.getPixelAt (x, y) != drawn.getPixelAt (x, y)) { ++off; where = where.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : where.getUnion ({ x, y, 1, 1 }); }
                check (off == 0, (juce::String ("nothing out of date after ") + after + (off > 0 ? ": " + juce::String (off) + " pixels in " + (where / 2).toString() : juce::String())).toRawUTF8());
            };
            fresh ("opening");
            p.setAmp (2);                     fresh ("another amp");
            p.applyPreset (4);                fresh ("another sound");
            p.setBank (1);                    fresh ("the other bank");
            p.setGuitar (1);                  fresh ("another guitar");
            setParam (p, "cab.dist", 0.9f); setParam (p, "vibe.int", 0.9f); setParam (p, "duo.on", 1.0f);   fresh ("knobs and switches");
            setParam (p, "shimmer.on", 1.0f); setParam (p, "shimmer.voice", 0.5f);   fresh ("another character of SHIMMER");
            setParam (p, "shimmer.on", 0.0f); setParam (p, "shimmer.voice", 0.0f);   fresh ("SHIMMER switched off");
            press ("Tuner");                  fresh ("the tuner");
            press ("Tuner");                  fresh ("the tuner closing");
            press ("Save");                   fresh ("naming a sound");
            press (juce::String::fromUTF8 ("\xc3\x97"));   fresh ("the name field closing");
            p.setLook (3);                    fresh ("Dark Side");
            p.setLook (1);                    fresh ("the normal look");
            e.setSize (1000, 750);            fresh ("another size");
            p.setGuitar (0); p.setBank (0); p.applyPreset (0); p.setChain (c);
            for (const char* on : { "amber.on", "vibe.on", "slap.on", "comp.on", "spring.on" }) setParam (p, on, 1.0f);
        }
        // drag DUO to the front, and stop halfway for a picture
        picture (p, "drag", [&p] (KaholEditor& e)
        {
            pump (100);
            auto* duo = card (e, "DUO");
            mouse (*duo, 0, 0, 0);
            for (int i = 1; i <= 10; ++i) { mouse (*duo, 1, -33, 0); pump (20); }
            check (p.getChain().pedals[0] == PedalOcta, "nothing changes while the card is held");
        });
        {
            KaholEditor e (p);
            e.setSize (KaholEditor::baseWidth, KaholEditor::baseHeight);
            pump (100);
            auto* duo = card (e, "DUO");
            mouse (*duo, 0, 0, 0);
            for (int i = 1; i <= 10; ++i) mouse (*duo, 1, -60, 0);
            mouse (*duo, 2, 0, 0);
            const auto now = p.getChain();
            check (now.pedals[PedalLift] == PedalDuo && now.pedals[PedalAmber] == PedalLift && now.pedals[PedalDuo] == PedalAmber,
                   "dragging DUO to the front puts it before LIFT and AMBER");
            check (now.pedals[0] == PedalOcta && now.pedals[PedalSweep] == PedalSweep, "pedals that are not on the board stay where they were");
            auto* room = card (e, "ROOM");
            mouse (*room, 0, 0, 0);
            for (int i = 1; i <= 10; ++i) mouse (*room, 1, -120, 0);
            mouse (*room, 2, 0, 0);
            check (p.getChain().effects[0] == FxRoom, "dragging ROOM to the front puts it first");
            auto* cab = all<kahol_ui::CabView> (e).getFirst();
            mouse (*cab, 0, 0, 0); mouse (*cab, 1, 200, 0); mouse (*cab, 2, 0, 0);
            check (cab->getPosition() > 0.99f, "dragging the microphone out moves it to the edge");
            const int before = all<kahol_ui::Card> (e).size();
            for (auto* b : all<juce::Button> (e)) if (b->getName() == "AMBER" && dynamic_cast<kahol_ui::Card*> (b->getParentComponent()) == nullptr) b->onClick();
            check (before > 0 && (p.getChain().board >> PedalAmber & 1u) == 0 && ! p.getChain().b[amberOn], "taking a pedal off the board switches it off");
            setParam (p, "amber.on", 1.0f);
            pump (100);
            check (card (e, "AMBER")->isVisible(), "switching it on from the host brings it back");
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 5; ++i) e.createComponentSnapshot (e.getLocalBounds(), true, 2.0f);
            std::printf ("      drawing the whole window at double size takes %.0f ms\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 5.0);
            setParam (p, kFloats[cabPos].key, kFloats[cabPos].def);
            p.setChain (Params());
        }
        for (int i = 0; i < NumPedals; ++i) setParam (p, kBools[kPedalOn[i]].key, 1.0f);
        for (int i = 0; i < NumEffects; ++i) setParam (p, kBools[kEffectOn[i]].key, 1.0f);
        picture (p, "all-on");
        {
            KaholEditor e (p);
            e.setSize (KaholEditor::baseWidth, KaholEditor::baseHeight);
            pump (100);
            auto* pick = all<kahol_ui::Choice> (e).getFirst();
            const int before = bloomOf (p.getChain().f[shimVoice]);
            mouse (*pick, 0, 0, 0);   // the middle one
            check (before == BloomStrings && bloomOf (p.getChain().f[shimVoice]) == BloomAiry, "a click chooses the character of SHIMMER");
        }
        for (int i = 0; i < NumBlooms; ++i)
        {
            setParam (p, "shimmer.voice", (float) i / (float) (NumBlooms - 1));
            picture (p, juce::String ("shimmer-") + kBloomNames[i], [] (KaholEditor& e) { card (e, "SHIMMER")->findParentComponentOfClass<kahol_ui::CardRow>()->bringIntoView (FxRoom); });
        }
        // the furry side of FUZZ: silicon and starved
        setParam (p, "fuzz.si", 1.0f); setParam (p, "fuzz.bias", 0.2f); setParam (p, "sweep.voice", 0.8f);
        picture (p, "fuzz");
        for (int a = 1; a < 5; ++a) { p.setAmp (a); picture (p, "amp-" + juce::String (a)); }
        p.setLook (2);
        picture (p, "dark");
        p.setLook (3);
        picture (p, "darkside");
        setParam (p, "lift.on", 1.0f); setParam (p, "duo.on", 1.0f); setParam (p, "echo.on", 1.0f); setParam (p, "room.on", 1.0f);
        p.setAmp (Iron);
        picture (p, "darkside-iron");
        for (int i = 0; i < NumPedals; ++i) setParam (p, kBools[kPedalOn[i]].key, 1.0f);
        for (int i = 0; i < NumEffects; ++i) setParam (p, kBools[kEffectOn[i]].key, 1.0f);
        p.setAmp (Blend);
        picture (p, "darkside-all-on");
        p.loadBuiltInIR (KaholProcessor::builtInIrNames()[0]);
        picture (p, "guide", [] (KaholEditor& e) { e.showGuide(); });
        p.setLook (1);
        p.loadBuiltInIR (KaholProcessor::builtInIrNames()[0]);
        p.setGuitarName (0, "Old Red");
        picture (p, "ir");
        p.loadUserPreset (p.getUserPresetNames()[0]);
        picture (p, "naming", [] (KaholEditor& e) { e.renameGuitar(); });
        picture (p, "match", [] (KaholEditor& e) { e.matchInputLevel(); });
    }

    std::printf (failures == 0 ? "ALL OK\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
