#include "Switches.h"
#include <juce_gui_basics/juce_gui_basics.h>

juce::String SwitchAction::label() const
{
    switch (type)
    {
        case togglePedal: return juce::String ("Prender/apagar ") + juce::String::fromUTF8 (P::info (param).label);
        case nextPreset:  return "Preset siguiente";
        case prevPreset:  return "Preset anterior";
        case tapTempo:    return "Tap tempo del delay";
    }
    return {};
}

juce::String SwitchAction::id() const
{
    switch (type)
    {
        case togglePedal: return juce::String ("toggle:") + P::info (param).id;
        case nextPreset:  return "next";
        case prevPreset:  return "prev";
        case tapTempo:    return "tap";
    }
    return {};
}

juce::String SwitchBinding::describe() const
{
    const auto ch = channel > 0 ? " (canal " + juce::String (channel) + ")" : juce::String();
    switch (source)
    {
        case cc:   return "MIDI CC " + juce::String (number) + ch;
        case note: return "MIDI nota " + juce::MidiMessage::getMidiNoteName (number, true, true, 4) + ch;
        case pc:   return "MIDI programa " + juce::String (number + 1) + ch;
        case key:
        {
            if (number == juce::KeyPress::leftKey)  return "Tecla flecha izquierda";
            if (number == juce::KeyPress::rightKey) return "Tecla flecha derecha";
            if (number == juce::KeyPress::upKey)    return "Tecla flecha arriba";
            if (number == juce::KeyPress::downKey)  return "Tecla flecha abajo";
            if (number == juce::KeyPress::spaceKey) return "Tecla espacio";
            return "Tecla " + juce::KeyPress (number).getTextDescription();
        }
        case none: break;
    }
    return "-";
}

SwitchMap::SwitchMap()
{
    for (int p : { (int) P::gateOn, (int) P::pedalOn, (int) P::boostOn, (int) P::ampOn, (int) P::eqOn, (int) P::irOn,
                   (int) P::compOn, (int) P::delayOn, (int) P::revOn })
        list.push_back ({ { SwitchAction::togglePedal, p }, {} });
    list.push_back ({ { SwitchAction::prevPreset, -1 }, {} });
    list.push_back ({ { SwitchAction::nextPreset, -1 }, {} });
    list.push_back ({ { SwitchAction::tapTempo, -1 }, {} });

    // Teclas por defecto: 1-9 pedales, flechas presets, T tap.
    const char keys[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
    for (size_t i = 0; i < 9; ++i)
        list[i].binding = { SwitchBinding::key, 0, (int) keys[i] };
    list[9].binding  = { SwitchBinding::key, 0, juce::KeyPress::leftKey };
    list[10].binding = { SwitchBinding::key, 0, juce::KeyPress::rightKey };
    list[11].binding = { SwitchBinding::key, 0, 'T' };
}

SwitchMap::Result SwitchMap::trigger (SwitchBinding::Source src, int channel, int number)
{
    Result r;
    if (learning >= 0 && learning < (int) list.size())
    {
        // Sacar esta asignación de cualquier otra acción para no duplicar.
        for (auto& e : list)
            if (e.binding.source == src && e.binding.number == number)
                e.binding = {};
        list[(size_t) learning].binding = { src, src == SwitchBinding::key ? 0 : channel, number };
        learning = -1;
        r.learned = true;
        return r;
    }

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& b = list[(size_t) i].binding;
        if (b.source == src && b.number == number && (b.channel == 0 || b.channel == channel))
            r.actions.push_back (i);
    }
    return r;
}

SwitchMap::Result SwitchMap::handleMidi (const juce::MidiMessage& m, double nowMs)
{
    const int ch = m.getChannel();
    if (m.isController())
    {
        const int n = m.getControllerNumber();
        const int v = m.getControllerValue();
        if (n == 0 || n == 32) return {}; // selección de banco: ignorar
        if (v >= 64)
        {
            lastCcOnTime[(size_t) n] = nowMs;
            return trigger (SwitchBinding::cc, ch, n);
        }
        // Valor bajo: si llega enseguida después de uno alto es "soltar" de un switch momentáneo.
        if (nowMs - lastCcOnTime[(size_t) n] < 1500.0)
            return {};
        return trigger (SwitchBinding::cc, ch, n); // switch de enganche apagando
    }
    if (m.isNoteOn())
        return trigger (SwitchBinding::note, ch, m.getNoteNumber());
    if (m.isProgramChange())
    {
        const int prog = m.getProgramChangeNumber();
        auto r = trigger (SwitchBinding::pc, ch, prog);
        if (! r.learned && r.actions.empty() && programChangeLoadsPresets)
            r.presetIndex = prog;
        return r;
    }
    return {};
}

SwitchMap::Result SwitchMap::handleKey (int keyCode)
{
    // Las letras se guardan en mayúscula para que funcione con o sin Bloq Mayús.
    if (keyCode >= 'a' && keyCode <= 'z') keyCode = keyCode - 'a' + 'A';
    return trigger (SwitchBinding::key, 0, keyCode);
}

juce::var SwitchMap::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("pcLoadsPresets", programChangeLoadsPresets);
    juce::Array<juce::var> arr;
    for (auto& e : list)
    {
        auto* b = new juce::DynamicObject();
        b->setProperty ("action", e.action.id());
        b->setProperty ("source", (int) e.binding.source);
        b->setProperty ("channel", e.binding.channel);
        b->setProperty ("number", e.binding.number);
        arr.add (juce::var (b));
    }
    o->setProperty ("bindings", arr);
    return juce::var (o);
}

void SwitchMap::fromVar (const juce::var& v)
{
    if (! v.isObject()) return;
    programChangeLoadsPresets = (bool) v.getProperty ("pcLoadsPresets", true);
    if (auto* arr = v["bindings"].getArray())
        for (auto& b : *arr)
            for (auto& e : list)
                if (e.action.id() == b["action"].toString())
                {
                    const int src = juce::jlimit (0, 4, (int) b["source"]);
                    e.binding = { (SwitchBinding::Source) src, juce::jlimit (0, 16, (int) b["channel"]), (int) b["number"] };
                }
}

juce::String SwitchMap::describeMidi (const juce::MidiMessage& m)
{
    const auto ch = "  canal " + juce::String (m.getChannel());
    if (m.isController())    return "CC " + juce::String (m.getControllerNumber()) + " = " + juce::String (m.getControllerValue()) + ch;
    if (m.isNoteOn())        return "Nota " + juce::String (m.getNoteNumber()) + " (pisar)" + ch;
    if (m.isNoteOff())       return "Nota " + juce::String (m.getNoteNumber()) + " (soltar)" + ch;
    if (m.isProgramChange()) return "Cambio de programa " + juce::String (m.getProgramChangeNumber() + 1) + ch;
    if (m.isSysEx())         return "SysEx (" + juce::String (m.getSysExDataSize()) + " bytes)";
    return m.getDescription();
}
