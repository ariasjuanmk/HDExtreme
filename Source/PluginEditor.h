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

class HDXEditor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget,
                   public juce::ListBoxModel,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    explicit HDXEditor (HDXProcessor&);
    ~HDXEditor() override;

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
    enum class Tab { amps, pedals, cabs, presets };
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
                     switchesButton { "Switches / MIDI..." }, helpButton { "?" };
    juce::ComboBox inputCombo;

    // Biblioteca
    Tab tab = Tab::amps;
    juce::TextButton ampsTab { "Amplis" }, pedalsTab { "Pedales" }, cabsTab { "Cajas" }, presetsTab { "Presets" };
    juce::TextButton t3kButton { "Buscar en TONE3000" }, t3kMenuButton { "..." };
    juce::HyperlinkButton poweredBy { "Powered by TONE3000", juce::URL ("https://www.tone3000.com") };
    int lastLibraryVersion = 0, lastMissingPrompt = 0;
    juce::TextEditor searchBox;
    juce::ListBox list { "biblioteca", this };
    juce::Array<juce::File> shown;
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
                     prevButton { "<" }, nextButton { ">" };

    juce::Label statusLabel;
    bool dragOver = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> switchesWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HDXEditor)
};
