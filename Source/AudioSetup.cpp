#include "AudioSetup.h"

namespace
{
    bool looksLikeLine6 (const juce::String& name)
    {
        return name.containsIgnoreCase ("line 6") || name.containsIgnoreCase ("line6")
            || name.containsIgnoreCase ("pod");
    }

    struct Candidate { juce::String type, device; int score = -1; };

    Candidate findBest (juce::AudioDeviceManager& dm)
    {
        Candidate best;
        for (auto* type : dm.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            const bool isAsio = type->getTypeName().containsIgnoreCase ("ASIO");
            for (auto& name : type->getDeviceNames (false))
            {
                int score = 0;
                if (isAsio) score += 10;
                if (looksLikeLine6 (name)) score += 20;
                if (name.containsIgnoreCase ("ASIO4ALL")) score -= 5; // genérico: último recurso
                if (score > best.score)
                    best = { type->getTypeName(), name, score };
            }
        }
        return best;
    }
}

juce::String AudioSetup::applyRecommended (juce::AudioDeviceManager& dm)
{
    const auto best = findBest (dm);
    if (best.score < 0)
        return juce::String (juce::CharPointer_UTF8 ("No encontr\303\251 ninguna placa de audio."));

    dm.setCurrentAudioDeviceType (best.type, true);

    auto setup = dm.getAudioDeviceSetup();
    setup.inputDeviceName  = best.device;
    setup.outputDeviceName = best.device;
    setup.useDefaultInputChannels  = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    setup.inputChannels.setRange (0, 2, true);
    setup.outputChannels.clear();
    setup.outputChannels.setRange (0, 2, true);
    setup.sampleRate = 48000.0;
    setup.bufferSize = 128;

    auto err = dm.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty())
        return err;

    // Si la placa no acepta 48 kHz o 128, quedarse con lo más cercano que ofrezca.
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
