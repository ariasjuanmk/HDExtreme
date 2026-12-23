#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

// Asistente de la primera vez: audio, POD, switches y salida. Queda guardado para siempre.
class WizardComponent : public juce::Component, private juce::Timer
{
public:
    WizardComponent (HDXProcessor&, std::function<void()> onFinish);
    ~WizardComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void showPage (int);
    void refreshSwitchRows();
    void learnRow (int row);
    void assignRowPedal (int row, int pedalParam);

    HDXProcessor& proc;
    std::function<void()> onFinish;
    int page = 0;
    static constexpr int numPages = 6;

    juce::Label title, body, stepLabel;
    juce::TextButton backButton { juce::String (juce::CharPointer_UTF8 ("Atr\303\241s")) }, nextButton { "Siguiente" }, skipButton { "Omitir el asistente" };

    // Página audio
    juce::TextButton autoAudioButton { juce::String (juce::CharPointer_UTF8 ("Configurar el POD autom\303\241ticamente")) }, audioDialogButton { "Elegir a mano..." };
    juce::Label deviceLabel, meterHint;
    juce::ComboBox inputCombo;
    struct Meter : juce::Component { float level = 0; void paint (juce::Graphics&) override; } meter;

    // Página switches
    struct Row
    {
        juce::Label name, status;
        juce::ComboBox target;
        juce::TextButton learn { "Pisar ahora" };
        SwitchAction::Type type = SwitchAction::togglePedal;
        int param = -1;          // pedal elegido (togglePedal) o parámetro (expresión)
    };
    std::vector<std::unique_ptr<Row>> rows;
    int learningRow = -1;
    juce::ToggleButton pcToggle { juce::String (juce::CharPointer_UTF8 ("Modo PRESET del POD: A-D y los bancos cargan el preset de HD Extreme en la misma ubicaci\303\263n (1A, 1B...)")) };

    // Página salida
    juce::ToggleButton outStereo { juce::String (juce::CharPointer_UTF8 ("Auriculares o monitores de estudio (est\303\251reo)")) },
                       outConsole { "Consola / sonidista en vivo (mono, recomendado)" },
                       limiter { "Limitador para no saturar la consola" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WizardComponent)
};
