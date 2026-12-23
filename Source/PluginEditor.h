#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

class HDXLookAndFeel : public juce::LookAndFeel_V4
{
public:
    HDXLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;

    static const juce::Colour bg, panel, panelLight, accent, text, textDim, warn, good;
};

class LevelMeter : public juce::Component
{
public:
    void setLevel (float linear) { if (std::abs (linear - level) > 1e-4f) { level = linear; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    float level = 0.0f;
};

// Botón redondo de pedal con LED.
class FootSwitch : public juce::ToggleButton
{
public:
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// Pantalla como la del POD: display rojo de banco ("06C") + pantalla azul con el preset.
class PodDisplay : public juce::Component
{
public:
    void set (const juce::String& slot, const juce::String& line1, const juce::String& line2)
    {
        if (slot == s && line1 == l1 && line2 == l2) return;
        s = slot; l1 = line1; l2 = line2; repaint();
    }
    void paint (juce::Graphics&) override;
private:
    juce::String s, l1, l2;
};

class HDXProcessor;

// Fila de switches como el POD HD300: TAP, MODE, A/AMP, B/FX1, C/FX2, D/FX3, flechas de banco y pedal.
class FootStrip : public juce::Component, private juce::Timer
{
public:
    explicit FootStrip (HDXProcessor& p) : proc (p) { startTimerHz (20); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    juce::String names[4];
    int nameBank = -1, tick = 0;
    void drawSwitch (juce::Graphics&, juce::Rectangle<float> r, bool down);
    HDXProcessor& proc;
    juce::Rectangle<float> tapR, modeR, footR[4], upR, downR, expR;
    int pressed = -1;
};

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

// Un pedal: nombre, perillas, switch y la asignación del switch físico.
class PedalComponent : public juce::Component
{
public:
    PedalComponent (HDXProcessor&, int switchParam, std::initializer_list<int> knobParams, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void setBindingText (const juce::String& t) { bindingLabel.setText (t, juce::dontSendNotification); }
    int getSwitchParam() const { return switchParam; }

    juce::TextButton extraButton;   // p.ej. "TAP" en el delay
    bool hasExtra = false;

private:
    HDXProcessor& proc;
    int switchParam;
    juce::Colour colour;
    juce::Label title, bindingLabel;
    FootSwitch footswitch;
    std::unique_ptr<ButtonAttachment> switchAttachment;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<SliderAttachment> att; };
    std::vector<std::unique_ptr<Knob>> knobs;
};

class HDXPanel : public juce::Component,
                   public juce::FileDragAndDropTarget,
                   public juce::ListBoxModel,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    explicit HDXPanel (HDXProcessor&);
    ~HDXPanel() override;

    // Zoom de la interfaz (lo maneja HDXEditor)
    std::function<void (float)> onZoom;
    std::function<float()> getZoom;
    void refreshZoomLabel();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override { grabKeyboardFocus(); }

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override;

private:
    enum class Tab { amps, pedals, cabs, presets, explore };
    static Library::Kind kindOf (Tab t) { return t == Tab::pedals ? Library::Kind::pedal : t == Tab::cabs ? Library::Kind::cab : Library::Kind::amp; }
    juce::File dirOf (Tab t) const { return t == Tab::presets ? proc.library.getPresetsDir() : proc.library.getDir (kindOf (t)); }
    void startTone3000();
    void askForTone3000Key (std::function<void()> then);
    void showTone3000Menu();

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void setTab (Tab);
    void refreshList();
    void activateRow (int row);
    void showRowMenu (int row);
    void addFiles (const juce::Array<juce::File>&);
    void importPack (const juce::File&);
    void savePreset();
    void exportPack();
    void updateLabels();
    void showSwitches();
    void showGuide();

    HDXProcessor& proc;
    HDXLookAndFeel lnf;

    // Encabezado
    juce::Label titleLabel, deviceLabel;
    juce::TextButton audioButton { "Audio..." }, recommendedButton { "Config. POD" },
                     switchesButton { "Switches / MIDI..." }, helpButton { "?" }, zoomButton { "100 %" };
    void showZoomMenu();
    juce::ComboBox inputCombo;

    // Biblioteca
    Tab tab = Tab::amps;
    juce::TextButton ampsTab { "Amplis" }, pedalsTab { "Pedales" }, cabsTab { "Cajas" }, presetsTab { "Presets" }, exploreTab { "Explorar" };
    juce::ComboBox feedCombo, feedKindCombo;
    juce::Array<Tone3000::ToneInfo> feedItems;
    juce::String feedMessage;
    bool feedNeedsConnect = false;
    void loadFeed();
    juce::TextButton t3kButton { "Buscar en TONE3000" }, t3kMenuButton { "..." };
    juce::HyperlinkButton poweredBy { "Powered by TONE3000", juce::URL ("https://www.tone3000.com") };
    int lastLibraryVersion = 0, lastMissingPrompt = 0;
    juce::TextEditor searchBox;
    juce::ListBox list { "biblioteca", this };
    juce::Array<juce::File> shown;
    juce::Array<int> shownSlots;
    juce::TextButton addButton { "Agregar archivos..." }, folderButton { "Abrir carpeta" },
                     importButton { "Importar paquete..." }, refreshButton { "Actualizar" };

    // Cadena
    juce::Label pedalTitle, pedalName, pedalCredit, ampTitle, ampName, ampCredit, irTitle, irName, irCredit, warningLabel;
    FootSwitch pedalSwitch, ampSwitch, irSwitch;
    std::unique_ptr<ButtonAttachment> pedalAtt, ampAtt, irAtt;
    juce::TextButton pedalClear { "Quitar" }, ampClear { "Quitar" }, irClear { "Quitar" };

    // Pedalera
    std::vector<std::unique_ptr<PedalComponent>> pedals;

    // Entrada / salida
    juce::Slider inputKnob, outputKnob;
    juce::Label inputLabel, outputLabel;
    std::unique_ptr<SliderAttachment> inputAtt, outputAtt;
    LevelMeter inMeter, outMeter;
    juce::Label gateLed, compLed;

    // Presets
    juce::Label presetTitle;
    juce::TextEditor presetName, presetAuthor;
    juce::TextButton saveButton { "Guardar preset" }, exportButton { "Exportar para compartir..." },
                     prevButton { "<" }, nextButton { ">" }, bankDownButton { "Banco -" }, bankUpButton { "Banco +" };
    PodDisplay podDisplay;
    std::unique_ptr<FootStrip> footStrip;
    juce::ComboBox slotCombo;           // ubicación donde guardar
    // Salida (para consola / sonidista)
    juce::Label outTitle;
    juce::ToggleButton monoButton { "Mono (para consola)" }, limiterButton { "Limitador (-1 dB)" };
    std::unique_ptr<ButtonAttachment> monoAtt, limiterAtt;
    juce::Slider volPedalSlider;
    juce::Label volPedalLabel;
    std::unique_ptr<SliderAttachment> volPedalAtt;
    juce::TextButton wizardButton { "Asistente..." };
    void showWizard();

    juce::Label statusLabel;
    bool dragOver = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> switchesWindow, wizardWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HDXPanel)
};

// Ventana del plugin: contiene el panel disenado a 1260x860 y lo escala para que entre en cualquier pantalla.
class HDXEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int designW = 1260, designH = 860;
    explicit HDXEditor (HDXProcessor&);
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1816)); }
    void resized() override;
    void applyScale (float s);
    float getScale() const { return scale; }
    static float fitScale();

private:
    HDXProcessor& proc;
    HDXPanel panel;
    float scale = 1.0f;
    bool ready = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HDXEditor)
};
