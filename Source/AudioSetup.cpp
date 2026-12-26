#include "AudioSetup.h"

namespace
{
    bool looksLikeLine6 (const juce::String& name)
    {
        return name.containsIgnoreCase ("line 6") || name.containsIgnoreCase ("line6")
            || name.containsIgnoreCase ("pod");
    }

    struct Candidate { juce::String type, device, input; int score = -1; };

    // En Windows Audio (WASAPI) la entrada y la salida tienen nombres distintos:
    // "Altavoces (Line 6 POD HD300)" / "Micr\303\263fono (Line 6 POD HD300)". Buscar la entrada del mismo aparato.
    juce::String matchingInput (juce::AudioIODeviceType& type, const juce::String& output)
    {
        auto inputs = type.getDeviceNames (true);
        if (inputs.isEmpty()) return {};
        if (inputs.contains (output)) return output;
        auto inner = output.fromFirstOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false).trim();
        for (auto& in : inputs)
            if (inner.isNotEmpty() && in.containsIgnoreCase (inner)) return in;
        if (looksLikeLine6 (output))
            for (auto& in : inputs)
                if (looksLikeLine6 (in)) return in;
        return {};
    }

    std::vector<Candidate> rankAll (juce::AudioDeviceManager& dm)
    {
        std::vector<Candidate> all;
        for (auto* type : dm.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            const bool isAsio = type->getTypeName().containsIgnoreCase ("ASIO");
            const bool isExclusive = type->getTypeName().containsIgnoreCase ("Exclusive");
            for (auto& name : type->getDeviceNames (false))
            {
                const auto input = type->hasSeparateInputsAndOutputs() ? matchingInput (*type, name) : name;
                if (input.isEmpty()) continue;   // sin entrada no sirve para guitarra
                int score = 0;
                if (isAsio) score += 10;
                else if (isExclusive) score += 5;   // WASAPI exclusivo: latencia baja sin ASIO
                if (looksLikeLine6 (name)) score += 20;
                if (name.containsIgnoreCase ("hd300") || name.containsIgnoreCase ("hd 300")) score += 15; // el modelo exacto primero
                if (name.containsIgnoreCase ("ASIO4ALL")) score -= 5; // generico: ultimo recurso
                all.push_back ({ type->getTypeName(), name, input, score });
            }
        }
        std::stable_sort (all.begin(), all.end(), [] (const Candidate& a, const Candidate& b) { return a.score > b.score; });
        return all;
    }

    juce::String tryOpen (juce::AudioDeviceManager& dm, const Candidate& c)
    {
        dm.setCurrentAudioDeviceType (c.type, true);
        auto setup = dm.getAudioDeviceSetup();
        setup.inputDeviceName  = c.input;
        setup.outputDeviceName = c.device;
        setup.useDefaultInputChannels  = false;
        setup.useDefaultOutputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (0, 2, true);
        setup.outputChannels.clear();
        setup.outputChannels.setRange (0, 2, true);
        setup.sampleRate = 48000.0;
        setup.bufferSize = 128;

        auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isEmpty() && dm.getCurrentAudioDevice() == nullptr)
            err = "no se pudo abrir";
        if (err.isNotEmpty())
            return err;

        // Si la placa no acepta 48 kHz o 128, quedarse con lo mas cercano que ofrezca.
        if (auto* dev = dm.getCurrentAudioDevice())
        {
            auto s = dm.getAudioDeviceSetup();
            bool changed = false;
            if (! dev->getAvailableSampleRates().contains (48000.0))
            {
                s.sampleRate = dev->getCurrentSampleRate();
                changed = true;
            }
            if (! dev->getAvailableBufferSizes().contains (128))
            {
                int bestSize = dev->getDefaultBufferSize();
                for (auto b : dev->getAvailableBufferSizes())
                    if (std::abs (b - 128) < std::abs (bestSize - 128))
                        bestSize = b;
                s.bufferSize = bestSize;
                changed = true;
            }
            if (changed)
                dm.setAudioDeviceSetup (s, true);
        }
        return {};
    }
}

juce::String AudioSetup::applyRecommended (juce::AudioDeviceManager& dm)
{
    const auto all = rankAll (dm);
    if (all.empty())
        return juce::String (juce::CharPointer_UTF8 ("No encontr\303\251 ninguna placa de audio."));

    juce::StringArray failed;
    bool line6Failed = false;
    for (auto& c : all)
    {
        if (tryOpen (dm, c).isEmpty())
        {
            if (! line6Failed || looksLikeLine6 (c.device))
                return {};
            // Abrio otra placa: avisar por que no se uso el POD (no es un error, ya hay sonido).
            return juce::String (juce::CharPointer_UTF8 ("Aviso: el driver del POD no abri\303\263 (")) + failed.joinIntoString (", ")
                 + juce::String (juce::CharPointer_UTF8 ("), uso ")) + c.device
                 + juce::String (juce::CharPointer_UTF8 (". Si Windows bloque\303\263 L6PODHD364.sys, desactiv\303\241 Integridad de memoria y reinici\303\241; "
                                                         "si no, cerr\303\241 otros programas de audio (Reaper, Cubase) y reconect\303\241 el POD."));
        }
        failed.add (c.device);
        if (looksLikeLine6 (c.device)) line6Failed = true;
    }

    return juce::String (juce::CharPointer_UTF8 ("No pude abrir ninguna placa (")) + failed.joinIntoString (", ")
         + juce::String (juce::CharPointer_UTF8 ("). Cerr\303\241 otros programas de audio, reconect\303\241 el POD y prob\303\241 de nuevo. "
                                                 "Si Windows bloque\303\263 L6PODHD364.sys, desactiv\303\241 Integridad de memoria y reinici\303\241."));
}

juce::String AudioSetup::open (juce::AudioDeviceManager& dm, const juce::XmlElement* saved)
{
    if (saved != nullptr)
    {
        auto err = dm.initialise (2, 2, saved, false);
        if (err.isEmpty() && dm.getCurrentAudioDevice() != nullptr)
            return {};
    }

    auto err = dm.initialise (2, 2, nullptr, false);
    auto rec = applyRecommended (dm);
    if (dm.getCurrentAudioDevice() != nullptr)
        return {};
    return rec.isNotEmpty() ? rec : err;
}

juce::String AudioSetup::describe (juce::AudioDeviceManager& dm)
{
    auto* dev = dm.getCurrentAudioDevice();
    if (dev == nullptr)
        return "Sin placa de audio";

    const double sr = dev->getCurrentSampleRate();
    const int bs = dev->getCurrentBufferSizeSamples();
    const double latMs = sr > 0 ? 1000.0 * (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples() + 2 * bs) / sr
                                : 0.0;
    return dm.getCurrentAudioDeviceType() + juce::String (juce::CharPointer_UTF8 ("  \302\267  ")) + dev->getName() + juce::String (juce::CharPointer_UTF8 ("  \302\267  "))
         + juce::String (sr / 1000.0, 1) + juce::String (juce::CharPointer_UTF8 (" kHz  \302\267  ")) + juce::String (bs) + juce::String (juce::CharPointer_UTF8 (" muestras  \302\267  ~"))
         + juce::String (latMs, 1) + " ms ida y vuelta";
}

bool AudioSetup::isLine6 (juce::AudioDeviceManager& dm)
{
    auto* dev = dm.getCurrentAudioDevice();
    return dev != nullptr && looksLikeLine6 (dev->getName());
}
