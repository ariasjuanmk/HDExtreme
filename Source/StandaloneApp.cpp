// Programa independiente (standalone) con arranque automático para el POD:
// abre las entradas MIDI, no silencia la entrada de guitarra y, la primera vez,
// busca el ASIO de Line 6 y lo deja en 48 kHz / 128 muestras.

#include <juce_audio_plugin_client/juce_audio_plugin_client.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "AudioSetup.h"

using namespace juce;

class HDXStandaloneApp : public JUCEApplication
{
public:
    HDXStandaloneApp()
    {
        PropertiesFile::Options options;
        options.applicationName     = "HD Extreme";
        options.filenameSuffix      = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.folderName          = "HD Extreme";
        appProperties.setStorageParameters (options);
    }

    const String getApplicationName() override    { return "HD Extreme"; }
    const String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override    { return false; }

    void initialise (const String&) override
    {
        auto* settings = appProperties.getUserSettings();
        const bool firstRun = ! settings->containsKey ("audioSetup");

        auto holder = std::make_unique<StandalonePluginHolder> (settings, false, String{}, nullptr,
                                                                Array<StandalonePluginHolder::PluginInOuts>{},
                                                                true /* abrir entradas MIDI automáticamente */);
        auto* h = holder.get();
        window = std::make_unique<StandaloneFilterWindow> (getApplicationName(), Colour (0xff1b1816), std::move (holder));

        // La guitarra entra por la misma placa por la que sale el sonido: no silenciar la entrada.
        h->getMuteInputValue().setValue (false);

        if (firstRun)
            AudioSetup::applyRecommended (h->deviceManager);
        h->saveAudioDeviceState();

        window->setVisible (true);
    }

    void shutdown() override
    {
        if (window != nullptr)
            if (auto* h = window->getPluginHolder())
                h->savePluginState();
        window = nullptr;
        appProperties.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr)
            if (auto* h = window->getPluginHolder())
                h->savePluginState();
        quit();
    }

private:
    ApplicationProperties appProperties;
    std::unique_ptr<StandaloneFilterWindow> window;
};

JUCEApplicationBase* juce_CreateApplication() { return new HDXStandaloneApp(); }

#endif
