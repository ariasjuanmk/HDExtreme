#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

namespace AudioSetup
{
    // Abre la placa de audio. Si hay una configuración guardada la usa; si no,
    // busca el driver ASIO de Line 6 / POD (o cualquier ASIO) y lo deja en 48 kHz / 128.
    // Devuelve un texto vacío si salió bien, o el error.
    juce::String open (juce::AudioDeviceManager& dm, const juce::XmlElement* savedState);

    // Fuerza la configuración recomendada para el POD HD300 (u otra placa ASIO).
    juce::String applyRecommended (juce::AudioDeviceManager& dm);

    // "ASIO · Line 6 POD HD300 · 48 kHz · 128 muestras (2.7 ms)"
    juce::String describe (juce::AudioDeviceManager& dm);

    // true si el dispositivo actual parece ser un POD / Line 6.
    bool isLine6 (juce::AudioDeviceManager& dm);
}
