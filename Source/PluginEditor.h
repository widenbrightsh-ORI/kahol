#pragma once

#include "PluginProcessor.h"

class KaholEditor final : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit KaholEditor (KaholProcessor&);
    ~KaholEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool keyPressed (const juce::KeyPress&) override;

    // For the standalone window: keys that arrive there, and the entries of its menu bar.
    bool handleShortcut (const juce::KeyPress&);
    void showGuide();
    void matchInputLevel();
    void renameGuitar();
    void refresh();

    static constexpr int baseWidth = 1120, baseHeight = 824;

private:
    void timerCallback() override;

    class Content;
    std::unique_ptr<juce::LookAndFeel> look;
    std::unique_ptr<Content> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaholEditor)
};
