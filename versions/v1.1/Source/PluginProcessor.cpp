#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String prettyName (const char* key)
{
    static const std::pair<const char*, const char*> groups[] = {
        { "in", "Input" }, { "out", "Output" }, { "lift", "Lift" }, { "sweep", "Sweep" }, { "amber", "Amber" }, { "duo", "Duo" },
        { "slap", "Slap" }, { "glass", "Glass" }, { "head", "Headroom" }, { "edge", "Edge" }, { "stack", "Stack" }, { "trio", "Trio" }, { "amp", "Amp" },
        { "cab", "Mic" }, { "comp", "Squeeze" }, { "trem", "Sway" }, { "spring", "Spring" }, { "echo", "Echo" }, { "room", "Room" }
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
        juce::ParameterID { "amp_sel", 1 }, "Amp", juce::StringArray { "GLASS", "HEADROOM", "EDGE", "TRIO", "STACK" }, first.amp));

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
    reloadBoard();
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

        rig.processBack (mono, L, R, n);

        // ROOM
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
    const auto left = kahol::roomIR (sr, decay, hall, 11), right = kahol::roomIR (sr, decay, hall, 23);
    juce::AudioBuffer<float> ir (2, (int) left.size());
    ir.copyFrom (0, 0, left.data(), (int) left.size());
    ir.copyFrom (1, 0, right.data(), (int) right.size());
    roomConv.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    roomKeyLoaded = roomKeyPending = key;
}

void KaholProcessor::timerCallback()
{
    refreshRoomIR (false);
}

//==============================================================================
// Sounds
void KaholProcessor::applySound (const kahol::Params& target, bool keepGate)
{
    // INPUT and OUTPUT belong to the guitar and the room, not to a sound. A factory preset leaves the GATE alone as well.
    const auto current = readParams();
    auto p = target;
    p.f[kahol::inGain] = current.f[kahol::inGain];
    p.f[kahol::outMaster] = current.f[kahol::outMaster];
    if (keepGate) p.f[kahol::inGate] = current.f[kahol::inGate];

    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* param = apvts.getParameter (id))
        {
            const float normalised = param->convertTo0to1 (value);
            if (std::abs (param->getValue() - normalised) < 1.0e-6f) return;
            param->beginChangeGesture();
            param->setValueNotifyingHost (normalised);
            param->endChangeGesture();
        }
    };
    for (int i = 0; i < kahol::NF; ++i) set (paramId (kahol::kFloats[i].key), p.f[i]);
    for (int i = 0; i < kahol::NB; ++i) set (paramId (kahol::kBools[i].key), p.b[i] ? 1.0f : 0.0f);
    set ("amp_sel", (float) p.amp);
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

    applySound (kahol::applyPreset (list[(size_t) index], kahol::Params()), true);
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

std::unique_ptr<juce::XmlElement> KaholProcessor::soundToXml (const Sound& sound)
{
    auto xml = std::make_unique<juce::XmlElement> ("KAHOLSOUND");
    xml->setAttribute ("version", 1);
    xml->setAttribute ("name", sound.name);
    xml->setAttribute ("amp", kahol::kAmpKeys[juce::jlimit (0, kahol::NumAmps - 1, sound.p.amp)]);
    for (int i = 0; i < kahol::NF; ++i) xml->setAttribute (paramId (kahol::kFloats[i].key), (double) sound.p.f[i]);
    for (int i = 0; i < kahol::NB; ++i) xml->setAttribute (paramId (kahol::kBools[i].key), sound.p.b[i] ? 1 : 0);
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
    sound.user = true;
    sound.valid = true;
    return true;
}

juce::StringArray KaholProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : dataFolder().getChildFile ("Presets").findChildFiles (juce::File::findFiles, false, "*.kahol"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool KaholProcessor::saveUserPreset (const juce::String& name)
{
    const auto file = presetFile (name);
    if (file == juce::File() || ! file.getParentDirectory().createDirectory().wasOk()) return false;

    Sound sound;
    sound.p = readParams();
    sound.name = file.getFileNameWithoutExtension();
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

    applySound (sound.p, false);
    setCurrent (file.getFileNameWithoutExtension(), true, -1, -1);
    return true;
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
KaholProcessor::Sound KaholProcessor::factorySlot (int slot)
{
    // a fresh board runs from clean to heavy, so there is something useful under every button from the start
    static const char* const order[numSlots] = { "Glass Clean", "Trio Wide", "Edge Rhythm", "Slow Burn Lead", "Stack Crunch", "Wall of Rhythm", "Hot Rod Lead", "Drift" };
    Sound sound;
    for (const auto& pr : kahol::presets())
        if (juce::String (pr.name) == order[juce::jlimit (0, numSlots - 1, slot)])
        {
            sound.p = kahol::applyPreset (pr, kahol::Params());
            sound.name = pr.name;
            sound.valid = true;
        }
    return sound;
}

void KaholProcessor::reloadBoard()
{
    std::array<Sound, numSlots> fresh;
    for (int i = 0; i < numSlots; ++i) fresh[(size_t) i] = factorySlot (i);

    const auto file = dataFolder().getChildFile ("Board.xml");
    if (const auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr)
        if (xml->hasTagName ("KAHOLBOARD"))
            for (auto* slot : xml->getChildWithTagNameIterator ("SLOT"))
            {
                const int i = slot->getIntAttribute ("index", -1);
                Sound sound;
                if (i >= 0 && i < numSlots && slot->getFirstChildElement() != nullptr && soundFromXml (*slot->getFirstChildElement(), sound))
                    fresh[(size_t) i] = sound;
            }

    const juce::ScopedLock lock (irLock);
    board = fresh;
}

juce::String KaholProcessor::getSlotName (int slot) const
{
    const juce::ScopedLock lock (irLock);
    return slot >= 0 && slot < numSlots ? board[(size_t) slot].name : juce::String();
}

void KaholProcessor::loadSlot (int slot)
{
    if (slot < 0 || slot >= numSlots) return;
    Sound sound;
    {
        const juce::ScopedLock lock (irLock);
        sound = board[(size_t) slot];
    }
    if (! sound.valid) return;

    int factoryIndex = -1;
    if (! sound.user)
    {
        const auto& list = kahol::presets();
        for (int i = 0; i < (int) list.size(); ++i)
            if (sound.name == list[(size_t) i].name) factoryIndex = i;
    }
    applySound (sound.p, ! sound.user);
    setCurrent (sound.name, sound.user && presetFile (sound.name).existsAsFile(), factoryIndex, slot);
}

void KaholProcessor::storeSlot (int slot)
{
    if (slot < 0 || slot >= numSlots) return;

    Sound sound;
    sound.p = readParams();
    sound.name = getPresetName();
    if (sound.name.isEmpty()) sound.name = "Sound " + juce::String (slot + 1);
    sound.user = true;
    sound.valid = true;

    juce::XmlElement xml ("KAHOLBOARD");
    xml.setAttribute ("version", 1);
    {
        const juce::ScopedLock lock (irLock);
        board[(size_t) slot] = sound;
        for (int i = 0; i < numSlots; ++i)
            if (board[(size_t) i].user && board[(size_t) i].valid)
            {
                auto* entry = xml.createNewChildElement ("SLOT");
                entry->setAttribute ("index", i);
                entry->addChildElement (soundToXml (board[(size_t) i]).release());
            }
    }
    const auto file = dataFolder().getChildFile ("Board.xml");
    if (file.getParentDirectory().createDirectory().wasOk()) xml.writeTo (file);
    activeSlot.store (slot);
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
    cabConv.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0, juce::dsp::Convolution::Normalise::yes);
    cabIrActive.store (true);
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
    return cabIrPath.isEmpty() ? juce::String() : juce::File (cabIrPath).getFileName();
}

void KaholProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock lock (irLock);
        state.setProperty ("cabIrPath", cabIrPath, nullptr);
    }
    state.setProperty ("preset", presetIndex.load(), nullptr);
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("presetUser", isUserPreset(), nullptr);
    state.setProperty ("slot", activeSlot.load(), nullptr);
    state.setProperty ("uiTheme", uiTheme.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void KaholProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto state = juce::ValueTree::fromXml (*xml);
        if (! state.isValid() || ! state.hasType (apvts.state.getType())) return;

        apvts.replaceState (state);
        {
            const int index = (int) state.getProperty ("preset", -1);
            const bool known = index >= 0 && index < (int) kahol::presets().size();
            setCurrent (state.getProperty ("presetName", known ? juce::String (kahol::presets()[(size_t) index].name) : juce::String()).toString(),
                        (bool) state.getProperty ("presetUser", false), known ? index : -1,
                        juce::jlimit (-1, numSlots - 1, (int) state.getProperty ("slot", -1)));
        }
        uiTheme.store (juce::jlimit (0, 2, (int) state.getProperty ("uiTheme", 0)));

        const juce::File ir (state.getProperty ("cabIrPath", juce::String()).toString());
        if (ir.existsAsFile()) loadCabIR (ir); else clearCabIR();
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
