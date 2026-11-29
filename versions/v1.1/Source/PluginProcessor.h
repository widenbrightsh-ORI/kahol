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
    // Factory presets, the user's own saved sounds, and a board of eight quick slots.
    // The user's sounds and the board live in the user's application-data folder, so every instance and the standalone app share them.
    static constexpr int numSlots = 8;

    void applyPreset (int index);
    int getPresetIndex() const                              { return presetIndex.load(); }
    juce::String getPresetName() const;                     // name of the sound loaded last, factory or the user's own
    bool isUserPreset() const;

    juce::StringArray getUserPresetNames() const;
    bool saveUserPreset (const juce::String& name);         // the current sound, under this name
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);

    void reloadBoard();
    juce::String getSlotName (int slot) const;
    void loadSlot (int slot);
    void storeSlot (int slot);                              // the current sound goes into this slot
    int getActiveSlot() const                               { return activeSlot.load(); }

    //============================================================================== tuner
    void setTuner (bool active, bool muteOutput);
    float readTunerPitch();                                 // Hz, or 0 when no clear note is heard. Message thread only.

    void loadCabIR (const juce::File& file);
    void clearCabIR();
    juce::String getCabIRName() const;

    // Rebuilds the ROOM impulse response when its decay or type has changed. Safe to call from any thread.
    void refreshRoomIR (bool force);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inMeter { 0.0f }, outMeter { 0.0f };
    std::atomic<int> uiTheme { 0 };   // editor appearance: 0 follows the system, 1 light, 2 dark

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    kahol::Params readParams() const;

    struct Sound { kahol::Params p; juce::String name; bool user = false, valid = false; };
    static juce::File dataFolder();
    static juce::File presetFile (const juce::String& name);
    static std::unique_ptr<juce::XmlElement> soundToXml (const Sound& sound);
    static bool soundFromXml (const juce::XmlElement& xml, Sound& sound);
    static Sound factorySlot (int slot);
    void applySound (const kahol::Params& target, bool keepGate);
    void setCurrent (const juce::String& name, bool user, int factoryIndex, int slot);

    std::atomic<float>* fp[kahol::NF] {};
    std::atomic<float>* bp[kahol::NB] {};
    std::atomic<float>* ampParam = nullptr;

    kahol::Rig rig;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::dsp::Convolution roomConv, cabConv;
    kahol::Delay preL, preR;
    juce::AudioBuffer<float> work, wetBuf;

    double sr = 48000.0;
    int maxBlock = 512;
    bool roomActive = false, sumInputs = false, prepared = false;

    std::atomic<bool> cabIrActive { false };
    std::atomic<int> presetIndex { 0 }, activeSlot { -1 };
    juce::CriticalSection irLock;                           // guards the strings below, which the host may read from another thread
    juce::String cabIrPath, currentName;
    bool currentUser = false;
    std::array<Sound, numSlots> board;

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
