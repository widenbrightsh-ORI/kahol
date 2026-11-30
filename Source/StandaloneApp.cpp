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
                          private juce::MenuBarModel,
                          private juce::ApplicationCommandTarget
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

        // the shortcuts that use Cmd (Ctrl on Windows) are menu commands, so the menu shows them next to their entries
        commands.registerAllCommandsForTarget (this);
        commands.setFirstCommandTarget (this);
        addKeyListener (commands.getKeyMappings());
        addKeyListener (&plainKeys);

       #if JUCE_MAC
        appMenu.addCommandItem (&commands, cmdAudio);
        juce::MenuBarModel::setMacMainMenu (this, &appMenu);
       #else
        setMenuBar (this);
       #endif
    }

    ~KaholWindow() override
    {
        removeKeyListener (&plainKeys);
        removeKeyListener (commands.getKeyMappings());
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
       #else
        setMenuBar (nullptr);
       #endif
    }

private:
    enum { settingsItem = 1, saveItem = 2, loadItem = 3, resetItem = 4 };   // the numbers JUCE's window uses for the same actions
    enum { ampItem = 100, guitarItem = 200, matchItem = 210, renameItem = 211, themeItem = 300, guideItem = 400 };
    enum Command { cmdBankA = 0x4b01, cmdBankB, cmdAudio };

    KaholProcessor* kahol() const        { return dynamic_cast<KaholProcessor*> (const_cast<KaholWindow*> (this)->getAudioProcessor()); }
    KaholEditor* editor() const
    {
        if (auto* processor = const_cast<KaholWindow*> (this)->getAudioProcessor())
            return dynamic_cast<KaholEditor*> (processor->getActiveEditor());
        return nullptr;
    }

    //========================================================================== menu bar
    juce::StringArray getMenuBarNames() override { return { "Sound", "Amp", "Guitar", "View", "Help" }; }

    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu menu;
        auto* processor = kahol();
        if (index == 0)
        {
           #if ! JUCE_MAC
            menu.addCommandItem (&commands, cmdAudio);
            menu.addSeparator();
           #endif
            menu.addCommandItem (&commands, cmdBankA);
            menu.addCommandItem (&commands, cmdBankB);
            menu.addSeparator();
            menu.addItem (saveItem, "Save Current State...");
            menu.addItem (loadItem, "Load a Saved State...");
            menu.addSeparator();
            menu.addItem (resetItem, "Reset to Default State");
        }
        else if (index == 1)
        {
            // the letter after each name is its key
            static const struct { const char* text; int amp; } amps[] = {
                { "GLASS   (G)", kahol::Glass }, { "HEADROOM   (H)", kahol::Head }, { "EDGE   (E)", kahol::Edge }, { "STACK   (S)", kahol::Stack }, { "TRIO   (T)", kahol::Trio },
                { "STACK HIGH GAIN   (S)", kahol::HiStack }, { "RAZOR   (R)", kahol::Razor }, { "IRON   (I)", kahol::Iron }, { "VELVET   (V)", kahol::Velvet }, { "BLEND   (B)", kahol::Blend } };
            const int current = processor != nullptr ? juce::roundToInt (processor->apvts.getRawParameterValue ("amp_sel")->load()) : -1;
            for (const auto& a : amps)
            {
                if (a.amp == kahol::HiStack) menu.addSeparator();   // the Dark Side amps
                menu.addItem (ampItem + a.amp, a.text, true, a.amp == current);
            }
        }
        else if (index == 2 && processor != nullptr)
        {
            for (int i = 0; i < KaholProcessor::numGuitars; ++i)
                menu.addItem (guitarItem + i, processor->getGuitarName (i), true, i == processor->getGuitar());
            menu.addSeparator();
            menu.addItem (matchItem, "Match Input Level");
            menu.addItem (renameItem, "Rename...");
            menu.addSeparator();
            menu.addItem (-1, "Key 0 takes the next guitar", false);
        }
        else if (index == 3 && processor != nullptr)
        {
            static const char* const names[4] = { "Follow the System", "Light", "Dark", "Dark Side" };
            for (int i = 0; i < 4; ++i) menu.addItem (themeItem + i, names[i], true, i == processor->uiTheme.load());
        }
        else if (index == 4)
        {
            menu.addItem (guideItem, "KAHOL Guide");
        }
        return menu;
    }

    void menuItemSelected (int itemId, int) override
    {
        auto* processor = kahol();
        if (itemId >= saveItem && itemId <= resetItem) handleMenuResult (itemId);
        else if (processor == nullptr) return;
        else if (itemId >= ampItem && itemId < ampItem + kahol::NumAmps) processor->setAmp (itemId - ampItem);
        else if (itemId >= guitarItem && itemId < guitarItem + KaholProcessor::numGuitars) processor->setGuitar (itemId - guitarItem);
        else if (itemId >= themeItem && itemId < themeItem + 4) processor->setLook (itemId - themeItem);
        else if (auto* ed = editor())
        {
            if (itemId == matchItem) ed->matchInputLevel();
            else if (itemId == renameItem) ed->renameGuitar();
            else if (itemId == guideItem) ed->showGuide();
        }
        if (auto* ed = editor()) ed->refresh();
    }

    //========================================================================== commands with a Cmd shortcut
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }

    void getAllCommands (juce::Array<juce::CommandID>& list) override
    {
        list.add (cmdBankA); list.add (cmdBankB); list.add (cmdAudio);
    }

    void getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info) override
    {
        if (id == cmdBankA)      { info.setInfo ("Bank A", "Shows the first eight sounds of the board", "Sound", 0); info.addDefaultKeypress ('1', juce::ModifierKeys::commandModifier); }
        else if (id == cmdBankB) { info.setInfo ("Bank B", "Shows the second eight sounds of the board", "Sound", 0); info.addDefaultKeypress ('2', juce::ModifierKeys::commandModifier); }
        else if (id == cmdAudio) { info.setInfo ("Audio/MIDI Settings...", "Chooses the audio interface", "Sound", 0); info.addDefaultKeypress (',', juce::ModifierKeys::commandModifier); }
    }

    bool perform (const InvocationInfo& info) override
    {
        if (info.commandID == cmdAudio) { handleMenuResult (settingsItem); return true; }
        if (info.commandID != cmdBankA && info.commandID != cmdBankB) return false;
        if (auto* processor = kahol()) processor->setBank (info.commandID == cmdBankA ? 0 : 1);
        if (auto* ed = editor()) ed->refresh();
        return true;
    }

    // Plain keys (the board's numbers, the amps' letters) reach the editor even when no control inside it has the keyboard.
    struct PlainKeys final : public juce::KeyListener
    {
        explicit PlainKeys (KaholWindow& w) : window (w) {}

        bool keyPressed (const juce::KeyPress& key, juce::Component*) override
        {
            if (key.getModifiers().isCommandDown()) return false;   // those belong to the commands above
            if (auto* ed = window.editor()) return ed->handleShortcut (key);
            return false;
        }

        KaholWindow& window;
    };

    juce::ApplicationCommandManager commands;
    PlainKeys plainKeys { *this };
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
