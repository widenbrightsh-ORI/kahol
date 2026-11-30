// Development self-test: renders audio through the real plug-in processor and saves a picture of the editor.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>

static std::vector<float> loadF32 (const juce::File& f)
{
    juce::MemoryBlock mb; f.loadFileAsData (mb);
    std::vector<float> v (mb.getSize() / 4); std::memcpy (v.data(), mb.getData(), v.size() * 4); return v;
}

static void setParam (KaholProcessor& p, const juce::String& id, float v)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (v); else std::printf ("  missing parameter %s\n", id.toRawUTF8());
}

static void resetToEngineDefaults (KaholProcessor& p)
{
    for (int i = 0; i < kahol::NF; ++i) setParam (p, KaholProcessor::paramId (kahol::kFloats[i].key), kahol::kFloats[i].def);
    for (int i = 0; i < kahol::NB; ++i) setParam (p, KaholProcessor::paramId (kahol::kBools[i].key), kahol::kBools[i].def ? 1.0f : 0.0f);
    setParam (p, "amp_sel", 0.0f);
}

static void render (KaholProcessor& p, const std::vector<float>& demo, int n, int block, std::vector<float>& L, std::vector<float>& R, int inChannels = 2)
{
    p.setPlayConfigDetails (inChannels, 2, 48000.0, block);
    p.prepareToPlay (48000.0, block);
    juce::Thread::sleep (350);   // let the reverb impulse response load
    L.assign ((size_t) n, 0.0f); R.assign ((size_t) n, 0.0f);
    juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block)
    {
        const int m = juce::jmin (block, n - pos);
        buf.setSize (2, m, false, false, true);
        for (int i = 0; i < m; ++i) { const float v = demo[(size_t) (pos + i) % demo.size()]; buf.setSample (0, i, v); buf.setSample (1, i, inChannels == 2 ? v : 0.0f); }
        p.processBlock (buf, midi);
        std::memcpy (L.data() + pos, buf.getReadPointer (0), (size_t) m * 4); std::memcpy (R.data() + pos, buf.getReadPointer (1), (size_t) m * 4);
    }
}

static double rmsDb (const std::vector<float>& v) { double s = 0; for (float x : v) s += (double) x * x; return 10.0 * std::log10 (s / (double) v.size() + 1e-30); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File ref (argc > 1 ? argv[1] : "ref"), outDir (argc > 2 ? argv[2] : ".");
    const auto demo = loadF32 (ref.getChildFile ("demo.f32"));
    int failures = 0;

    {
        KaholProcessor proc;
        std::printf ("parameters: %d   latency: %d samples\n", proc.getParameters().size(), proc.getLatencySamples());
        juce::StringArray lines; ref.getChildFile ("cases.txt").readLines (lines);
        for (auto& line : lines)
        {
            auto tok = juce::StringArray::fromTokens (line, " ", "");
            if (tok.size() < 1 || tok[0].isEmpty()) continue;
            resetToEngineDefaults (proc);
            for (int i = 1; i < tok.size(); ++i)
            {
                const auto k = tok[i].upToFirstOccurrenceOf ("=", false, false), v = tok[i].fromFirstOccurrenceOf ("=", false, false);
                if (k == "amp.sel") setParam (proc, "amp_sel", (float) juce::StringArray (kahol::kAmpKeys, kahol::NumAmps).indexOf (v) / (float) (kahol::NumAmps - 1));
                else setParam (proc, KaholProcessor::paramId (k.toRawUTF8()), v.getFloatValue());
            }
            const auto rl = loadF32 (ref.getChildFile (tok[0] + "_L.f32"));
            std::vector<float> L, R;
            render (proc, demo, (int) rl.size(), tok[0] == "trio" ? 441 : 256, L, R);
            bool finite = true; for (float x : L) if (! std::isfinite (x)) finite = false;
            // best alignment within a few samples (the oversampling filters add a small group delay)
            double best = -1; int bestLag = 0;
            for (int lag = 0; lag <= 8; ++lag) { double c = 0, a = 0, b = 0; for (size_t i = 4800; i + 16 < rl.size(); ++i) { c += (double) rl[i] * L[i + (size_t) lag]; a += (double) rl[i] * rl[i]; b += (double) L[i + (size_t) lag] * L[i + (size_t) lag]; } const double r = c / std::sqrt (a * b + 1e-30); if (r > best) { best = r; bestLag = lag; } }
            const double dl = rmsDb (L) - rmsDb (rl);
            const bool heavy = line.contains ("stack.lead=1") || line.contains ("duo.on=1");
            const bool ok = finite && std::fabs (dl) < 0.6 && best > (heavy ? 0.80 : 0.97);
            if (! ok) ++failures;
            std::printf ("%-11s level %+5.2f dB vs browser   similarity %.4f (lag %d)   %s\n", tok[0].toRawUTF8(), dl, best, bestLag, ok ? "ok" : "CHECK");
        }

        // ROOM: wet level relative to dry, plate and hall
        for (int hall = 0; hall < 2; ++hall)
        {
            resetToEngineDefaults (proc); setParam (proc, "spring_on", 0.0f);
            std::vector<float> dryL, dryR, wetL, wetR;
            render (proc, demo, 48000 * 7, 256, dryL, dryR);
            setParam (proc, "room_on", 1.0f); setParam (proc, "room_mix", 0.25f); setParam (proc, "room_hall", (float) hall);
            proc.refreshRoomIR (true);
            render (proc, demo, 48000 * 7, 256, wetL, wetR);
            std::vector<float> d (wetL.size()), lr (wetL.size()); for (size_t i = 0; i < d.size(); ++i) { d[i] = wetL[i] - dryL[i]; lr[i] = wetL[i] - wetR[i]; }
            const double rel = rmsDb (d) - rmsDb (dryL);
            const bool ok = rel > -17.0 && rel < -11.5 && rmsDb (lr) > -80.0;
            if (! ok) ++failures;
            std::printf ("room %-5s  wet %.1f dB below dry (browser: -14.3)   stereo difference %.1f dBFS   %s\n", hall ? "hall" : "plate", -rel, rmsDb (lr), ok ? "ok" : "CHECK");
        }

        // mono input bus, stereo output; state save and restore
        {
            resetToEngineDefaults (proc);
            std::vector<float> L, R; render (proc, demo, 48000 * 3, 128, L, R, 1);
            std::printf ("mono in     level %.1f dBFS\n", rmsDb (L));
            proc.applyPreset (6);
            juce::MemoryBlock mb; proc.getStateInformation (mb);
            KaholProcessor other; other.setStateInformation (mb.getData(), (int) mb.getSize());
            bool same = other.getPresetIndex() == 6;
            for (auto* prm : proc.getParameters()) if (std::fabs (prm->getValue() - other.getParameters()[prm->getParameterIndex()]->getValue()) > 1e-6f) same = false;
            if (! same) ++failures;
            std::printf ("state round trip: %s (%d bytes)\n", same ? "ok" : "MISMATCH", (int) mb.getSize());
        }

        // the user's own sounds: save, change everything, load back, delete
        {
            const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("KAHOL");
            data.getChildFile ("Board.xml").deleteFile();
            data.getChildFile ("Presets").getChildFile ("Selftest Sound.kahol").deleteFile();
            proc.reloadBoard();

            proc.applyPreset (8);                                             // a STACK sound
            setParam (proc, "in_gate", 0.4f); setParam (proc, "stack_gain", 0.83f);
            std::vector<float> before; for (auto* prm : proc.getParameters()) before.push_back (prm->getValue());
            const bool saved = proc.saveUserPreset ("Selftest Sound");
            proc.applyPreset (0); setParam (proc, "in_gate", 0.0f);
            const bool listed = proc.getUserPresetNames().contains ("Selftest Sound");
            const bool loaded = proc.loadUserPreset ("Selftest Sound");
            bool same = saved && listed && loaded && proc.isUserPreset() && proc.getPresetName() == "Selftest Sound";
            for (auto* prm : proc.getParameters()) if (std::fabs (prm->getValue() - before[(size_t) prm->getParameterIndex()]) > 1e-5f) same = false;
            if (! same) ++failures;
            std::printf ("own sound save and load: %s\n", same ? "ok" : "MISMATCH");

            // board: factory layout, store into button 3, switch away and back, and a second instance sees it
            bool board = proc.getSlotName (0) == "Glass Clean" && proc.getSlotName (4) == "Stack Crunch";
            proc.storeSlot (2);
            proc.loadSlot (0);
            board = board && proc.getActiveSlot() == 0 && proc.getPresetIndex() == 0 && std::fabs (proc.apvts.getParameter ("in_gate")->getValue() - 0.4f) < 1e-5f;   // a factory sound leaves the gate alone
            setParam (proc, "in_gate", 0.0f);
            proc.loadSlot (2);
            board = board && proc.getActiveSlot() == 2 && proc.getSlotName (2) == "Selftest Sound";
            for (auto* prm : proc.getParameters()) if (std::fabs (prm->getValue() - before[(size_t) prm->getParameterIndex()]) > 1e-5f) board = false;
            { KaholProcessor second; board = board && second.getSlotName (2) == "Selftest Sound" && second.getSlotName (1) == "Trio Wide"; }
            const bool removed = proc.deleteUserPreset ("Selftest Sound") && ! proc.getUserPresetNames().contains ("Selftest Sound");
            // banks: B has its own eight sounds, a sound stored there stays there, and A is untouched
            proc.loadSlot (0);
            proc.setBank (1);
            bool banks = proc.getSlotName (0) == "Edge of Breakup" && proc.getSlotName (7) == "Slap Shuffle" && proc.getActiveSlot() == -1;
            proc.loadSlot (3);
            banks = banks && proc.getPresetName() == "Amber Touch" && proc.getActiveSlot() == 3;
            setParam (proc, "amber_gain", 0.77f);
            proc.storeSlot (6);
            banks = banks && proc.getActiveSlot() == 6;
            { juce::MemoryBlock mb; proc.getStateInformation (mb); KaholProcessor other; other.setStateInformation (mb.getData(), (int) mb.getSize()); banks = banks && other.getBank() == 1 && other.getActiveSlot() == 6 && other.getSlotName (6) == "Amber Touch"; }
            proc.setBank (0);
            banks = banks && proc.getActiveSlot() == -1 && proc.getSlotName (6) == "Hot Rod Lead";
            proc.setBank (1); proc.loadSlot (0); proc.loadSlot (6);
            banks = banks && std::fabs (proc.apvts.getParameter ("amber_gain")->getValue() - 0.77f) < 1e-5f;
            proc.setBank (0);
            data.getChildFile ("Board.xml").deleteFile();
            proc.reloadBoard();
            if (! board || ! removed || ! banks) ++failures;
            std::printf ("board store, switch and share: %s   delete: %s   two banks: %s\n", board ? "ok" : "MISMATCH", removed ? "ok" : "FAILED", banks ? "ok" : "MISMATCH");
        }

        // guitars: each keeps its own INPUT, sounds never move it, and a second instance sees the same guitars
        {
            const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("KAHOL");
            data.getChildFile ("Guitars.xml").deleteFile();
            proc.reloadGuitars();
            auto input = [&] { return proc.apvts.getParameter ("in_gain")->getValue(); };
            auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
            const float def = kahol::kFloats[kahol::inGain].def;
            bool ok = proc.getGuitar() == 0 && proc.getGuitarName (0) == "GTR 1" && proc.getGuitarName (2) == "GTR 3";
            setParam (proc, "in_gain", 0.5f); wait (1500);                    // settles, and guitar 1 remembers it
            proc.setGuitar (1);
            ok = ok && std::fabs (input() - def) < 1e-5f;                     // guitar 2 starts from the default
            setParam (proc, "in_gain", 0.7f);
            proc.setGuitar (0);                                               // switched before the timer saw the change: it must not be lost
            ok = ok && std::fabs (input() - 0.5f) < 1e-5f;
            proc.applyPreset (9); proc.loadSlot (2);
            ok = ok && std::fabs (input() - 0.5f) < 1e-5f;                    // sounds leave INPUT alone
            proc.setGuitar (1);
            ok = ok && std::fabs (input() - 0.7f) < 1e-5f;
            proc.setGuitarName (2, "Tele"); proc.setGuitarName (1, "  Les Paul Custom  ");
            { KaholProcessor second; second.setGuitar (2); ok = ok && second.getGuitarName (2) == "Tele" && second.getGuitarName (1) == "Les Paul" && std::fabs (second.apvts.getParameter ("in_gain")->getValue() - def) < 1e-5f;
              second.setGuitar (1); ok = ok && std::fabs (second.apvts.getParameter ("in_gain")->getValue() - 0.7f) < 1e-5f; }
            // a saved session keeps its own INPUT and its guitar
            { juce::MemoryBlock mb; setParam (proc, "in_gain", 0.61f); proc.getStateInformation (mb); wait (1500);
              KaholProcessor other; other.setStateInformation (mb.getData(), (int) mb.getSize()); ok = ok && other.getGuitar() == 1 && std::fabs (other.apvts.getParameter ("in_gain")->getValue() - 0.61f) < 1e-5f; }

            // matching: a strum that peaks at -20 dBFS asks for +12 dB, silence asks for nothing
            proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi; double ph = 0;
            proc.startMatch();
            for (int b = 0; b < 40; ++b) { buf.clear(); proc.processBlock (buf, midi); }
            float db = 0; const bool silent = ! proc.finishMatch (db);
            proc.startMatch();
            for (int b = 0; b < 40; ++b)
            {
                for (int i = 0; i < 256; ++i) { const float v = 0.1f * (float) std::sin (ph); ph += 2.0 * 3.14159265358979 * 196.0 / 48000.0; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                proc.processBlock (buf, midi);
            }
            const bool heard = proc.finishMatch (db);
            const float want = KaholProcessor::matchTargetDb + 20.0f;
            const bool matched = silent && heard && std::fabs (db - want) < 0.05f && std::fabs (input() - (want + 12.0f) / 36.0f) < 1e-3f;
            wait (1500);
            { KaholProcessor third; third.setGuitar (1); ok = ok && std::fabs (third.apvts.getParameter ("in_gain")->getValue() - (want + 12.0f) / 36.0f) < 1e-3f; }   // the matched level was remembered
            proc.setGuitar (0);
            data.getChildFile ("Guitars.xml").deleteFile();
            proc.reloadGuitars();
            setParam (proc, "in_gain", def); wait (1500);
            data.getChildFile ("Guitars.xml").deleteFile();
            proc.reloadGuitars();
            if (! ok || ! matched) ++failures;
            std::printf ("guitars keep their own input: %s   input matching: %s (%+.1f dB)\n", ok ? "ok" : "MISMATCH", matched ? "ok" : "MISMATCH", (double) db);
        }

        // tuner: steady notes are read to within a cent, silence reads nothing, and muting silences the output
        {
            resetToEngineDefaults (proc);
            proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
            bool ok = true; double worst = 0;
            auto feed = [&] (double hz, float amp, int blocks)
            {
                juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi; static double ph = 0; float out = 0;
                for (int b = 0; b < blocks; ++b)
                {
                    for (int i = 0; i < 256; ++i) { const float v = amp * (float) (std::sin (ph) + 0.4 * std::sin (2 * ph) + 0.2 * std::sin (3 * ph)); ph += 2.0 * 3.14159265358979 * hz / 48000.0; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                    proc.processBlock (buf, midi); out = buf.getMagnitude (0, 256);
                }
                return out;
            };
            proc.setTuner (true, false);
            for (double hz : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 61.74 * 1.19, 659.26 })
            {
                feed (hz, 0.2f, 60);
                const double got = proc.readTunerPitch(), cents = got > 0 ? 1200.0 * std::log2 (got / hz) : 999.0;
                worst = std::max (worst, std::fabs (cents)); if (std::fabs (cents) > 1.5) ok = false;
            }
            feed (110.0, 0.0f, 60); if (proc.readTunerPitch() > 0.0f) ok = false;
            const float open = feed (110.0, 0.2f, 60);
            proc.setTuner (true, true); const float muted = feed (110.0, 0.2f, 60);
            proc.setTuner (false, true); const float back = feed (110.0, 0.2f, 60);
            if (! (open > 0.01f && muted < 1.0e-4f && back > 0.01f)) ok = false;
            if (! ok) ++failures;
            std::printf ("tuner: worst reading error %.2f cents   mute %.5f of %.3f   %s\n", worst, (double) muted, (double) open, ok ? "ok" : "CHECK");
        }

        // CPU: seconds of audio per second of processing with everything switched on
        {
            proc.applyPreset (3);
            for (auto id : { "lift_on", "sweep_on", "amber_on", "duo_on", "slap_on", "octa_on", "cry_on", "phase_on", "vibe_on", "comp_on", "trem_on", "spring_on", "echo_on", "room_on" }) setParam (proc, id, 1.0f);
            std::vector<float> L, R; const auto t0 = juce::Time::getMillisecondCounterHiRes();
            render (proc, demo, 48000 * 20, 128, L, R);
            const double secs = (juce::Time::getMillisecondCounterHiRes() - t0 - 350.0) / 1000.0;
            std::printf ("cpu: everything on, three amps: %.1fx real time on this machine\n", 20.0 / secs);
        }

        // editor pictures: both appearances, every amp, and the cabinet strip with an external impulse response
        {
            const auto irFile = outDir.getChildFile ("Studio 2x12 Ribbon.wav");
            {
                irFile.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (irFile);
                if (auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (16)))
                {
                    juce::AudioBuffer<float> b (1, 512); b.clear(); b.setSample (0, 0, 0.9f);
                    writer->writeFromAudioSampleBuffer (b, 0, 512);
                }
            }
            struct View { const char* file; int theme; int preset; int slot; bool ir; const char* press; bool tone; int bank; };
            const View views[] = { { "editor_light_glass.png",  1, 0, 0,  false, nullptr, false, 0 },
                                   { "editor_dark_stack.png",   2, 9, 5,  false, nullptr, false, 0 },
                                   { "editor_light_head.png",   1, 6, -1, true,  nullptr, false, 0 },
                                   { "editor_dark_trio.png",    2, 3, 1,  true,  "Store", false, 0 },
                                   { "editor_light_tuner.png",  1, 2, 2,  false, "Tuner", true,  0 },
                                   { "editor_dark_naming.png",  2, 8, 4,  false, "Save",  false, 0 },
                                   { "editor_light_bankb.png",  1, 10, 0, false, nullptr, false, 1 },
                                   { "editor_dark_match.png",   2, 10, 0, false, "@match", true, 1 },
                                   { "editor_light_guide.png",  1, 0, 0,  false, "Guide", false, 0 },
                                   { "editor_dark_guide.png",   2, 0, 0,  false, "Guide", false, 0 },
                                   { "editor_light_rename.png", 1, 0, 0,  false, "@rename", false, 0 },
                                   { "editor_auto_edge.png",    0, 5, -1, false, nullptr, false, 0 } };
            for (auto& view : views)
            {
                proc.setBank (view.bank);
                proc.applyPreset (view.preset);
                if (view.slot >= 0) proc.loadSlot (view.slot);
                proc.uiTheme.store (view.theme);
                if (view.ir) proc.loadCabIR (irFile); else proc.clearCabIR();
                if (auto* ed = proc.createEditorAndMakeActive())
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                    if (view.press != nullptr && view.press[0] == '@')
                    {
                        auto* kaholEd = dynamic_cast<KaholEditor*> (ed);
                        if (juce::String (view.press) == "@match") kaholEd->matchInputLevel(); else kaholEd->renameGuitar();
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                    }
                    else if (view.press != nullptr)
                    {
                        std::function<juce::Button* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Button*
                        {
                            if (auto* b = dynamic_cast<juce::TextButton*> (&c)) if (b->getButtonText() == view.press) return b;
                            for (auto* child : c.getChildren()) if (auto* hit = find (*child)) return hit;
                            return nullptr;
                        };
                        if (auto* b = find (*ed)) b->triggerClick(); else std::printf ("  no button named %s\n", view.press);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                    }
                    if (view.tone)
                    {
                        proc.setPlayConfigDetails (2, 2, 48000.0, 256); proc.prepareToPlay (48000.0, 256);
                        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi; double ph = 0;
                        for (int b = 0; b < 80; ++b)
                        {
                            for (int i = 0; i < 256; ++i) { const float v = 0.2f * (float) std::sin (ph); ph += 2.0 * 3.14159265358979 * 111.2 / 48000.0; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                            proc.processBlock (buf, midi);
                        }
                    }
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (450);
                    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
                    const auto f = outDir.getChildFile (view.file); f.deleteFile();
                    juce::FileOutputStream os (f); juce::PNGImageFormat png; png.writeImageToStream (img, os);
                    std::printf ("editor %dx%d saved to %s\n", img.getWidth(), img.getHeight(), f.getFileName().toRawUTF8());
                    proc.editorBeingDeleted (ed); delete ed;
                }
            }
            proc.clearCabIR();
            proc.uiTheme.store (0);
            proc.setBank (0);
        }
    }
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "%d CHECK(S) NEED ATTENTION\n", failures);
    return failures == 0 ? 0 : 1;
}
