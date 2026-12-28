#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <map>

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
    // Changes the look. Crossing into or out of Dark Side keeps the sound you leave on that side and brings back the one
    // you last left on the other side (the first slot of its bank A the first time). Message thread only.
    void setLook (int theme);
    void toggleDarkSide()                                   { setLook (uiTheme.load() == 3 ? normalLook : 3); }
    juce::StringArray getUserPresetNames (int set = -1) const;   // -1: both sets
    bool saveUserPreset (const juce::String& name);         // the current sound, under this name
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    bool exportUserPresets (const juce::File& file);         // all of the user's own sounds in one file
    int importUserPresets (const juce::File& file);          // adds the sounds in such a file, -1 when it is not one

    // Ori's own factory editing (hidden, no menu): the current factory sound is overwritten with what is playing now, or put back.
    // The new versions live in FactoryOverrides.xml in the data folder and stand in for the built-in ones everywhere.
    // Both return the sound's name, or an empty string when the sound playing is not a factory sound.
    juce::String overwriteFactorySound();
    juce::String restoreFactorySound();
    int currentFactoryIndex() const;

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
    static constexpr float matchTargetDb = -2.0f;           // where the hardest strum should peak after INPUT (just under the red on the meter)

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

    //============================================================================== order of the chain
    // The order of the pedals and of the effects, and which pedals the board shows. All of it belongs to the sound.
    kahol::Params getChain() const;                         // the sound playing now; pedals, effects and board are the fields to change
    void setChain (const kahol::Params& p);                 // takes over those three. A pedal that is on is always shown. Message thread only.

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
    bool setCabIR (std::unique_ptr<juce::AudioFormatReader> reader);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inMeter { 0.0f }, outMeter { 0.0f };
    static bool getMotion();                                // moving graphics: a setting of this computer, kept in a file, not part of a sound or a session
    static void setMotion (bool on);
    std::atomic<int> uiTheme { 0 };   // editor appearance: 0 follows the system, 1 light, 2 dark, 3 Dark Side

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void processRoom (const kahol::Params& p, float* L, float* R, int n);
    static juce::uint64 packChain (const kahol::Params& p);
    static void unpackChain (juce::uint64 packed, kahol::Params& p);
    kahol::Params readParams() const;

    // ir is the cabinet IR the sound plays through ("builtin:<file>", a file path, or empty for the amp's own cabinet).
    // hasIr is false for files saved before sounds carried their cabinet: those leave the current cabinet as it is.
    struct Sound { kahol::Params p; juce::String name, ir; bool user = false, valid = false, darkSide = false, hasIr = true; };
    struct Guitar { juce::String name; float input = kahol::kFloats[kahol::inGain].def; };
    static juce::File dataFolder();
    static juce::File presetFile (const juce::String& name);
    static std::unique_ptr<juce::XmlElement> soundToXml (const Sound& sound);
    static bool soundFromXml (const juce::XmlElement& xml, Sound& sound);
    Sound factorySlot (int slot) const;
    Sound factorySound (int index) const;                   // the built-in sound, or Ori's version of it
    void loadFactoryOverrides();
    void writeFactoryOverrides() const;
    std::map<juce::String, Sound> factoryOverrides;
    void applySound (const kahol::Params& target);
    void applySound (const Sound& sound);         // the parameters and the cabinet
    void applyCab (const juce::String& ir);
    juce::String getCabIRPath() const;
    void setParam (const juce::String& id, float value);
    void storeGuitar (int index, bool takeInputFromKnob);
    void setCurrent (const juce::String& name, bool user, int factoryIndex, int slot);

    // the sound each side was left with: 0 the normal looks, 1 Dark Side
    struct SideMemory { kahol::Params p; juce::String name, ir; bool hasIr = true; bool user = false, valid = false; int preset = -1, slot = -1, bank = 0; };
    SideMemory side[numSets];
    int normalLook = 0;   // the look to go back to when leaving Dark Side

    std::atomic<float>* fp[kahol::NF] {};
    std::atomic<float>* bp[kahol::NB] {};
    std::atomic<float>* ampParam = nullptr;
    std::atomic<juce::uint64> chain { packChain (kahol::Params()) };
    std::atomic<unsigned> boardMask { kahol::kDefaultBoard };

    kahol::Rig rig;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::dsp::Convolution roomConv, cabConv;
    kahol::Delay preL, preR;
    // ROOM's SHIMMER: its own octave-up reverb, layered over the room
    kahol::Shimmer shimmer;
    float shimMix = 0.0f;
    bool shimActive = false;
    void resetShimmer() { shimmer.clear(); shimActive = false; }
    juce::AudioBuffer<float> work, wetBuf, shimBuf;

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
