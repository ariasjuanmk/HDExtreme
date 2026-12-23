#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>
#include <vector>

#include "Params.h"

namespace nam { class DSP; }

// Pedalera completa:
//   entrada -> puerta -> PEDAL (NAM) -> booster -> AMPLI (NAM) -> EQ -> IR de caja -> compresor -> delay -> reverb -> salida
// Mono hasta el delay; delay y reverb salen en estéreo.
// process() es seguro para tiempo real (sin memoria nueva ni bloqueos).
class Engine
{
public:
    Engine();
    ~Engine();

    // Llamar con el audio detenido (p.ej. en audioDeviceAboutToStart).
    void prepare (double sampleRate, int maxBlockSize);

    // Hilo de audio. 'left' trae la guitarra (mono) y sale con el canal izquierdo;
    // 'right' recibe el canal derecho.
    void process (float* left, float* right, int numSamples) noexcept;

    // Carga de archivos: desde la interfaz o un hilo de fondo (nunca desde el de audio).
    juce::Result loadAmp (const juce::File& namFile)   { return loadModel (amp, namFile, true); }
    void clearAmp()                                    { clearModel (amp); }
    juce::Result loadPedal (const juce::File& namFile) { return loadModel (pedal, namFile, false); }
    void clearPedal()                                  { clearModel (pedal); }
    juce::Result loadIR (const juce::File& wavFile);
    void clearIR();

    juce::File getAmpFile() const   { return getFile (amp); }
    juce::File getPedalFile() const { return getFile (pedal); }
    juce::File getIRFile() const;

    // Texto de aviso si la frecuencia de la placa no coincide con la del modelo.
    juce::String getAmpWarning() const;
    double getSampleRate() const { return sampleRate; }

    ParamSet params;

    // Medidores (picos lineales) para la interfaz.
    std::atomic<float> inputPeak  { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<bool>  gateIsOpen { false };
    std::atomic<float> compReductionDb { 0.0f };

private:
    void updateFilters() noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 512;
    bool prepared = false;

    // Modelos NAM: ampli y pedal (misma mecánica)
    struct ModelSlot
    {
        mutable juce::SpinLock lock;
        std::unique_ptr<nam::DSP> model;
        double rate = 48000.0;
        float gain = 1.0f;
        juce::File file;
    };
    ModelSlot amp, pedal;
    juce::Result loadModel (ModelSlot&, const juce::File&, bool normaliseLoudness);
    void clearModel (ModelSlot&);
    juce::File getFile (const ModelSlot&) const;
    void runModel (ModelSlot&, float* x, int n) noexcept;
    std::vector<double> namIn, namOut;

    // IR
    juce::dsp::Convolution convolution;
    std::atomic<bool> irLoaded { false };
    juce::File irFile;
    mutable juce::CriticalSection fileLock;

    // Filtros
    juce::dsp::IIR::Filter<float> bassFilter, midFilter, trebleFilter, dcFilter, boostFilter;
    float lastBass = 1000.0f, lastMid = 1000.0f, lastTreble = 1000.0f, lastBoostTone = -1.0f;

    // Puerta
    float gateEnv = 0.0f, gateGain = 0.0f;
    bool gateOpen = false;

    // Compresor
    float compEnvDb = 0.0f;

    // Delay
    std::vector<float> delayBuf;
    int delayWrite = 0;
    float delayLp = 0.0f;
    juce::SmoothedValue<float> delaySamples;

    // Reverb
    juce::dsp::Reverb reverb;
    std::vector<float> revL, revR;

    juce::SmoothedValue<float> inGain, outGain, boostGain, volPedalGain;
    float limGain = 1.0f;
};
