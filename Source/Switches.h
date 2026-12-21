#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include "Params.h"

// Qué hace un switch.
struct SwitchAction
{
    enum Type { togglePedal, nextPreset, prevPreset, tapTempo };
    Type type = togglePedal;
    int param = -1;   // para togglePedal: P::gateOn, P::delayOn, ...

    juce::String label() const;
    juce::String id() const;  // para guardar
};

// A qué switch físico está asignado (MIDI del POD / pedalera, o una tecla).
struct SwitchBinding
{
    enum Source { none, cc, note, pc, key };
    Source source = none;
    int channel = 0;  // 1-16 (0 = cualquiera)
    int number = -1;  // CC#, nota, programa o código de tecla

    juce::String describe() const;
    bool isSet() const { return source != none; }
};

// Lista fija de acciones con su asignación. Se usa solo desde el hilo de la interfaz.
class SwitchMap
{
public:
    SwitchMap();

    struct Entry { SwitchAction action; SwitchBinding binding; };
    std::vector<Entry>& entries() { return list; }
    const std::vector<Entry>& entries() const { return list; }

    // Si está activo, un "cambio de programa" MIDI N carga el preset N+1 de la lista
    // (cambiás de preset en el POD y cambia el preset en HD Extreme).
    bool programChangeLoadsPresets = true;

    // Modo aprender: el próximo switch que llegue queda asignado a esa acción.
    void startLearning (int entryIndex) { learning = entryIndex; }
    void stopLearning() { learning = -1; }
    int  getLearning() const { return learning; }

    struct Result
    {
        std::vector<int> actions;   // índices de entries() a ejecutar
        int presetIndex = -1;       // >= 0: cargar ese preset (por cambio de programa)
        bool learned = false;
    };

    Result handleMidi (const juce::MidiMessage& m, double nowMs);
    Result handleKey (int keyCode);

    juce::var toVar() const;
    void fromVar (const juce::var& v);

    static juce::String describeMidi (const juce::MidiMessage& m);

private:
    Result trigger (SwitchBinding::Source src, int channel, int number);
    std::vector<Entry> list;
    int learning = -1;

    // Para distinguir switches momentáneos (127 al pisar, 0 al soltar) de los de enganche.
    std::array<double, 128> lastCcOnTime {};
};
