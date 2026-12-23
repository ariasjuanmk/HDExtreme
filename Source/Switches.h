#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include "Params.h"

// Qué hace un switch.
struct SwitchAction
{
    enum Type { togglePedal, nextPreset, prevPreset, tapTempo, bankUp, bankDown, expression };
    Type type = togglePedal;
    int param = -1;   // togglePedal: P::gateOn, P::delayOn...; expression: el parámetro que mueve

    juce::String label() const;
    juce::String id() const;  // para guardar
};

// A qué switch físico está asignado: MIDI del POD (CC, nota, programa o SysEx), otra pedalera o una tecla.
struct SwitchBinding
{
    enum Source { none, cc, note, pc, key, sysex };
    Source source = none;
    int channel = 0;            // 1-16 (0 = cualquiera)
    int number = -1;            // CC#, nota, programa o código de tecla
    juce::MemoryBlock pattern;  // sysex: los bytes que identifican al switch (sin F0/F7)

    juce::String describe() const;
    bool isSet() const { return source != none; }
};

// Asignaciones de switches. Se usa solo desde el hilo de la interfaz.
//
// Lógica del POD HD300 (lo que manda por USB):
//  - Modo Preset: A/B/C/D y los cambios de banco mandan "cambio de programa" 0-127 (1A ... 32D).
//    HD Extreme carga el preset guardado en esa misma ubicación, con los mismos bancos.
//  - Modo Pedal: A/B/C/D prenden/apagan AMP/FX1/FX2/FX3 y mandan un SysEx con el estado (0/1).
//    HD Extreme prende/apaga el pedal asignado y copia el estado, así la luz del POD coincide.
//  - TAP manda un SysEx con el tempo; el pedal de expresión manda un CC continuo.
class SwitchMap
{
public:
    SwitchMap();

    struct Entry { SwitchAction action; SwitchBinding binding; };
    std::vector<Entry>& entries() { return list; }
    const std::vector<Entry>& entries() const { return list; }
    int indexOf (SwitchAction::Type t, int param = -1) const;

    // Cambio de programa N carga el preset ubicado en N (1A = 0, 1B = 1, ... 32D = 127).
    bool programChangeLoadsPresets = true;

    void startLearning (int entryIndex) { learning = entryIndex; }
    void stopLearning() { learning = -1; }
    int  getLearning() const { return learning; }

    struct Result
    {
        struct Hit { int entry; int state; float value; };   // state: -1 alternar, 0 apagar, 1 prender
        std::vector<Hit> hits;
        int presetSlot = -1;        // >= 0: cargar el preset de esa ubicación
        bool learned = false;
        int learnedEntry = -1;
    };

    Result handleMidi (const juce::MidiMessage& m, double nowMs);
    Result handleKey (int keyCode);

    juce::var toVar() const;
    void fromVar (const juce::var& v);

    static juce::String describeMidi (const juce::MidiMessage& m);
    static juce::String slotName (int slot);   // 0 -> "1A", 127 -> "32D"

private:
    Result trigger (SwitchBinding::Source src, int channel, int number, int state, float value);
    Result triggerSysEx (const juce::uint8* data, int size);
    std::vector<Entry> list;
    int learning = -1;
    std::array<double, 128> lastCcOnTime {};
};
