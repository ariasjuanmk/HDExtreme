#include "Switches.h"
#include <juce_gui_basics/juce_gui_basics.h>

static juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::String SwitchAction::label() const
{
    switch (type)
    {
        case togglePedal: return u8 ("Prender/apagar ") + juce::String::fromUTF8 (P::info (param).label);
        case nextPreset:  return u8 ("Preset siguiente");
        case prevPreset:  return u8 ("Preset anterior");
        case tapTempo:    return u8 ("Tap tempo del delay");
        case bankUp:      return u8 ("Banco siguiente");
        case bankDown:    return u8 ("Banco anterior");
        case expression:  return u8 ("Pedal de expresi\xc3\xb3n (") + juce::String::fromUTF8 (P::info (param).label) + ")";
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
        case bankUp:      return "bankUp";
        case bankDown:    return "bankDown";
        case expression:  return juce::String ("exp:") + P::info (param).id;
    }
    return {};
}

juce::String SwitchMap::slotName (int slot)
{
    if (slot < 0 || slot > 127) return "-";
    return juce::String (slot / 4 + 1) + juce::String::charToString ((juce::juce_wchar) ('A' + slot % 4));
}

juce::String SwitchBinding::describe() const
{
    const auto ch = channel > 0 ? u8 (" (canal ") + juce::String (channel) + ")" : juce::String();
    switch (source)
    {
        case cc:    return "MIDI CC " + juce::String (number) + ch;
        case note:  return "MIDI nota " + juce::MidiMessage::getMidiNoteName (number, true, true, 4) + ch;
        case pc:    return "MIDI programa " + SwitchMap::slotName (number) + ch;
        case sysex: return u8 ("Switch del POD (SysEx ") + juce::String::toHexString (pattern.getData(), (int) juce::jmin ((size_t) 12, pattern.getSize()), 0)
                         + (pattern.getSize() > 12 ? "...)" : ")");
        case key:
        {
            if (number == juce::KeyPress::leftKey)  return u8 ("Tecla flecha izquierda");
            if (number == juce::KeyPress::rightKey) return u8 ("Tecla flecha derecha");
            if (number == juce::KeyPress::upKey)    return u8 ("Tecla flecha arriba");
            if (number == juce::KeyPress::downKey)  return u8 ("Tecla flecha abajo");
            if (number == juce::KeyPress::spaceKey) return u8 ("Tecla espacio");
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
    list.push_back ({ { SwitchAction::bankDown, -1 }, {} });
    list.push_back ({ { SwitchAction::bankUp, -1 }, {} });
    list.push_back ({ { SwitchAction::tapTempo, -1 }, {} });
    list.push_back ({ { SwitchAction::expression, P::volPedal }, {} });

    // Teclas por defecto: 1-9 pedales, flechas presets/bancos, T tap.
    const char keys[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
    for (size_t i = 0; i < 9; ++i)
        list[i].binding = { SwitchBinding::key, 0, (int) keys[i], {} };
    list[(size_t) indexOf (SwitchAction::prevPreset)].binding = { SwitchBinding::key, 0, juce::KeyPress::leftKey, {} };
    list[(size_t) indexOf (SwitchAction::nextPreset)].binding = { SwitchBinding::key, 0, juce::KeyPress::rightKey, {} };
    list[(size_t) indexOf (SwitchAction::bankDown)].binding   = { SwitchBinding::key, 0, juce::KeyPress::downKey, {} };
    list[(size_t) indexOf (SwitchAction::bankUp)].binding     = { SwitchBinding::key, 0, juce::KeyPress::upKey, {} };
    list[(size_t) indexOf (SwitchAction::tapTempo)].binding   = { SwitchBinding::key, 0, 'T', {} };
    // El pedal de expresión del HD300 manda el CC 7 (volumen).
    list[(size_t) indexOf (SwitchAction::expression, P::volPedal)].binding = { SwitchBinding::cc, 0, 7, {} };
}

int SwitchMap::indexOf (SwitchAction::Type t, int param) const
{
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].action.type == t && (param < 0 || list[(size_t) i].action.param == param))
            return i;
    return -1;
}

SwitchMap::Result SwitchMap::trigger (SwitchBinding::Source src, int channel, int number, int state, float value)
{
    Result r;
    if (learning >= 0 && learning < (int) list.size())
    {
        for (auto& e : list)
            if (e.binding.source == src && e.binding.number == number)
                e.binding = {};
        list[(size_t) learning].binding = { src, src == SwitchBinding::key ? 0 : channel, number, {} };
        r.learned = true;
        r.learnedEntry = learning;
        learning = -1;
        return r;
    }

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& b = list[(size_t) i].binding;
        if (b.source == src && b.number == number && (b.channel == 0 || b.channel == channel))
            r.hits.push_back ({ i, state, value });
    }
    return r;
}

SwitchMap::Result SwitchMap::triggerSysEx (const juce::uint8* data, int size)
{
    Result r;
    if (size < 3) return r;

    if (learning >= 0 && learning < (int) list.size())
    {
        // El último byte es el estado (o 2 bytes de tempo para TAP): no forma parte de la identidad.
        const int drop = list[(size_t) learning].action.type == SwitchAction::tapTempo ? 2 : 1;
        auto& b = list[(size_t) learning].binding;
        b = {};
        b.source = SwitchBinding::sysex;
        b.pattern = juce::MemoryBlock (data, (size_t) (size - drop));
        r.learned = true;
        r.learnedEntry = learning;
        learning = -1;
        return r;
    }

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& b = list[(size_t) i].binding;
        if (b.source != SwitchBinding::sysex) continue;
        const int plen = (int) b.pattern.getSize();
        if (size <= plen || size - plen > 2) continue;
        if (std::memcmp (b.pattern.getData(), data, (size_t) plen) != 0) continue;
        int state = -1;
        if (size - plen == 1 && (data[size - 1] == 0 || data[size - 1] == 1))
            state = data[size - 1];   // el POD dice si quedó prendido o apagado
        r.hits.push_back ({ i, state, 0.0f });
    }
    return r;
}

SwitchMap::Result SwitchMap::handleMidi (const juce::MidiMessage& m, double nowMs)
{
    const int ch = m.getChannel();
    if (m.isSysEx())
        return triggerSysEx (m.getSysExData(), m.getSysExDataSize());

    if (m.isController())
    {
        const int n = m.getControllerNumber();
        const int v = m.getControllerValue();
        if (n == 0 || n == 32) return {}; // selección de banco: ignorar

        // Pedal de expresión: el valor va directo.
        const bool learningExp = learning >= 0 && list[(size_t) learning].action.type == SwitchAction::expression;
        if (learningExp)
            return trigger (SwitchBinding::cc, ch, n, -1, (float) v / 127.0f);
        if (learning < 0)
            for (auto& e : list)
                if (e.action.type == SwitchAction::expression && e.binding.source == SwitchBinding::cc
                    && e.binding.number == n && (e.binding.channel == 0 || e.binding.channel == ch))
                    return trigger (SwitchBinding::cc, ch, n, -1, (float) v / 127.0f);

        if (v >= 64)
        {
            lastCcOnTime[(size_t) n] = nowMs;
            return trigger (SwitchBinding::cc, ch, n, -1, 1.0f);
        }
        // Valor bajo justo después de uno alto = "soltar" de un switch momentáneo.
        if (nowMs - lastCcOnTime[(size_t) n] < 1500.0)
            return {};
        return trigger (SwitchBinding::cc, ch, n, -1, 0.0f);
    }
    if (m.isNoteOn())
        return trigger (SwitchBinding::note, ch, m.getNoteNumber(), -1, 1.0f);
    if (m.isProgramChange())
    {
        const int prog = m.getProgramChangeNumber();
        auto r = trigger (SwitchBinding::pc, ch, prog, -1, 1.0f);
        if (! r.learned && r.hits.empty() && programChangeLoadsPresets)
            r.presetSlot = prog;
        return r;
    }
    return {};
}

SwitchMap::Result SwitchMap::handleKey (int keyCode)
{
    if (keyCode >= 'a' && keyCode <= 'z') keyCode = keyCode - 'a' + 'A';
    return trigger (SwitchBinding::key, 0, keyCode, -1, 1.0f);
}

juce::var SwitchMap::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 2);
    o->setProperty ("pcLoadsPresets", programChangeLoadsPresets);
    juce::Array<juce::var> arr;
    for (auto& e : list)
    {
        auto* b = new juce::DynamicObject();
        b->setProperty ("action", e.action.id());
        b->setProperty ("source", (int) e.binding.source);
        b->setProperty ("channel", e.binding.channel);
        b->setProperty ("number", e.binding.number);
        if (e.binding.pattern.getSize() > 0)
            b->setProperty ("pattern", juce::String::toHexString (e.binding.pattern.getData(), (int) e.binding.pattern.getSize(), 0));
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
                    SwitchBinding nb;
                    nb.source = (SwitchBinding::Source) juce::jlimit (0, 5, (int) b["source"]);
                    nb.channel = juce::jlimit (0, 16, (int) b["channel"]);
                    nb.number = (int) b["number"];
                    const auto hex = b["pattern"].toString().retainCharacters ("0123456789abcdefABCDEF");
                    if (hex.length() >= 2 && hex.length() <= 256)
                    {
                        nb.pattern.setSize ((size_t) hex.length() / 2);
                        for (int k = 0; k < hex.length() / 2; ++k)
                            static_cast<juce::uint8*> (nb.pattern.getData())[k] = (juce::uint8) hex.substring (k * 2, k * 2 + 2).getHexValue32();
                    }
                    if (nb.source == SwitchBinding::sysex && nb.pattern.getSize() == 0)
                        nb.source = SwitchBinding::none;
                    e.binding = nb;
                }
}

juce::String SwitchMap::describeMidi (const juce::MidiMessage& m)
{
    const auto ch = "  canal " + juce::String (m.getChannel());
    if (m.isController())    return "CC " + juce::String (m.getControllerNumber()) + " = " + juce::String (m.getControllerValue()) + ch;
    if (m.isNoteOn())        return "Nota " + juce::String (m.getNoteNumber()) + " (pisar)" + ch;
    if (m.isNoteOff())       return "Nota " + juce::String (m.getNoteNumber()) + " (soltar)" + ch;
    if (m.isProgramChange()) return "Cambio de preset " + slotName (m.getProgramChangeNumber()) + ch;
    if (m.isSysEx())         return "SysEx: " + juce::String::toHexString (m.getSysExData(), juce::jmin (16, m.getSysExDataSize()), 1)
                                    + (m.getSysExDataSize() > 16 ? " ..." : "");
    return m.getDescription();
}
