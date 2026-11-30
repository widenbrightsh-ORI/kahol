#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>

#include "KaholDSP.h"

class KaholProcessor final : public juce::AudioProcessor,
                             private juce::Timer
{
public:
    KaholProcessor();
    ~KaholProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }

    const juce::String getName() const override             { return "KAHOL"; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 4.0; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    static juce::String paramId (const char* key)           { return juce::String (key).replaceCharacter ('.', '_'); }

    //============================================================================== sounds
    // Factory presets, the user's own saved sounds, and a board of quick slots: two banks of eight.
    // The user's sounds, the board and the guitars live in the user's application-data folder, so every instance and the standalone app share them.
    static constexpr int numSlots = 8, numBanks = 2, numGuitars = 3;

    void applyPreset (int index);
    int getPresetIndex() const                              { return presetIndex.load(); }
    juce::String getPresetName() const;                     // name of the sound loaded last, factory or the user's own
    bool isUserPreset() const;

    // Sounds and the board come in two sets: the normal looks and Dark Side. The set that shows follows the look.
    static constexpr int numSets = 2;
    int getSoundSet() const                                 { return uiTheme.load() == 3 ? 1 : 0; }
    juce::StringArray getUserPresetNames (int set = -1) const;   // -1: both sets
    bool saveUserPreset (const juce::String& name);         // the current sound, under this name
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    bool exportUserPresets (const juce::File& file);         // all of the user's own sounds in one file
    int importUserPresets (const juce::File& file);          // adds the sounds in such a file, -1 when it is not one

    void reloadBoard();
    int getBank() const                                     { return bank.load(); }
    void setBank (int index);                               // 0 is A, 1 is B
    juce::String getSlotName (int slot) const;              // slots count from 0 within the bank that is showing
    void loadSlot (int slot);
    void storeSlot (int slot);                              // the current sound goes into this slot
    int getActiveSlot() const;                              // -1 when the sound playing is not on the bank that is showing

    //============================================================================== guitars
    // Each guitar keeps its own INPUT, so the amps break up at the same picking strength whichever one is plugged in.
    // Loading a sound never touches it.
    static constexpr float matchTargetDb = -8.0f;           // where the hardest strum should peak after INPUT

    int getGuitar() const                                   { return guitar.load(); }
    void setGuitar (int index);
    juce::String getGuitarName (int index) const;
    void setGuitarName (int index, const juce::String& name);
    void reloadGuitars();

    void startMatch();                                      // listens to the raw input
    void cancelMatch();
    float getMatchPeakDb() const;                           // loudest input heard since startMatch, dBFS
    bool finishMatch (float& inputDb);                      // sets INPUT from that peak. False when nothing was heard.

    void setAmp (int amp);

    //============================================================================== tuner
    void setTuner (bool active, bool muteOutput);
    float readTunerPitch();                                 // Hz, or 0 when no clear note is heard. Message thread only.

    void loadCabIR (const juce::File& file);
    void clearCabIR();
    static juce::StringArray builtInIrNames();              // the cabinet impulse responses built into the plugin
    void loadBuiltInIR (const juce::String& name);
    juce::String getCabIRName() const;

    // Rebuilds the ROOM impulse response when its decay or type has changed. Safe to call from any thread.
    void refreshRoomIR (bool force);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inMeter { 0.0f }, outMeter { 0.0f };
    std::atomic<int> uiTheme { 0 };   // editor appearance: 0 follows the system, 1 light, 2 dark, 3 Dark Side

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    kahol::Params readParams() const;

    struct Sound { kahol::Params p; juce::String name; bool user = false, valid = false, darkSide = false; };
    struct Guitar { juce::String name; float input = kahol::kFloats[kahol::inGain].def; };
    static juce::File dataFolder();
    static juce::File presetFile (const juce::String& name);
    static std::unique_ptr<juce::XmlElement> soundToXml (const Sound& sound);
    static bool soundFromXml (const juce::XmlElement& xml, Sound& sound);
    static Sound factorySlot (int slot);
    void applySound (const kahol::Params& target, bool keepGate);
    void setParam (const juce::String& id, float value);
    void storeGuitar (int index, bool takeInputFromKnob);
    void setCurrent (const juce::String& name, bool user, int factoryIndex, int slot);

    std::atomic<float>* fp[kahol::NF] {};
    std::atomic<float>* bp[kahol::NB] {};
    std::atomic<float>* ampParam = nullptr;

    kahol::Rig rig;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::dsp::Convolution roomConv, cabConv;
    kahol::Delay preL, preR;
    // ROOM's SHIMMER loop: octave-up shifters, filters and the one-block queue that carries the tail back into the reverb
    kahol::OctaveUp shimUp[2];
    kahol::Biquad shimHP[2], shimLP[2];
    std::vector<float> shimQueue[2];
    int shimRead = 0, shimWrite = 0;
    float shimMix = 0.0f;
    void resetShimmer()
    {
        for (int c = 0; c < 2; ++c) { shimUp[c].clear(); shimHP[c].reset(); shimLP[c].reset(); std::fill (shimQueue[c].begin(), shimQueue[c].end(), 0.0f); }
        shimRead = shimWrite = 0;
    }
    juce::AudioBuffer<float> work, wetBuf;

    double sr = 48000.0;
    int maxBlock = 512;
    bool roomActive = false, sumInputs = false, prepared = false;

    std::atomic<bool> cabIrActive { false };
    std::atomic<int> presetIndex { 0 }, activeSlot { -1 }, bank { 0 }, guitar { 0 };
    juce::CriticalSection irLock;                           // guards the strings below, which the host may read from another thread
    juce::String cabIrPath, currentName;
    bool currentUser = false;
    std::array<Sound, numSlots * numBanks * numSets> board;   // normal banks A and B, then Dark Side A and B
    std::array<Guitar, numGuitars> guitars;
    float lastInput = -1.0f;                                // INPUT as the timer last saw it
    int guitarSettle = 0;                                   // timer ticks until a moved INPUT is written to its guitar
    std::atomic<bool> matchActive { false };
    std::atomic<float> matchPeak { 0.0f };

    // tuner: the audio thread keeps the latest input in a ring, the editor reads a snapshot of it
    static constexpr int tunerWindow = 4096, tunerRingSize = 8192;
    std::array<float, tunerRingSize> tunerRing {};
    std::atomic<int> tunerWrite { 0 };
    std::atomic<bool> tunerActive { false }, tunerMute { true };
    int tunerStep = 1, tunerPhase = 0;
    float tunerGain = 1.0f, tunerSlew = 0.01f;
    int roomKeyLoaded = -1, roomKeyPending = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaholProcessor)
};
