// Abre el VST3 como lo haría Reaper/Cubase y verifica:
//  - que cargue y procese audio estéreo sin NaN,
//  - que un CC MIDI asignado prenda un pedal (como un switch del POD),
//  - que guardar/restaurar el estado del proyecto conserve los ajustes.
//   PluginHostTest <ruta/HD Extreme.vst3>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cmath>
#include <cstdio>

using namespace juce;

static int failures = 0;
#define CHECK(c, m) do { if (c) std::printf ("  ok   %s\n", m); else { std::printf ("  FAIL %s\n", m); ++failures; } } while (0)

static void pump (int ms)
{
    const auto end = Time::getMillisecondCounter() + (uint32) ms;
    while (Time::getMillisecondCounter() < end)
        MessageManager::getInstance()->runDispatchLoopUntil (10);
}

static float paramValue (AudioPluginInstance& p, const String& id)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == id)
            return prm->getValue();
    return -1.0f;
}

static void setParam (AudioPluginInstance& p, const String& id, float v)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == id)
            prm->setValueNotifyingHost (v);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("uso: PluginHostTest \"HD Extreme.vst3\"\n"); return 2; }

    // Simular que el usuario asignó el switch (CC 80) al Delay con "Aprender".
    PropertiesFile::Options opts;
    opts.applicationName = "HD Extreme-switches"; opts.filenameSuffix = "settings";
    opts.folderName = "HD Extreme"; opts.osxLibrarySubFolder = "Application Support";
    {
        PropertiesFile pf (opts);
        pf.setValue ("switches", R"({"pcLoadsPresets":true,"bindings":[{"action":"toggle:delayOn","source":1,"channel":0,"number":80}]})");
        pf.saveIfNeeded();
    }

    VST3PluginFormat fmt;
    OwnedArray<PluginDescription> found;
    fmt.findAllTypesForFile (found, File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    CHECK (found.size() == 1, "el VST3 se detecta");
    if (found.isEmpty()) return 1;
    std::printf ("       %s  (%s)\n", found[0]->name.toRawUTF8(), found[0]->pluginFormatName.toRawUTF8());

    String err;
    auto plugin = fmt.createInstanceFromDescription (*found[0], 48000.0, 256, err);
    CHECK (plugin != nullptr, ("se crea la instancia " + err).toRawUTF8());
    if (plugin == nullptr) return 1;

    CHECK (plugin->acceptsMidi(), "acepta MIDI (switches)");
    CHECK (plugin->getParameters().size() >= 20, "expone los parámetros para automatizar");

    plugin->setPlayConfigDetails (2, 2, 48000.0, 256);
    plugin->prepareToPlay (48000.0, 256);

    // Asignación por defecto: ninguna MIDI. Por eso probamos "cambio de programa" -> no hay presets,
    // y un CC sin asignar no debe cambiar nada.
    const float delayBefore = paramValue (*plugin, "Delay");
    AudioBuffer<float> buf (2, 256);
    MidiBuffer midi;
    bool finite = true;
    float peak = 0;
    for (int b = 0; b < 400; ++b)
    {
        for (int i = 0; i < 256; ++i)
        {
            const float v = 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 110.0 * (b * 256 + i) / 48000.0);
            buf.setSample (0, i, v);
            buf.setSample (1, i, v);
        }
        midi.clear();
        if (b == 10) midi.addEvent (MidiMessage::controllerEvent (1, 80, 127), 0);
        plugin->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
            {
                finite &= std::isfinite (buf.getSample (c, i));
                peak = std::max (peak, std::abs (buf.getSample (c, i)));
            }
        if (b % 20 == 0) pump (5);
    }
    pump (200);
    CHECK (finite, "procesa sin NaN/Inf");
    CHECK (peak > 0.01f, "sale sonido");
    CHECK (delayBefore >= 0.0f && delayBefore < 0.5f, "el Delay arranca apagado");
    CHECK (paramValue (*plugin, "Delay") > 0.5f, "el switch MIDI asignado (CC 80) prendió el Delay");

    // Automatización desde el host
    auto processOnce = [&]
    {
        for (int k = 0; k < 3; ++k) { MidiBuffer m; plugin->processBlock (buf, m); }
        pump (50);
    };
    setParam (*plugin, "Reverb", 1.0f);
    processOnce();
    CHECK (paramValue (*plugin, "Reverb") > 0.5f, "el host puede prender la reverb");

    // Estado del proyecto
    setParam (*plugin, "Graves", 0.9f);
    processOnce();
    MemoryBlock state;
    plugin->getStateInformation (state);
    CHECK (state.getSize() > 100, "guarda estado del proyecto");
    setParam (*plugin, "Graves", 0.1f);
    processOnce();
    plugin->setStateInformation (state.getData(), (int) state.getSize());
    processOnce();
    CHECK (std::abs (paramValue (*plugin, "Graves") - 0.9f) < 0.02f, "restaura estado del proyecto");

    // Editor
    if (auto* ed = plugin->createEditorIfNeeded())
    {
        CHECK (ed->getWidth() >= 1000, "abre la interfaz");
        pump (300);
        delete ed;
    }

    plugin->releaseResources();
    plugin = nullptr;
    pump (100);
    std::printf (failures == 0 ? "\nTODO OK\n" : "\n%d FALLAS\n", failures);
    return failures == 0 ? 0 : 1;
}
