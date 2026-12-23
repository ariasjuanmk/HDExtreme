#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "Engine.h"
#include "Library.h"
#include "Switches.h"
#include "Tone3000.h"

// El "cerebro": sirve igual como programa (standalone) y como VST3 en Reaper/Cubase.
class HDXProcessor : public juce::AudioProcessor,
                      public juce::ChangeBroadcaster,
                      private juce::Timer
{
public:
    HDXProcessor();
    ~HDXProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "HD Extreme"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- Para la interfaz (hilo de mensajes)
    Engine engine;
    Library library;
    SwitchMap switches;
    Tone3000 tone3000 { library };
    juce::AudioProcessorValueTreeState apvts;

    void loadAmpAsync (const juce::File&);
    void loadPedalAsync (const juce::File&);
    void clearPedal();
    void loadFile (Library::Kind, const juce::File&);

    // TONE3000
    void browseTone3000 (Library::Kind, juce::Component* centreOn = nullptr);
    void downloadTone3000 (int toneId, Library::Kind);
    struct MissingT3K { Library::Kind kind; T3KRef ref; };
    std::vector<MissingT3K> missingT3K;   // tonos que pide el último preset y no están
    Preset missingFor;                    // ese preset
    std::atomic<int> missingPromptVersion { 0 };
    void fetchMissingFromTone3000();
    std::atomic<int> libraryVersion { 0 };
    void loadIR (const juce::File&);
    void clearAmp();
    void clearIR();

    void applyPreset (const Preset&);
    Preset currentPreset() const;
    void loadPresetByIndex (int index);   // índice en la lista ordenada de presets
    void loadPresetAtSlot (int slot);     // ubicación tipo POD: 0 = 1A ... 127 = 32D
    void stepPreset (int delta);
    void stepBank (int delta);
    int  getCurrentPresetIndex() const;
    int  currentSlot = -1;                // ubicación del preset cargado (o la última pedida)

    void setParam (int id, float value);  // avisa al host (automatización)
    void togglePedal (int id);
    void tapTempo();

    void handleKey (int keyCode);         // atajos de teclado (pedaleras que emulan teclado)
    void saveSwitches();
    // Lógica de la fila de switches del HD300
    std::array<int, 4> footParam { P::pedalOn, P::boostOn, P::delayOn, P::revOn };  // qué prende A-D en modo Pedal
    std::atomic<int> podMode { 0 };      // 0 = Preset (luz verde), 1 = Pedal (luz amarilla)
    void pressFootswitch (int letter);   // A-D, igual que pisar el POD
    void toggleMode() { podMode = podMode.load() == 0 ? 1 : 0; sendChangeMessage(); }
    void setFootParam (int letter, int param);
    double lastTapMs = 0, tapIntervalMs = 0;

    bool isWizardDone() const { return globalSettings->getBoolValue ("wizardDone", false); }
    float getUiScale() const { return (float) globalSettings->getDoubleValue ("uiScale", 0.0); }
    void setUiScale (float s) { globalSettings->setValue ("uiScale", (double) s); }
    void setWizardDone() { globalSettings->setValue ("wizardDone", true); globalSettings->saveIfNeeded(); }

    juce::String presetName, presetAuthor;
    std::atomic<int> inputMode { 2 };     // 0 = canal 1, 1 = canal 2, 2 = 1+2

    // Mensajes y monitor MIDI para la interfaz
    juce::String status;
    bool statusIsError = false;
    juce::StringArray midiLog;
    void setStatus (const juce::String&, bool isError = false);

    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

private:
    void timerCallback() override;
    void handleSwitchResult (const SwitchMap::Result&);

    std::unique_ptr<juce::PropertiesFile> globalSettings;
    void loadModelAsync (bool isPedal, const juce::File&);
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    juce::ThreadPool loader { 1 };
    std::atomic<int> pedalCounter { 0 };
    std::atomic<int> loadCounter { 0 };

    // MIDI del hilo de audio -> hilo de mensajes, sin bloqueos.
    struct RawMidi { juce::uint8 bytes[64]; int size; };   // incluye SysEx cortos (los del POD)
    juce::AbstractFifo midiFifo { 256 };
    std::array<RawMidi, 256> midiQueue;

    std::vector<float> rightScratch;
    std::vector<double> tapTimes;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HDXProcessor)
};
