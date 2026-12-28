#include "PluginProcessor.h"
#include <BinaryData.h>
#include "PluginEditor.h"

namespace
{
juce::String prettyName (const char* key)
{
    static const std::pair<const char*, const char*> groups[] = {
        { "in", "Input" }, { "out", "Output" }, { "lift", "Lift" }, { "sweep", "Sweep" }, { "amber", "Amber" }, { "duo", "Duo" },
        { "slap", "Slap" }, { "glass", "Glass" }, { "head", "Headroom" }, { "edge", "Edge" }, { "stack", "Stack" }, { "hstack", "Dark Stack" }, { "razor", "Razor" }, { "iron", "Iron" }, { "velvet", "Velvet" }, { "blend", "Blend" }, { "trio", "Trio" }, { "amp", "Amp" },
        { "cab", "Mic" }, { "octa", "Octa" }, { "cry", "Cry" }, { "fuzz", "Fuzz" }, { "phase", "Phase" }, { "vibe", "Vibe" }, { "comp", "Squeeze" }, { "trem", "Sway" }, { "chorus", "Chorus" }, { "spring", "Spring" }, { "echo", "Echo" }, { "shimmer", "Shimmer" }, { "room", "Room" }
    };
    const auto k = juce::String (key);
    const auto group = k.upToFirstOccurrenceOf (".", false, false);
    auto rest = k.fromFirstOccurrenceOf (".", false, false);
    rest = rest.substring (0, 1).toUpperCase() + rest.substring (1);
    for (const auto& g : groups)
        if (group == g.first)
            return juce::String (g.second) + " " + rest;
    return k;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout KaholProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    const auto first = kahol::applyPreset (kahol::presets().front(), kahol::Params());   // a fresh instance opens on the first preset

    for (int i = 0; i < kahol::NF; ++i)
    {
        const auto& d = kahol::kFloats[i];
        const auto fmt = d.fmt;
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { paramId (d.key), 1 }, prettyName (d.key),
            juce::NormalisableRange<float> (0.0f, 1.0f), first.f[i],
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([fmt] (float v, int)
            {
                char text[32];
                kahol::formatValue (fmt, v, text, sizeof (text));
                return juce::String (text);
            })));
    }

    for (int i = 0; i < kahol::NB; ++i)
    {
        const auto& d = kahol::kBools[i];
        const juce::String off (d.off), on (d.on);
        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { paramId (d.key), 1 }, prettyName (d.key), first.b[i],
            juce::AudioParameterBoolAttributes().withStringFromValueFunction ([off, on] (bool v, int) { return v ? on : off; })));
    }

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "amp_sel", 1 }, "Amp", juce::StringArray { "GLASS", "HEADROOM", "EDGE", "TRIO", "STACK", "RAZOR", "IRON", "VELVET", "BLEND", "DARK STACK" }, first.amp));

    return { params.begin(), params.end() };
}

KaholProcessor::KaholProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KAHOL", createLayout())
{
    for (int i = 0; i < kahol::NF; ++i) fp[i] = apvts.getRawParameterValue (paramId (kahol::kFloats[i].key));
    for (int i = 0; i < kahol::NB; ++i) bp[i] = apvts.getRawParameterValue (paramId (kahol::kBools[i].key));
    ampParam = apvts.getRawParameterValue ("amp_sel");

    sumInputs = wrapperType == wrapperType_Standalone;   // a guitar plugged into one input of an interface keeps its level
    currentName = kahol::presets().front().name;
    loadFactoryOverrides();
    reloadBoard();
    reloadGuitars();
    lastInput = fp[kahol::inGain]->load();
    startTimerHz (8);
}

KaholProcessor::~KaholProcessor()
{
    stopTimer();
}

bool KaholProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

kahol::Params KaholProcessor::readParams() const
{
    kahol::Params p;
    for (int i = 0; i < kahol::NF; ++i) p.f[i] = fp[i]->load (std::memory_order_relaxed);
    for (int i = 0; i < kahol::NB; ++i) p.b[i] = bp[i]->load (std::memory_order_relaxed) > 0.5f;
    p.amp = juce::jlimit (0, kahol::NumAmps - 1, (int) std::lround (ampParam->load (std::memory_order_relaxed)));
    p.cabBypass = cabIrActive.load (std::memory_order_relaxed);
    unpackRow (pedalRow.load (std::memory_order_relaxed), p.pedals, kahol::NumPedals);
    unpackRow (effectRow.load (std::memory_order_relaxed), p.effects, kahol::NumEffects);
    p.board = boardMask.load (std::memory_order_relaxed);
    return p;
}

void KaholProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (16, samplesPerBlock);

    // The non-linear stages run at four times the sample rate (twice, from 88.2 kHz up) to keep aliasing out of the high-gain sounds.
    // The filters are minimum-phase, so no latency to speak of.
    const int stages = sampleRate < 80000.0 ? 2 : 1;
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (1, stages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlock);
    oversampler->reset();

    rig.prepare (sampleRate, 1 << stages);
    tunerStep = juce::jmax (1, (int) std::lround (sampleRate / 48000.0));
    tunerSlew = 1.0f - std::exp (-1.0f / (0.008f * (float) sampleRate));
    rig.setParams (readParams());

    work.setSize (3, maxBlock, false, true, true);
    wetBuf.setSize (2, maxBlock, false, true, true);
    preL.prepare ((int) (sampleRate * 0.1)); preR.prepare ((int) (sampleRate * 0.1));

    roomConv.prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
    cabConv.prepare ({ sampleRate, (juce::uint32) maxBlock, 1 });
    roomConv.reset(); cabConv.reset();
    roomActive = false;

    prepared = true;
    refreshRoomIR (true);
    setLatencySamples ((int) std::lround (oversampler->getLatencyInSamples()));
}

void KaholProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels(), total = buffer.getNumSamples();
    const auto p = readParams();
    rig.setParams (p);

    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        float* mono = work.getWritePointer (0);
        float* L = work.getWritePointer (1);
        float* R = work.getWritePointer (2);

        if (numIn >= 2)
        {
            const float* a = buffer.getReadPointer (0, pos);
            const float* b = buffer.getReadPointer (1, pos);
            const float g = sumInputs ? 1.0f : 0.5f;
            for (int i = 0; i < n; ++i) mono[i] = g * (a[i] + b[i]);
        }
        else if (numIn == 1)
            juce::FloatVectorOperations::copy (mono, buffer.getReadPointer (0, pos), n);
        else
            juce::FloatVectorOperations::clear (mono, n);

        if (matchActive.load (std::memory_order_relaxed))
        {
            float peak = matchPeak.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (mono[i]));
            matchPeak.store (peak, std::memory_order_relaxed);
        }

        if (tunerActive.load (std::memory_order_relaxed))
        {
            const float g = kahol::fromDb (kahol::lerp (-12.0f, 24.0f, p.f[kahol::inGain]));
            int w = tunerWrite.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
                if (++tunerPhase >= tunerStep) { tunerPhase = 0; tunerRing[(size_t) w] = mono[i] * g; w = (w + 1) & (tunerRingSize - 1); }
            tunerWrite.store (w, std::memory_order_relaxed);
        }

        // input, pedals, amps and cabinet, oversampled
        float* monoChannels[1] = { mono };
        juce::dsp::AudioBlock<float> block (monoChannels, 1, (size_t) n);
        auto up = oversampler->processSamplesUp (block);
        rig.processFront (up.getChannelPointer (0), (int) up.getNumSamples());
        oversampler->processSamplesDown (block);

        if (p.cabBypass)
        {
            juce::dsp::ProcessContextReplacing<float> context (block);
            cabConv.process (context);
        }

        // the effects after the microphone, in the sound's order. ROOM is a convolution and works on whole blocks, so the row is
        // walked in up to two runs with ROOM between them.
        juce::FloatVectorOperations::copy (L, mono, n);
        juce::FloatVectorOperations::copy (R, mono, n);
        rig.beginBack();
        const auto* row = rig.effectRow();
        const int room = (int) (std::find (row, row + kahol::NumEffects, (unsigned char) kahol::FxRoom) - row);
        rig.processEffects (0, room, L, R, n);
        processRoom (p, L, R, n);
        if (room < kahol::NumEffects - 1) rig.processEffects (room + 1, kahol::NumEffects - 1 - room, L, R, n);

        rig.processMaster (L, R, n);

        // tuner: fade the output out while tuning, if asked to
        const float tunerTarget = tunerActive.load (std::memory_order_relaxed) && tunerMute.load (std::memory_order_relaxed) ? 0.0f : 1.0f;
        if (tunerTarget < 1.0f || tunerGain < 0.9999f)
            for (int i = 0; i < n; ++i) { tunerGain += tunerSlew * (tunerTarget - tunerGain); L[i] *= tunerGain; R[i] *= tunerGain; }
        else
            tunerGain = 1.0f;

        if (numOut >= 2)
        {
            buffer.copyFrom (0, pos, L, n);
            buffer.copyFrom (1, pos, R, n);
        }
        else if (numOut == 1)
        {
            float* o = buffer.getWritePointer (0, pos);
            for (int i = 0; i < n; ++i) o[i] = 0.5f * (L[i] + R[i]);
        }
    }

    for (int ch = 2; ch < numOut; ++ch) buffer.clear (ch, 0, total);

    inMeter.store (juce::jmax (inMeter.load (std::memory_order_relaxed), rig.takeInPeak()), std::memory_order_relaxed);
    outMeter.store (juce::jmax (outMeter.load (std::memory_order_relaxed), rig.takeOutPeak()), std::memory_order_relaxed);
}

// ROOM, in place on one block.
void KaholProcessor::processRoom (const kahol::Params& p, float* L, float* R, int n)
{
    const float amount = rig.roomAmount();
    if (amount > 0.0f)
    {
        if (! roomActive) { roomConv.reset(); preL.clear(); preR.clear(); roomActive = true; }
        const float pre = juce::jmax (1.0f, rig.roomPreSeconds() * (float) sr), wet = amount * rig.roomWetGain();
        float* wl = wetBuf.getWritePointer (0);
        float* wr = wetBuf.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            wl[i] = preL.read (pre); preL.write (L[i]);
            wr[i] = preR.read (pre); preR.write (R[i]);
        }
        float* wetChannels[2] = { wl, wr };
        juce::dsp::AudioBlock<float> wetBlock (wetChannels, 2, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> context (wetBlock);
        roomConv.process (context);
        for (int i = 0; i < n; ++i) { L[i] += wet * wl[i]; R[i] += wet * wr[i]; }
    }
    else
        roomActive = false;
}

//==============================================================================
void KaholProcessor::refreshRoomIR (bool force)
{
    if (! prepared) return;

    const float decayKnob = fp[kahol::roomDecay]->load();
    const bool hall = bp[kahol::roomHall]->load() > 0.5f;
    const int key = (int) std::lround (decayKnob * 200.0f) + (hall ? 1000 : 0) + (int) std::lround (sr) * 4;

    const juce::ScopedLock lock (irLock);
    if (! force)
    {
        if (key == roomKeyLoaded) { roomKeyPending = key; return; }
        if (key != roomKeyPending) { roomKeyPending = key; return; }   // wait until the knob has stopped moving
    }

    const float decay = kahol::lerp (0.6f, 4.5f, decayKnob);
    const auto left  = kahol::roomIR (sr, decay, hall, 11);
    const auto right = kahol::roomIR (sr, decay, hall, 23);
    juce::AudioBuffer<float> ir (2, (int) left.size());
    ir.copyFrom (0, 0, left.data(), (int) left.size());
    ir.copyFrom (1, 0, right.data(), (int) right.size());
    roomConv.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    roomKeyLoaded = roomKeyPending = key;
}

void KaholProcessor::timerCallback()
{
    refreshRoomIR (false);

    // INPUT belongs to the guitar that is selected: once the knob has rested for a second, that guitar remembers it
    const float input = fp[kahol::inGain]->load();
    if (std::abs (input - lastInput) > 1.0e-5f) { lastInput = input; guitarSettle = 8; }
    else if (guitarSettle > 0 && --guitarSettle == 0) storeGuitar (guitar.load(), true);
}

//==============================================================================
// Sounds
void KaholProcessor::applySound (const kahol::Params& target)
{
    // INPUT and OUTPUT belong to the guitar and the room, and TUNE to the song, not to a sound.
    // Everything else, GATE and the cabinet included, belongs to the sound.
    const auto current = readParams();
    auto p = target;
    p.f[kahol::inGain] = current.f[kahol::inGain];
    p.f[kahol::outMaster] = current.f[kahol::outMaster];
    p.f[kahol::inTune] = current.f[kahol::inTune];

    for (int i = 0; i < kahol::NF; ++i) setParam (paramId (kahol::kFloats[i].key), p.f[i]);
    for (int i = 0; i < kahol::NB; ++i) setParam (paramId (kahol::kBools[i].key), p.b[i] ? 1.0f : 0.0f);
    setParam ("amp_sel", (float) p.amp);
    setChain (p);
}

//==============================================================================
// The order of the chain. It is part of the sound but not a host parameter: nothing sensible can be automated about it.
// Each row travels to the audio thread as one number, four bits for each place, so a row always arrives whole.
juce::uint64 KaholProcessor::packRow (const unsigned char* row, int n)
{
    juce::uint64 packed = 0;
    for (int i = 0; i < n; ++i) packed |= (juce::uint64) row[i] << (4 * i);
    return packed;
}

void KaholProcessor::unpackRow (juce::uint64 packed, unsigned char* row, int n)
{
    for (int i = 0; i < n; ++i) row[i] = (unsigned char) ((packed >> (4 * i)) & 15);
}

void KaholProcessor::setChain (const kahol::Params& p)
{
    unsigned shown = p.board;
    const auto now = readParams();
    for (int i = 0; i < kahol::NumPedals; ++i) if (now.b[kahol::kPedalOn[i]]) shown |= 1u << i;
    const auto pedals = packRow (p.pedals, kahol::NumPedals), effects = packRow (p.effects, kahol::NumEffects);
    const bool changed = pedals != pedalRow.load() || effects != effectRow.load() || shown != boardMask.load();
    pedalRow.store (pedals);
    effectRow.store (effects);
    boardMask.store (shown);
    if (changed) updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

kahol::Params KaholProcessor::getChain() const { return readParams(); }

namespace
{
juce::String rowToText (const unsigned char* row, const char* const* keys, int n)
{
    juce::StringArray names;
    for (int i = 0; i < n; ++i) names.add (keys[row[i]]);
    return names.joinIntoString (" ");
}

// Reads a row back. Names this version does not know are passed over, and blocks the text does not mention go in behind the block
// they follow in the standard order, so a sound from an older or a newer version still loads with every block in place once.
void rowFromText (const juce::String& text, const char* const* keys, unsigned char* row, int n)
{
    juce::Array<int> order;
    for (const auto& name : juce::StringArray::fromTokens (text, " ,", ""))
        for (int k = 0; k < n; ++k)
            if (name == keys[k] && ! order.contains (k)) order.add (k);
    if (order.isEmpty()) for (int k = 0; k < n; ++k) order.add (k);
    for (int k = 0; k < n; ++k)
        if (! order.contains (k)) order.insert (k == 0 ? 0 : order.indexOf (k - 1) + 1, k);
    for (int i = 0; i < n; ++i) row[i] = (unsigned char) order[i];
}

juce::String boardToText (unsigned board)
{
    juce::StringArray names;
    for (int k = 0; k < kahol::NumPedals; ++k) if ((board >> k & 1u) != 0) names.add (kahol::kPedalKeys[k]);
    return names.joinIntoString (" ");
}

unsigned boardFromText (const juce::String& text)
{
    unsigned board = 0;
    const auto names = juce::StringArray::fromTokens (text, " ,", "");
    for (int k = 0; k < kahol::NumPedals; ++k) if (names.contains (kahol::kPedalKeys[k])) board |= 1u << k;
    return board;
}
}

void KaholProcessor::applySound (const Sound& sound)
{
    applySound (sound.p);
    if (sound.hasIr) applyCab (sound.ir);
}

// The cabinet belongs to the sound like every knob does. A factory sound plays through the amp's own cabinet.
void KaholProcessor::applyCab (const juce::String& ir)
{
    if (ir == getCabIRPath()) return;
    if (ir.startsWith ("builtin:")) loadBuiltInIR (ir.substring (8));
    else if (ir.isNotEmpty() && juce::File (ir).existsAsFile()) loadCabIR (juce::File (ir));
    else clearCabIR();
}

juce::String KaholProcessor::getCabIRPath() const
{
    const juce::ScopedLock lock (irLock);
    return cabIrPath;
}

void KaholProcessor::setParam (const juce::String& id, float value)
{
    if (auto* param = apvts.getParameter (id))
    {
        const float normalised = param->convertTo0to1 (value);
        if (std::abs (param->getValue() - normalised) < 1.0e-6f) return;
        param->beginChangeGesture();
        param->setValueNotifyingHost (normalised);
        param->endChangeGesture();
    }
}

void KaholProcessor::setAmp (int amp)
{
    setParam ("amp_sel", (float) juce::jlimit (0, kahol::NumAmps - 1, amp));
}

void KaholProcessor::setLook (int theme)
{
    theme = juce::jlimit (0, 3, theme);
    const int from = getSoundSet();
    if (uiTheme.load() != 3) normalLook = uiTheme.load();
    if (theme != 3) normalLook = theme;
    uiTheme.store (theme);
    const int to = getSoundSet();
    if (from == to) return;

    auto& left = side[from];
    left.p = readParams(); left.ir = getCabIRPath(); left.hasIr = true;
    left.name = getPresetName(); left.user = isUserPreset();
    left.preset = presetIndex.load(); left.slot = activeSlot.load(); left.bank = bank.load();
    left.valid = true;

    const auto& back = side[to];
    if (back.valid)
    {
        bank.store (back.bank);
        Sound sound; sound.p = back.p; sound.ir = back.ir; sound.hasIr = back.hasIr;
        applySound (sound);
        setCurrent (back.name, back.user, back.preset, back.slot);
    }
    else
    {
        bank.store (0);
        loadSlot (0);
    }
}

void KaholProcessor::setCurrent (const juce::String& name, bool user, int factoryIndex, int slot)
{
    {
        const juce::ScopedLock lock (irLock);
        currentName = name;
        currentUser = user;
    }
    presetIndex.store (factoryIndex);
    activeSlot.store (slot);
}

juce::String KaholProcessor::getPresetName() const
{
    const juce::ScopedLock lock (irLock);
    return currentName;
}

bool KaholProcessor::isUserPreset() const
{
    const juce::ScopedLock lock (irLock);
    return currentUser;
}

void KaholProcessor::applyPreset (int index)
{
    const auto& list = kahol::presets();
    if (index < 0 || index >= (int) list.size()) return;

    applySound (factorySound (index));
    setCurrent (list[(size_t) index].name, false, index, -1);
}

juce::File KaholProcessor::dataFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("KAHOL");
}

juce::File KaholProcessor::presetFile (const juce::String& name)
{
    const auto legal = juce::File::createLegalFileName (name.trim()).substring (0, 48).trim();
    return legal.isEmpty() ? juce::File() : dataFolder().getChildFile ("Presets").getChildFile (legal + ".kahol");
}

// The shimmer used to be a switch and a tone knob of ROOM. A sound saved then with it on gets the pedal instead, about as loud.
static const char* const oldShimmerOn = "room_shimmer";
static const char* const oldShimmerTone = "room_shimtone";

std::unique_ptr<juce::XmlElement> KaholProcessor::soundToXml (const Sound& sound)
{
    auto xml = std::make_unique<juce::XmlElement> ("KAHOLSOUND");
    xml->setAttribute ("version", 1);
    xml->setAttribute ("name", sound.name);
    xml->setAttribute ("amp", kahol::kAmpKeys[juce::jlimit (0, kahol::NumAmps - 1, sound.p.amp)]);
    if (sound.darkSide) xml->setAttribute ("set", "darkside");
    if (sound.hasIr) xml->setAttribute ("cabIr", sound.ir);
    for (int i = 0; i < kahol::NF; ++i) xml->setAttribute (paramId (kahol::kFloats[i].key), (double) sound.p.f[i]);
    for (int i = 0; i < kahol::NB; ++i) xml->setAttribute (paramId (kahol::kBools[i].key), sound.p.b[i] ? 1 : 0);
    xml->setAttribute ("pedalOrder", rowToText (sound.p.pedals, kahol::kPedalKeys, kahol::NumPedals));
    xml->setAttribute ("effectOrder", rowToText (sound.p.effects, kahol::kEffectKeys, kahol::NumEffects));
    xml->setAttribute ("pedalBoard", boardToText (sound.p.board));
    return xml;
}

bool KaholProcessor::soundFromXml (const juce::XmlElement& xml, Sound& sound)
{
    if (! xml.hasTagName ("KAHOLSOUND")) return false;

    sound = Sound();   // anything a file does not mention keeps its default, so older files stay loadable
    sound.name = xml.getStringAttribute ("name");
    const auto amp = xml.getStringAttribute ("amp");
    for (int a = 0; a < kahol::NumAmps; ++a)
        if (amp == kahol::kAmpKeys[a]) sound.p.amp = a;
    // files from before the sets belong to the normal set, unless their amp exists only on the Dark Side
    sound.darkSide = xml.hasAttribute ("set") ? xml.getStringAttribute ("set") == "darkside" : kahol::isDarkSideOnly (sound.p.amp);
    for (int i = 0; i < kahol::NF; ++i)
    {
        const auto id = paramId (kahol::kFloats[i].key);
        if (xml.hasAttribute (id)) sound.p.f[i] = juce::jlimit (0.0f, 1.0f, (float) xml.getDoubleAttribute (id));
    }
    for (int i = 0; i < kahol::NB; ++i)
    {
        const auto id = paramId (kahol::kBools[i].key);
        if (xml.hasAttribute (id)) sound.p.b[i] = xml.getIntAttribute (id) != 0;
    }
    if (xml.getIntAttribute (oldShimmerOn) != 0 && ! xml.hasAttribute (paramId (kahol::kBools[kahol::shimOn].key)))
    {
        sound.p.b[kahol::shimOn] = sound.p.b[kahol::roomOn];
        sound.p.f[kahol::shimMix] = sound.p.f[kahol::roomMix];
        sound.p.f[kahol::shimTone] = juce::jlimit (0.0f, 1.0f, (float) xml.getDoubleAttribute (oldShimmerTone, 0.5));
    }
    rowFromText (xml.getStringAttribute ("pedalOrder"), kahol::kPedalKeys, sound.p.pedals, kahol::NumPedals);
    rowFromText (xml.getStringAttribute ("effectOrder"), kahol::kEffectKeys, sound.p.effects, kahol::NumEffects);
    if (xml.hasAttribute ("pedalBoard")) sound.p.board = boardFromText (xml.getStringAttribute ("pedalBoard"));
    sound.hasIr = xml.hasAttribute ("cabIr");
    sound.ir = xml.getStringAttribute ("cabIr");
    sound.user = true;
    sound.valid = true;
    return true;
}

juce::StringArray KaholProcessor::getUserPresetNames (int set) const
{
    juce::StringArray names;
    for (const auto& f : dataFolder().getChildFile ("Presets").findChildFiles (juce::File::findFiles, false, "*.kahol"))
    {
        if (set >= 0)
        {
            Sound sound;
            const auto xml = juce::parseXML (f);
            if (xml == nullptr || ! soundFromXml (*xml, sound) || (sound.darkSide ? 1 : 0) != set) continue;
        }
        names.add (f.getFileNameWithoutExtension());
    }
    names.sortNatural();
    return names;
}

bool KaholProcessor::saveUserPreset (const juce::String& name)
{
    const auto file = presetFile (name);
    if (file == juce::File() || ! file.getParentDirectory().createDirectory().wasOk()) return false;

    Sound sound;
    sound.p = readParams();
    sound.ir = getCabIRPath();
    sound.name = file.getFileNameWithoutExtension();
    sound.darkSide = getSoundSet() == 1;
    if (! soundToXml (sound)->writeTo (file)) return false;

    setCurrent (sound.name, true, -1, activeSlot.load());
    return true;
}

bool KaholProcessor::loadUserPreset (const juce::String& name)
{
    const auto file = presetFile (name);
    const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr;
    Sound sound;
    if (xml == nullptr || ! soundFromXml (*xml, sound)) return false;

    applySound (sound);
    setCurrent (file.getFileNameWithoutExtension(), true, -1, -1);
    return true;
}

bool KaholProcessor::exportUserPresets (const juce::File& file)
{
    juce::XmlElement bank ("KAHOLSOUNDS");
    bank.setAttribute ("version", 1);
    for (const auto& name : getUserPresetNames())
        if (auto xml = juce::parseXML (presetFile (name)))
            bank.addChildElement (xml.release());
    return bank.writeTo (file);
}

int KaholProcessor::importUserPresets (const juce::File& file)
{
    const auto bank = juce::parseXML (file);
    if (bank == nullptr || ! bank->hasTagName ("KAHOLSOUNDS")) return -1;

    int added = 0;
    forEachXmlChildElementWithTagName (*bank, element, "KAHOLSOUND")
    {
        Sound sound;
        if (! soundFromXml (*element, sound) || sound.name.trim().isEmpty()) continue;

        // a sound named like a factory sound would hide it, so it is skipped
        bool factory = false;
        for (const auto& pr : kahol::presets())
            if (juce::String (pr.name) == sound.name.trim()) factory = true;
        if (factory) continue;

        const auto target = presetFile (sound.name.trim());
        if (! target.getParentDirectory().createDirectory().wasOk()) continue;
        if (soundToXml (sound)->writeTo (target)) ++added;
    }
    return added;
}

bool KaholProcessor::deleteUserPreset (const juce::String& name)
{
    const auto file = presetFile (name);
    if (! file.existsAsFile()) return false;
    if (! file.moveToTrash() && ! file.deleteFile()) return false;

    if (isUserPreset() && getPresetName() == file.getFileNameWithoutExtension()) setCurrent ({}, false, -1, activeSlot.load());
    return true;
}

//==============================================================================
// Board
KaholProcessor::Sound KaholProcessor::factorySlot (int slot) const
{
    // a fresh board: bank A runs from clean to heavy, bank B holds the sounds that answer to how hard you pick.
    // The Dark Side board holds only Dark Side amps: bank A from rhythm to lead, bank B more of the same.
    static const char* const order[numSlots * numBanks * numSets] = {
        "TRI Clean", "Trio Wide", "Edge Rhythm", "Low Gain Lead", "Dry Crunch", "Wall of Rhythm", "Big and Dirty Lead", "Drift",
        "Edge of Breakup", "Glass Breakup", "Lift Push", "Amber Touch", "Open Drive", "Tremolo Clean", "Sweep Funk", "Slap Shuffle",
        "Razor Rhythm", "Hot Stack Rhythm", "Iron Wall", "Iron Sludge", "Velvet Crunch", "Velvet Lead", "Dark Blend", "Shimmer Lead",
        "Razor Lead", "Razor Tight", "Iron Lead", "Iron Doom", "Hot Stack Lead", "Velvet Warm Lead", "Blend Lead", "Blend Wall" };
    Sound sound;
    const auto& list = kahol::presets();
    for (int i = 0; i < (int) list.size(); ++i)
        if (juce::String (list[(size_t) i].name) == order[juce::jlimit (0, numSlots * numBanks * numSets - 1, slot)])
            sound = factorySound (i);
    sound.darkSide = slot >= numSlots * numBanks;
    return sound;
}

KaholProcessor::Sound KaholProcessor::factorySound (int index) const
{
    Sound sound;
    const auto& list = kahol::presets();
    if (index < 0 || index >= (int) list.size()) return sound;
    sound.name = list[(size_t) index].name;
    const auto it = factoryOverrides.find (sound.name);
    if (it != factoryOverrides.end())
        sound = it->second;
    else
        sound.p = kahol::applyPreset (list[(size_t) index], kahol::Params());   // ir empty: the amp's own cabinet
    sound.name = list[(size_t) index].name;
    sound.user = false;
    sound.valid = true;
    sound.hasIr = true;
    sound.darkSide = kahol::isDarkSideOnly (sound.p.amp);
    return sound;
}

void KaholProcessor::loadFactoryOverrides()
{
    factoryOverrides.clear();
    const auto file = dataFolder().getChildFile ("FactoryOverrides.xml");
    if (const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr)
        if (xml->hasTagName ("KAHOLFACTORY"))
            for (auto* e : xml->getChildWithTagNameIterator ("KAHOLSOUND"))
            {
                Sound sound;
                if (soundFromXml (*e, sound) && sound.name.isNotEmpty()) factoryOverrides[sound.name] = sound;
            }
}

void KaholProcessor::writeFactoryOverrides() const
{
    juce::XmlElement xml ("KAHOLFACTORY");
    xml.setAttribute ("version", 1);
    for (const auto& [name, sound] : factoryOverrides) xml.addChildElement (soundToXml (sound).release());
    const auto file = dataFolder().getChildFile ("FactoryOverrides.xml");
    if (file.getParentDirectory().createDirectory().wasOk()) xml.writeTo (file);
}

// The factory sound the current sound stands for: the factory sound itself, or anything with a factory sound's name (a board
// slot, which is stored as the player's own sound, or a saved sound that took a factory name). -1 when there is none.
int KaholProcessor::currentFactoryIndex() const
{
    const auto& list = kahol::presets();
    const int index = presetIndex.load();
    if (! isUserPreset() && index >= 0 && index < (int) list.size()) return index;
    const auto name = getPresetName().trim();
    for (int i = 0; i < (int) list.size(); ++i)
        if (name.equalsIgnoreCase (list[(size_t) i].name)) return i;
    return -1;
}

juce::String KaholProcessor::overwriteFactorySound()
{
    const int index = currentFactoryIndex();
    if (index < 0) return {};
    Sound sound;
    sound.p = readParams();
    sound.ir = getCabIRPath();
    sound.name = kahol::presets()[(size_t) index].name;
    sound.darkSide = kahol::isDarkSideOnly (sound.p.amp);
    factoryOverrides[sound.name] = sound;
    writeFactoryOverrides();
    reloadBoard();
    return sound.name;
}

juce::String KaholProcessor::restoreFactorySound()
{
    const int index = currentFactoryIndex();
    if (index < 0) return {};
    const juce::String name (kahol::presets()[(size_t) index].name);
    factoryOverrides.erase (name);
    writeFactoryOverrides();
    reloadBoard();
    const int slot = activeSlot.load();
    applyPreset (index);
    activeSlot.store (slot);
    return name;
}

void KaholProcessor::reloadBoard()
{
    std::array<Sound, numSlots * numBanks * numSets> fresh;
    for (int i = 0; i < (int) fresh.size(); ++i) fresh[(size_t) i] = factorySlot (i);

    // slots are numbered straight through the banks; files from before there were banks hold bank A only
    const auto file = dataFolder().getChildFile ("Board.xml");
    if (const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr)
        if (xml->hasTagName ("KAHOLBOARD"))
            for (auto* slot : xml->getChildWithTagNameIterator ("SLOT"))
            {
                const int i = slot->getIntAttribute ("index", -1);
                Sound sound;
                if (i >= 0 && i < (int) fresh.size() && slot->getFirstChildElement() != nullptr && soundFromXml (*slot->getFirstChildElement(), sound))
                {
                    // sounds saved under names that have since been replaced keep the new factory sound
                    const auto legacy = sound.name == "Headroom Push" || sound.name == "Crunch Cleanup";
                    if (! legacy) fresh[(size_t) i] = sound;
                }
            }

    const juce::ScopedLock lock (irLock);
    board = fresh;
}

void KaholProcessor::setBank (int index)
{
    bank.store (juce::jlimit (0, numBanks - 1, index));
}

int KaholProcessor::getActiveSlot() const
{
    const int slot = activeSlot.load();
    return slot >= 0 && slot / numSlots == getSoundSet() * numBanks + bank.load() ? slot % numSlots : -1;
}

juce::String KaholProcessor::getSlotName (int slot) const
{
    const juce::ScopedLock lock (irLock);
    return slot >= 0 && slot < numSlots ? board[(size_t) ((getSoundSet() * numBanks + bank.load()) * numSlots + slot)].name : juce::String();
}

void KaholProcessor::loadSlot (int slot)
{
    if (slot < 0 || slot >= numSlots) return;
    const int index = (getSoundSet() * numBanks + bank.load()) * numSlots + slot;
    Sound sound;
    {
        const juce::ScopedLock lock (irLock);
        sound = board[(size_t) index];
    }
    if (! sound.valid) return;

    int factoryIndex = -1;
    if (! sound.user)
    {
        const auto& list = kahol::presets();
        for (int i = 0; i < (int) list.size(); ++i)
            if (sound.name == list[(size_t) i].name) factoryIndex = i;
    }
    applySound (sound);
    setCurrent (sound.name, sound.user && presetFile (sound.name).existsAsFile(), factoryIndex, index);
}

void KaholProcessor::storeSlot (int slot)
{
    if (slot < 0 || slot >= numSlots) return;
    const int index = (getSoundSet() * numBanks + bank.load()) * numSlots + slot;

    Sound sound;
    sound.p = readParams();
    sound.ir = getCabIRPath();
    sound.name = getPresetName();
    if (sound.name.isEmpty()) sound.name = "Sound " + juce::String::charToString ((juce::juce_wchar) ('A' + bank.load())) + juce::String (slot + 1);
    sound.user = true;
    sound.valid = true;
    sound.darkSide = getSoundSet() == 1;

    juce::XmlElement xml ("KAHOLBOARD");
    xml.setAttribute ("version", 2);
    {
        const juce::ScopedLock lock (irLock);
        board[(size_t) index] = sound;
        for (int i = 0; i < (int) board.size(); ++i)
            if (board[(size_t) i].user && board[(size_t) i].valid)
            {
                auto* entry = xml.createNewChildElement ("SLOT");
                entry->setAttribute ("index", i);
                entry->addChildElement (soundToXml (board[(size_t) i]).release());
            }
    }
    const auto file = dataFolder().getChildFile ("Board.xml");
    if (file.getParentDirectory().createDirectory().wasOk()) xml.writeTo (file);
    activeSlot.store (index);
}

//==============================================================================
// The window
bool KaholProcessor::getMotion()
{
    const auto file = dataFolder().getChildFile ("Window.xml");
    const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr;
    return xml == nullptr || xml->getBoolAttribute ("motion", true);
}

void KaholProcessor::setMotion (bool on)
{
    juce::XmlElement xml ("KAHOLWINDOW");
    xml.setAttribute ("motion", on);
    const auto file = dataFolder().getChildFile ("Window.xml");
    if (file.getParentDirectory().createDirectory().wasOk()) xml.writeTo (file);
}

//==============================================================================
// Guitars
void KaholProcessor::reloadGuitars()
{
    std::array<Guitar, numGuitars> fresh;
    for (int i = 0; i < numGuitars; ++i) fresh[(size_t) i].name = "GTR " + juce::String (i + 1);

    const auto file = dataFolder().getChildFile ("Guitars.xml");
    if (const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr)
        if (xml->hasTagName ("KAHOLGUITARS"))
            for (auto* entry : xml->getChildWithTagNameIterator ("GUITAR"))
            {
                const int i = entry->getIntAttribute ("index", -1);
                if (i < 0 || i >= numGuitars) continue;
                const auto name = entry->getStringAttribute ("name").trim();
                if (name.isNotEmpty()) fresh[(size_t) i].name = name.substring (0, 8);
                fresh[(size_t) i].input = juce::jlimit (0.0f, 1.0f, (float) entry->getDoubleAttribute ("input", (double) fresh[(size_t) i].input));
            }

    const juce::ScopedLock lock (irLock);
    guitars = fresh;
}

// Writes one guitar to the shared file and leaves the others as the file has them, so two instances do not undo each other.
void KaholProcessor::storeGuitar (int index, bool takeInputFromKnob)
{
    if (index < 0 || index >= numGuitars) return;
    Guitar mine;
    {
        const juce::ScopedLock lock (irLock);
        if (takeInputFromKnob) guitars[(size_t) index].input = fp[kahol::inGain]->load();
        mine = guitars[(size_t) index];
    }
    reloadGuitars();

    juce::XmlElement xml ("KAHOLGUITARS");
    xml.setAttribute ("version", 1);
    {
        const juce::ScopedLock lock (irLock);
        guitars[(size_t) index] = mine;
        for (int i = 0; i < numGuitars; ++i)
        {
            auto* entry = xml.createNewChildElement ("GUITAR");
            entry->setAttribute ("index", i);
            entry->setAttribute ("name", guitars[(size_t) i].name);
            entry->setAttribute ("input", (double) guitars[(size_t) i].input);
        }
    }
    const auto file = dataFolder().getChildFile ("Guitars.xml");
    if (file.getParentDirectory().createDirectory().wasOk()) xml.writeTo (file);
}

void KaholProcessor::setGuitar (int index)
{
    index = juce::jlimit (0, numGuitars - 1, index);
    if (index == guitar.load()) return;

    // an INPUT change that has not been written yet belongs to the guitar being put down
    if (guitarSettle > 0 || std::abs (fp[kahol::inGain]->load() - lastInput) > 1.0e-5f) { guitarSettle = 0; storeGuitar (guitar.load(), true); }
    reloadGuitars();

    float input;
    {
        const juce::ScopedLock lock (irLock);
        input = guitars[(size_t) index].input;
    }
    guitar.store (index);
    setParam (paramId (kahol::kFloats[kahol::inGain].key), input);
    lastInput = fp[kahol::inGain]->load();
}

juce::String KaholProcessor::getGuitarName (int index) const
{
    const juce::ScopedLock lock (irLock);
    return index >= 0 && index < numGuitars ? guitars[(size_t) index].name : juce::String();
}

void KaholProcessor::setGuitarName (int index, const juce::String& name)
{
    const auto clean = name.trim().substring (0, 8).trim();
    if (index < 0 || index >= numGuitars || clean.isEmpty()) return;

    {
        const juce::ScopedLock lock (irLock);
        guitars[(size_t) index].name = clean;
    }
    // the knob only speaks for the guitar that is selected
    const bool selected = index == guitar.load();
    if (selected) guitarSettle = 0;
    storeGuitar (index, selected);
}

void KaholProcessor::startMatch()
{
    matchPeak.store (0.0f);
    matchActive.store (true);
}

void KaholProcessor::cancelMatch()
{
    matchActive.store (false);
}

float KaholProcessor::getMatchPeakDb() const
{
    return juce::Decibels::gainToDecibels (matchPeak.load(), -100.0f);
}

bool KaholProcessor::finishMatch (float& inputDb)
{
    matchActive.store (false);
    const float peak = matchPeak.load();
    if (peak < 0.003f) return false;   // nothing but noise came in

    inputDb = juce::jlimit (-12.0f, 24.0f, matchTargetDb - juce::Decibels::gainToDecibels (peak));
    setParam (paramId (kahol::kFloats[kahol::inGain].key), (inputDb + 12.0f) / 36.0f);
    return true;
}

//==============================================================================
// Tuner
void KaholProcessor::setTuner (bool active, bool muteOutput)
{
    tunerMute.store (muteOutput);
    tunerActive.store (active);
}

float KaholProcessor::readTunerPitch()
{
    if (! tunerActive.load()) return 0.0f;
    float snapshot[tunerWindow];
    const int end = tunerWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < tunerWindow; ++i)
        snapshot[i] = tunerRing[(size_t) ((end - tunerWindow + i) & (tunerRingSize - 1))];
    return kahol::detectPitch (snapshot, tunerWindow, sr / (double) tunerStep);
}

void KaholProcessor::loadCabIR (const juce::File& file)
{
    if (! file.existsAsFile()) return;
    {
        const juce::ScopedLock lock (irLock);
        cabIrPath = file.getFullPathName();
    }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    if (! setCabIR (std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file))))
        clearCabIR();
}

// Reads the first channel of an IR, prepares it like the web page does (kahol::prepareCabIR) and hands it to the convolution,
// which resamples it to the session rate. Its own trimming and normalisation stay off: they left IRs about 11 dB too quiet.
bool KaholProcessor::setCabIR (std::unique_ptr<juce::AudioFormatReader> reader)
{
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0) return false;
    const double rate = reader->sampleRate;
    const int n = (int) std::min (reader->lengthInSamples, (juce::int64) (rate * 4.0));
    juce::AudioBuffer<float> raw ((int) reader->numChannels, n);
    reader->read (&raw, 0, n, 0, true, true);
    const auto ir = kahol::prepareCabIR (raw.getReadPointer (0), n, rate);
    juce::AudioBuffer<float> buf (1, (int) ir.size());
    buf.copyFrom (0, 0, ir.data(), (int) ir.size());
    cabConv.loadImpulseResponse (std::move (buf), rate, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    cabIrActive.store (true);
    return true;
}

juce::StringArray KaholProcessor::builtInIrNames()
{
    juce::StringArray names;
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const juce::String name (BinaryData::originalFilenames[i]);
        if (name.endsWithIgnoreCase (".wav")) names.add (name);
    }
    names.sort (true);
    return names;
}

void KaholProcessor::loadBuiltInIR (const juce::String& name)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (juce::String (BinaryData::originalFilenames[i]) != name) continue;
        int size = 0;
        if (const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
        {
            {
                const juce::ScopedLock lock (irLock);
                cabIrPath = "builtin:" + name;
            }
            juce::WavAudioFormat wav;
            setCabIR (std::unique_ptr<juce::AudioFormatReader> (wav.createReaderFor (new juce::MemoryInputStream (data, (size_t) size, false), true)));
        }
        return;
    }
}

void KaholProcessor::clearCabIR()
{
    cabIrActive.store (false);
    const juce::ScopedLock lock (irLock);
    cabIrPath.clear();
}

juce::String KaholProcessor::getCabIRName() const
{
    const juce::ScopedLock lock (irLock);
    if (cabIrPath.isEmpty()) return {};
    if (cabIrPath.startsWith ("builtin:")) return cabIrPath.substring (8);
    return juce::File (cabIrPath).getFileName();
}

void KaholProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock lock (irLock);
        state.setProperty ("cabIrPath", cabIrPath, nullptr);
    }
    {
        const auto p = readParams();
        state.setProperty ("pedalOrder", rowToText (p.pedals, kahol::kPedalKeys, kahol::NumPedals), nullptr);
        state.setProperty ("effectOrder", rowToText (p.effects, kahol::kEffectKeys, kahol::NumEffects), nullptr);
        state.setProperty ("pedalBoard", boardToText (p.board), nullptr);
    }
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("presetUser", isUserPreset(), nullptr);
    state.setProperty ("slot", activeSlot.load(), nullptr);
    state.setProperty ("bank", bank.load(), nullptr);
    state.setProperty ("guitar", guitar.load(), nullptr);
    state.setProperty ("uiTheme", uiTheme.load(), nullptr);
    state.setProperty ("normalLook", normalLook, nullptr);
    auto xml = state.createXml();
    if (xml == nullptr) return;
    for (int s = 0; s < numSets; ++s)
        if (side[s].valid)
        {
            Sound sound; sound.p = side[s].p; sound.name = side[s].name; sound.darkSide = s == 1; sound.ir = side[s].ir; sound.hasIr = side[s].hasIr;
            auto* e = new juce::XmlElement ("SIDE");
            e->addChildElement (soundToXml (sound).release());
            e->setAttribute ("side", s); e->setAttribute ("user", side[s].user ? 1 : 0);
            e->setAttribute ("presetIndex", side[s].preset); e->setAttribute ("slot", side[s].slot); e->setAttribute ("bank", side[s].bank);
            xml->addChildElement (e);
        }
    copyXmlToBinary (*xml, destData);
}

void KaholProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        for (int s = 0; s < numSets; ++s) side[s] = {};
        while (auto* e = xml->getChildByName ("SIDE"))
        {
            Sound sound;
            const int s = e->getIntAttribute ("side", -1);
            const auto* body = e->getChildByName ("KAHOLSOUND");
            if (s >= 0 && s < numSets && body != nullptr && soundFromXml (*body, sound))
            {
                auto& m = side[s];
                m.p = sound.p; m.name = sound.name; m.ir = sound.ir; m.hasIr = sound.hasIr; m.user = e->getIntAttribute ("user") != 0;
                m.preset = e->getIntAttribute ("presetIndex", -1); m.slot = e->getIntAttribute ("slot", -1);
                m.bank = juce::jlimit (0, numBanks - 1, e->getIntAttribute ("bank")); m.valid = true;
            }
            xml->removeChildElement (e, true);
        }
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.isValid() || ! state.hasType (apvts.state.getType())) return;

        {
            auto find = [&state] (const juce::String& id) { return state.getChildWithProperty ("id", id); };
            auto set = [&] (const char* key, float v) { juce::ValueTree t ("PARAM"); t.setProperty ("id", paramId (key), nullptr); t.setProperty ("value", v, nullptr); state.appendChild (t, nullptr); };
            const auto old = find (oldShimmerOn);
            const juce::String on = paramId (kahol::kBools[kahol::shimOn].key);
            if (old.isValid() && (float) old.getProperty ("value") > 0.5f && ! find (on).isValid())
            {
                set (kahol::kBools[kahol::shimOn].key, (float) find (paramId (kahol::kBools[kahol::roomOn].key)).getProperty ("value", 0.0f));
                set (kahol::kFloats[kahol::shimMix].key, (float) find (paramId (kahol::kFloats[kahol::roomMix].key)).getProperty ("value", 0.4f));
                set (kahol::kFloats[kahol::shimTone].key, (float) find (oldShimmerTone).getProperty ("value", 0.5f));
            }
        }
        apvts.replaceState (state);
        {
            auto p = readParams();
            rowFromText (state.getProperty ("pedalOrder").toString(), kahol::kPedalKeys, p.pedals, kahol::NumPedals);
            rowFromText (state.getProperty ("effectOrder").toString(), kahol::kEffectKeys, p.effects, kahol::NumEffects);
            p.board = state.hasProperty ("pedalBoard") ? boardFromText (state.getProperty ("pedalBoard").toString()) : kahol::kDefaultBoard;
            for (int i = 0; i < kahol::NumPedals; ++i) if (p.b[kahol::kPedalOn[i]]) p.board |= 1u << i;
            pedalRow.store (packRow (p.pedals, kahol::NumPedals));
            effectRow.store (packRow (p.effects, kahol::NumEffects));
            boardMask.store (p.board);
        }
        {
            const int index = (int) state.getProperty ("preset", -1);
            const bool known = index >= 0 && index < (int) kahol::presets().size();
            setCurrent (state.getProperty ("presetName", known ? juce::String (kahol::presets()[(size_t) index].name) : juce::String()).toString(),
                        (bool) state.getProperty ("presetUser", false), known ? index : -1,
                        juce::jlimit (-1, numSlots * numBanks - 1, (int) state.getProperty ("slot", -1)));
        }
        bank.store (juce::jlimit (0, numBanks - 1, (int) state.getProperty ("bank", 0)));

        // the session's own INPUT stands. The guitar it names only starts to follow the knob once the knob moves again.
        guitar.store (juce::jlimit (0, numGuitars - 1, (int) state.getProperty ("guitar", 0)));
        lastInput = fp[kahol::inGain]->load();
        guitarSettle = 0;
        uiTheme.store (juce::jlimit (0, 3, (int) state.getProperty ("uiTheme", 0)));
        normalLook = juce::jlimit (0, 2, (int) state.getProperty ("normalLook", uiTheme.load() == 3 ? 0 : uiTheme.load()));

        const auto irPath = state.getProperty ("cabIrPath", juce::String()).toString();
        if (irPath.startsWith ("builtin:")) loadBuiltInIR (irPath.substring (8));
        else if (juce::File (irPath).existsAsFile()) loadCabIR (juce::File (irPath));
        else clearCabIR();
    }
}

juce::AudioProcessorEditor* KaholProcessor::createEditor()
{
    return new KaholEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KaholProcessor();
}
