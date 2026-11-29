// The standalone app. JUCE's stock window draws its own title bar; this one uses the system's window frame,
// so on a Mac it gets the rounded corners, the traffic lights and the menu bar of any other Mac app.
#include <juce_core/system/juce_TargetPlatform.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

#include <juce_audio_plugin_client/juce_audio_plugin_client.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "PluginEditor.h"

namespace
{
// Colours for the few stock JUCE surfaces the app still shows (the audio settings sheet), matched to the editor.
juce::LookAndFeel_V4::ColourScheme appColours (bool dark)
{
    using juce::Colour;
    return dark ? juce::LookAndFeel_V4::ColourScheme { Colour (0xff000000), Colour (0xff1d1d1f), Colour (0xff1d1d1f), Colour (0xff424245), Colour (0xfff5f5f7),
                                                       Colour (0xff3d9eff), Colour (0xff001a36), Colour (0xff3d9eff), Colour (0xfff5f5f7) }
                : juce::LookAndFeel_V4::ColourScheme { Colour (0xfff5f5f7), Colour (0xffffffff), Colour (0xffffffff), Colour (0xffd2d2d7), Colour (0xff1d1d1f),
                                                       Colour (0xff0066d6), Colour (0xffffffff), Colour (0xff0066d6), Colour (0xff1d1d1f) };
}

class KaholWindow final : public juce::StandaloneFilterWindow,
                          private juce::MenuBarModel
{
public:
    KaholWindow (const juce::String& title, juce::Colour background, std::unique_ptr<juce::StandalonePluginHolder> holder)
        : StandaloneFilterWindow (title, background, std::move (holder))
    {
        // swap JUCE's drawn title bar for the system's, keeping the editor at the size it asked for
        const auto contentSize = getContentComponent() != nullptr ? getContentComponent()->getBounds() : juce::Rectangle<int>();
        const auto corner = getPosition();
        setUsingNativeTitleBar (true);
        if (! contentSize.isEmpty()) setContentComponentSize (contentSize.getWidth(), contentSize.getHeight());
        setTopLeftPosition (corner);

       #if JUCE_MAC
        appMenu.addItem (settingsItem, "Audio/MIDI Settings...");
        juce::MenuBarModel::setMacMainMenu (this, &appMenu);
       #else
        setMenuBar (this);
       #endif
        addKeyListener (&numberKeys);
    }

    ~KaholWindow() override
    {
        removeKeyListener (&numberKeys);
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
       #else
        setMenuBar (nullptr);
       #endif
    }

private:
    enum { settingsItem = 1, saveItem = 2, loadItem = 3, resetItem = 4 };   // the numbers JUCE's window uses for the same actions

    juce::StringArray getMenuBarNames() override { return { "Sound" }; }

    juce::PopupMenu getMenuForIndex (int, const juce::String&) override
    {
        juce::PopupMenu menu;
       #if ! JUCE_MAC
        menu.addItem (settingsItem, "Audio/MIDI Settings...");
        menu.addSeparator();
       #endif
        menu.addItem (saveItem, "Save Current State...");
        menu.addItem (loadItem, "Load a Saved State...");
        menu.addSeparator();
        menu.addItem (resetItem, "Reset to Default State");
        return menu;
    }

    void menuItemSelected (int itemId, int) override { handleMenuResult (itemId); }

    // Number keys reach the board even when no control inside the editor has the keyboard.
    struct NumberKeys final : public juce::KeyListener
    {
        explicit NumberKeys (KaholWindow& w) : window (w) {}

        bool keyPressed (const juce::KeyPress& key, juce::Component*) override
        {
            if (auto* processor = window.getAudioProcessor())
                if (auto* editor = dynamic_cast<KaholEditor*> (processor->getActiveEditor()))
                    return editor->pressSlotKey (key);
            return false;
        }

        KaholWindow& window;
    };

    NumberKeys numberKeys { *this };
    juce::PopupMenu appMenu;
};

class KaholApp final : public juce::JUCEApplication,
                       private juce::DarkModeSettingListener
{
public:
    KaholApp()
    {
        juce::PropertiesFile::Options options;
        options.applicationName     = juce::CharPointer_UTF8 (JucePlugin_Name);
        options.filenameSuffix      = ".settings";
        options.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        options.folderName          = "~/.config";
       #else
        options.folderName          = "";
       #endif
        appProperties.setStorageParameters (options);
    }

    const juce::String getApplicationName() override            { return juce::CharPointer_UTF8 (JucePlugin_Name); }
    const juce::String getApplicationVersion() override         { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override                  { return true; }
    void anotherInstanceStarted (const juce::String&) override  {}

    void initialise (const juce::String&) override
    {
        darkModeSettingChanged();
        juce::LookAndFeel::setDefaultLookAndFeel (&appLook);
        juce::Desktop::getInstance().addDarkModeSettingListener (this);

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            holderWithoutWindow = createHolder();
            return;
        }
        window = std::make_unique<KaholWindow> (getApplicationName(), appLook.findColour (juce::ResizableWindow::backgroundColourId), createHolder());
        window->setVisible (true);
    }

    void shutdown() override
    {
        juce::Desktop::getInstance().removeDarkModeSettingListener (this);
        holderWithoutWindow = nullptr;
        window = nullptr;
        appProperties.saveIfNeeded();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (holderWithoutWindow != nullptr) holderWithoutWindow->savePluginState();
        if (window != nullptr) window->pluginHolder->savePluginState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay (100, []
            {
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

private:
    std::unique_ptr<juce::StandalonePluginHolder> createHolder()
    {
        return std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false, juce::String(), nullptr,
                                                               juce::Array<juce::StandalonePluginHolder::PluginInOuts>(), false);
    }

    void darkModeSettingChanged() override
    {
        appLook.setColourScheme (appColours (juce::Desktop::getInstance().isDarkModeActive()));
        if (window != nullptr)
        {
            window->setBackgroundColour (appLook.findColour (juce::ResizableWindow::backgroundColourId));
            window->sendLookAndFeelChange();
        }
    }

    juce::ApplicationProperties appProperties;
    juce::LookAndFeel_V4 appLook;
    std::unique_ptr<KaholWindow> window;
    std::unique_ptr<juce::StandalonePluginHolder> holderWithoutWindow;
};
} // namespace

JUCE_CREATE_APPLICATION_DEFINE (KaholApp)

#endif
