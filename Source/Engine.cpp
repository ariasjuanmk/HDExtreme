#include "Engine.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/container.h"
#include "NAM/convnet.h"
#include "NAM/linear.h"
#include "NAM/lstm.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"
#include "NAM/wavenet/slimmable.h"

#include <cmath>

namespace
{
    // Nivel al que se normalizan los modelos que traen dato de sonoridad
    // (mismo criterio que el plugin oficial de NAM).
    constexpr double kTargetLoudnessDb = -18.0;

    inline float peakOf (const float* x, int n) noexcept
    {
        float p = 0.0f;
        for (int i = 0; i < n; ++i)
            p = std::max (p, std::abs (x[i]));
        return p;
    }

    inline void updatePeak (std::atomic<float>& meter, float blockPeak) noexcept
    {
        const float prev = meter.load (std::memory_order_relaxed) * 0.85f;
        meter.store (std::max (prev, blockPeak), std::memory_order_relaxed);
    }

    inline float coef (double seconds, double sr) noexcept
    {
        return 1.0f - (float) std::exp (-1.0 / (seconds * sr));
    }
}

Engine::Engine()
{
    // Los tipos de modelo NAM se registran con objetos estáticos. Al enlazar como
    // biblioteca estática (plugin), el enlazador puede descartarlos: estas referencias
    // obligan a incluirlos (WaveNet, LSTM, etc.).
    using Fn = std::unique_ptr<nam::ModelConfig> (*) (const nlohmann::json&, double);
    static volatile Fn keep[] = { &nam::container::create_config, &nam::convnet::create_config,
                                  &nam::linear::create_config, &nam::lstm::create_config,
                                  &nam::sequential::create_config, &nam::wavenet::create_config,
                                  &nam::slimmable_wavenet::create_config };
    juce::ignoreUnused (keep[0]);
}
Engine::~Engine() = default;

void Engine::prepare (double newRate, int newMaxBlock)
{
    sampleRate = newRate > 0 ? newRate : 48000.0;
    maxBlock   = juce::jmax (32, newMaxBlock);

    namIn.assign ((size_t) maxBlock, 0.0);
    namOut.assign ((size_t) maxBlock, 0.0);
    revL.assign ((size_t) maxBlock, 0.0f);
    revR.assign ((size_t) maxBlock, 0.0f);

    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 1 };
    convolution.prepare (spec);
    convolution.reset();

    for (auto* f : { &bassFilter, &midFilter, &trebleFilter, &dcFilter, &boostFilter })
    {
        f->coefficients = new juce::dsp::IIR::Coefficients<float> (1.0f, 0.0f, 1.0f, 0.0f);
        f->prepare (spec);
        f->reset();
    }
    *dcFilter.coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass (sampleRate, 30.0f);
    lastBass = lastMid = lastTreble = 1000.0f;
    lastBoostTone = -1.0f;
    updateFilters();

    inGain.reset (sampleRate, 0.02);
    outGain.reset (sampleRate, 0.02);
    boostGain.reset (sampleRate, 0.02);
    volPedalGain.reset (sampleRate, 0.03);
    volPedalGain.setCurrentAndTargetValue (std::pow (params.get (P::volPedal) / 100.0f, 2.0f));
    limGain = 1.0f;
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.get (P::inputDb)));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.get (P::outputDb)));
    boostGain.setCurrentAndTargetValue (params.on (P::boostOn) ? juce::Decibels::decibelsToGain (params.get (P::boostDb)) : 1.0f);

    gateEnv = 0.0f; gateGain = 0.0f; gateOpen = false;
    compEnvDb = 0.0f;

    delayBuf.assign ((size_t) (sampleRate * 2.0) + 4, 0.0f);
    delayWrite = 0;
    delayLp = 0.0f;
    delaySamples.reset (sampleRate, 0.15);
    delaySamples.setCurrentAndTargetValue ((float) (params.get (P::delayMs) * 0.001 * sampleRate));

    reverb.prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
    reverb.reset();

    for (auto* slot : { &amp, &pedal })
    {
        const juce::SpinLock::ScopedLockType sl (slot->lock);
        if (slot->model != nullptr)
            slot->model->Reset (sampleRate, maxBlock);
    }
    prepared = true;
}

void Engine::updateFilters() noexcept
{
    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    const float b = params.get (P::bassDb);
    const float m = params.get (P::midDb);
    const float t = params.get (P::trebleDb);
    const float bt = params.get (P::boostTone);
    const auto sr = sampleRate;

    if (b != lastBass)   { *bassFilter.coefficients   = AC::makeLowShelf (sr, 120.0f, 0.707f, juce::Decibels::decibelsToGain (b)); lastBass = b; }
    if (m != lastMid)    { *midFilter.coefficients    = AC::makePeakFilter (sr, 750.0f, 0.8f, juce::Decibels::decibelsToGain (m)); lastMid = m; }
    if (t != lastTreble) { *trebleFilter.coefficients = AC::makeHighShelf (sr, 3500.0f, 0.707f, juce::Decibels::decibelsToGain (t)); lastTreble = t; }
    if (bt != lastBoostTone)
    {
        // 0 % = booster plano; 100 % = corta graves como un Tube Screamer (ajusta el ampli).
        const float fc = 60.0f * std::pow (900.0f / 60.0f, bt / 100.0f);
        *boostFilter.coefficients = AC::makeFirstOrderHighPass (sr, fc);
        lastBoostTone = bt;
    }
}

void Engine::process (float* x, float* right, int numSamples) noexcept
{
    if (! prepared || numSamples <= 0)
        return;

    // Bloques más grandes que lo preparado: dividir.
    if (numSamples > maxBlock)
    {
        for (int s = 0; s < numSamples; s += maxBlock)
            process (x + s, right + s, std::min (maxBlock, numSamples - s));
        return;
    }

    const double sr = sampleRate;
    inGain.setTargetValue (juce::Decibels::decibelsToGain (params.get (P::inputDb)));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (params.get (P::outputDb)));
    boostGain.setTargetValue (params.on (P::boostOn) ? juce::Decibels::decibelsToGain (params.get (P::boostDb)) : 1.0f);
    updateFilters();

    float* chans[] = { x };
    juce::dsp::AudioBlock<float> block (chans, 1, (size_t) numSamples);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // 1) Entrada
    for (int i = 0; i < numSamples; ++i)
        x[i] *= inGain.getNextValue();
    updatePeak (inputPeak, peakOf (x, numSamples));

    // 2) Puerta de ruido (histéresis de 6 dB)
    if (params.on (P::gateOn))
    {
        const float openThr  = juce::Decibels::decibelsToGain (params.get (P::gateDb));
        const float closeThr = openThr * 0.5f;
        const float envRel   = (float) std::exp (-1.0 / (0.050 * sr));
        const float attack   = coef (0.001, sr);
        const float release  = coef (0.080, sr);
        for (int i = 0; i < numSamples; ++i)
        {
            gateEnv = std::max (std::abs (x[i]), gateEnv * envRel);
            if (! gateOpen && gateEnv > openThr) gateOpen = true;
            if (gateOpen && gateEnv < closeThr)  gateOpen = false;
            gateGain += ((gateOpen ? 1.0f : 0.0f) - gateGain) * (gateOpen ? attack : release);
            x[i] *= gateGain;
        }
        gateIsOpen.store (gateOpen, std::memory_order_relaxed);
    }
    else
        gateIsOpen.store (true, std::memory_order_relaxed);

    // 3) Pedal NAM (captura de un pedal real, antes del booster y del ampli)
    if (params.on (P::pedalOn))
        runModel (pedal, x, numSamples);

    // 3b) Booster (antes del ampli)
    if (params.on (P::boostOn) || boostGain.isSmoothing())
    {
        const bool on = params.on (P::boostOn);
        if (on) boostFilter.process (ctx);
        for (int i = 0; i < numSamples; ++i)
            x[i] *= boostGain.getNextValue();
    }
    else
        boostFilter.reset();

    // 4) Ampli (NAM). Si justo se está cambiando el modelo, deja pasar la señal.
    if (params.on (P::ampOn))
        runModel (amp, x, numSamples);

    // 5) EQ
    dcFilter.process (ctx);
    if (params.on (P::eqOn))
    {
        bassFilter.process (ctx);
        midFilter.process (ctx);
        trebleFilter.process (ctx);
    }

    // 6) IR de caja
    if (irLoaded.load (std::memory_order_relaxed) && params.on (P::irOn))
        convolution.process (ctx);

    // 7) Compresor (detector de pico, ataque 5 ms, liberación 120 ms, rodilla suave)
    if (params.on (P::compOn))
    {
        const float thr    = params.get (P::compThresh);
        const float ratio  = params.get (P::compRatio);
        const float makeup = juce::Decibels::decibelsToGain (params.get (P::compMakeup));
        const float att = coef (0.005, sr), rel = coef (0.120, sr);
        const float knee = 6.0f;
        float maxRed = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float lvl = juce::Decibels::gainToDecibels (std::abs (x[i]), -100.0f);
            const float over = lvl - thr;
            float red = 0.0f;
            if (over > knee * 0.5f)       red = over * (1.0f - 1.0f / ratio);
            else if (over > -knee * 0.5f) red = (1.0f - 1.0f / ratio) * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
            compEnvDb += (red - compEnvDb) * (red > compEnvDb ? att : rel);
            x[i] *= juce::Decibels::decibelsToGain (-compEnvDb) * makeup;
            maxRed = std::max (maxRed, compEnvDb);
        }
        compReductionDb.store (maxRed, std::memory_order_relaxed);
    }
    else
        compReductionDb.store (0.0f, std::memory_order_relaxed);

    // 7b) Pedal de volumen (antes del delay: las repeticiones siguen sonando al bajarlo)
    {
        volPedalGain.setTargetValue (std::pow (params.get (P::volPedal) / 100.0f, 2.0f));
        if (volPedalGain.isSmoothing() || volPedalGain.getTargetValue() < 0.9999f)
            for (int i = 0; i < numSamples; ++i)
                x[i] *= volPedalGain.getNextValue();
    }

    // 8) Delay (las repeticiones siguen sonando al apagarlo)
    {
        const bool on = params.on (P::delayOn);
        const float fb  = params.get (P::delayFb) / 100.0f;
        const float mix = params.get (P::delayMix) / 100.0f;
        const float fc  = 1500.0f * std::pow (12000.0f / 1500.0f, params.get (P::delayTone) / 100.0f);
        const float lpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * fc / (float) sr);
        delaySamples.setTargetValue ((float) (params.get (P::delayMs) * 0.001 * sr));
        const int size = (int) delayBuf.size();

        for (int i = 0; i < numSamples; ++i)
        {
            const float d = juce::jlimit (1.0f, (float) size - 2.0f, delaySamples.getNextValue());
            float rp = (float) delayWrite - d;
            if (rp < 0) rp += (float) size;
            const int i0 = (int) rp;
            const int i1 = (i0 + 1) % size;
            const float frac = rp - (float) i0;
            const float echo = delayBuf[(size_t) i0] + frac * (delayBuf[(size_t) i1] - delayBuf[(size_t) i0]);
            delayLp += lpA * (echo - delayLp);
            const float in = on ? x[i] : 0.0f;
            delayBuf[(size_t) delayWrite] = std::tanh (in + delayLp * fb); // saturación suave tipo analógico
            delayWrite = (delayWrite + 1) % size;
            x[i] += delayLp * mix;
        }
    }

    // 9) Reverb (estéreo; la cola sigue sonando al apagarla)
    {
        const bool on = params.on (P::revOn);
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize   = 0.3f + 0.68f * params.get (P::revSize) / 100.0f;
        rp.damping    = params.get (P::revDamp) / 100.0f;
        rp.wetLevel   = params.get (P::revMix) / 100.0f * 0.6f;
        rp.dryLevel   = 0.0f;
        rp.width      = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        for (int i = 0; i < numSamples; ++i)
            revL[(size_t) i] = revR[(size_t) i] = on ? x[i] : 0.0f;
        float* rch[] = { revL.data(), revR.data() };
        juce::dsp::AudioBlock<float> rb (rch, 2, (size_t) numSamples);
        juce::dsp::ProcessContextReplacing<float> rctx (rb);
        reverb.process (rctx);
        for (int i = 0; i < numSamples; ++i)
        {
            right[i] = x[i] + revR[(size_t) i];
            x[i]     = x[i] + revL[(size_t) i];
        }
    }

    // 10) Salida: volumen, mono/estéreo y limitador (pensado para mandar directo a la consola)
    const bool mono = params.on (P::outMono);
    const bool limit = params.on (P::limiterOn);
    const float ceiling = 0.891f;                                   // -1 dBFS
    const float limRelease = coef (0.080, sr);
    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = outGain.getNextValue();
        float l = x[i] * g, r = right[i] * g;
        if (mono) { const float m = 0.5f * (l + r); l = r = m; }
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        if (limit)
        {
            const float p = std::max (std::abs (l), std::abs (r));
            const float target = p > ceiling ? ceiling / p : 1.0f;
            limGain = std::min (target, limGain + (1.0f - limGain) * limRelease); // ataque instantáneo, liberación suave
            l *= limGain; r *= limGain;
        }
        x[i] = juce::jlimit (-1.5f, 1.5f, l);
        right[i] = juce::jlimit (-1.5f, 1.5f, r);
        peak = std::max (peak, std::max (std::abs (x[i]), std::abs (right[i])));
    }
    updatePeak (outputPeak, peak);
}

void Engine::runModel (ModelSlot& slot, float* x, int numSamples) noexcept
{
    // Si justo se está cambiando el modelo, se deja pasar la señal.
    const juce::SpinLock::ScopedTryLockType tl (slot.lock);
    if (! tl.isLocked() || slot.model == nullptr)
        return;
    for (int i = 0; i < numSamples; ++i)
        namIn[(size_t) i] = (double) x[i];
    double* inPtr  = namIn.data();
    double* outPtr = namOut.data();
    slot.model->process (&inPtr, &outPtr, numSamples);
    for (int i = 0; i < numSamples; ++i)
        x[i] = (float) namOut[(size_t) i] * slot.gain;
}

juce::Result Engine::loadModel (ModelSlot& slot, const juce::File& file, bool normaliseLoudness)
{
    if (! file.existsAsFile())
        return juce::Result::fail ("No existe el archivo: " + file.getFullPathName());

    std::unique_ptr<nam::DSP> newModel;
    try
    {
        newModel = nam::get_dsp (std::filesystem::path (file.getFullPathName().toWideCharPointer()));
    }
    catch (const std::exception& e)
    {
        return juce::Result::fail ("No pude abrir el modelo (" + juce::String (e.what()) + ")");
    }
    if (newModel == nullptr)
        return juce::Result::fail (juce::String (juce::CharPointer_UTF8 ("El archivo no es un modelo NAM v\xc3\xa1lido.")));

    const double expected = newModel->GetExpectedSampleRate();
    float gain = 1.0f;
    // Los amplis se normalizan en volumen; los pedales no (cambiaría cuánto empujan al ampli).
    if (normaliseLoudness && newModel->HasLoudness())
        gain = (float) std::pow (10.0, (kTargetLoudnessDb - newModel->GetLoudness()) / 20.0);

    newModel->Reset (sampleRate, maxBlock); // fuera del candado: puede tardar

    {
        const juce::SpinLock::ScopedLockType sl (slot.lock);
        std::swap (slot.model, newModel);
        slot.rate = expected > 0 ? expected : 48000.0;
        slot.gain = gain;
    }
    {
        const juce::ScopedLock fl (fileLock);
        slot.file = file;
    }
    return juce::Result::ok(); // el modelo viejo se libera acá, fuera del hilo de audio
}

void Engine::clearModel (ModelSlot& slot)
{
    std::unique_ptr<nam::DSP> old;
    {
        const juce::SpinLock::ScopedLockType sl (slot.lock);
        std::swap (slot.model, old);
    }
    const juce::ScopedLock fl (fileLock);
    slot.file = juce::File();
}

juce::File Engine::getFile (const ModelSlot& slot) const
{
    const juce::ScopedLock fl (fileLock);
    return slot.file;
}

juce::Result Engine::loadIR (const juce::File& file)
{
    if (! file.existsAsFile())
        return juce::Result::fail ("No existe el archivo: " + file.getFullPathName());

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return juce::Result::fail (juce::String (juce::CharPointer_UTF8 ("El archivo no es un IR v\303\241lido (.wav).")));
    if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 5.0))
        return juce::Result::fail (juce::String (juce::CharPointer_UTF8 ("El IR es demasiado largo (m\303\241s de 5 segundos). \302\277Seguro que es un IR de caja?")));

    convolution.loadImpulseResponse (file,
                                     juce::dsp::Convolution::Stereo::no,
                                     juce::dsp::Convolution::Trim::yes,
                                     0,
                                     juce::dsp::Convolution::Normalise::yes);
    irLoaded = true;
    const juce::ScopedLock fl (fileLock);
    irFile = file;
    return juce::Result::ok();
}

void Engine::clearIR()
{
    irLoaded = false;
    const juce::ScopedLock fl (fileLock);
    irFile = juce::File();
}

juce::File Engine::getIRFile()  const { const juce::ScopedLock fl (fileLock); return irFile; }

juce::String Engine::getAmpWarning() const
{
    for (auto* slot : { &amp, &pedal })
    {
        double expected;
        bool hasModel;
        {
            const juce::SpinLock::ScopedLockType sl (slot->lock);
            expected = slot->rate;
            hasModel = slot->model != nullptr;
        }
        if (hasModel && std::abs (expected - sampleRate) > 1.0)
            return juce::String (slot == &amp ? "Este ampli" : "Este pedal") + " fue hecho a " + juce::String (expected / 1000.0, 1)
                 + juce::String (juce::CharPointer_UTF8 (" kHz y tu placa est\xc3\xa1 a "))
                 + juce::String (sampleRate / 1000.0, 1) + juce::String (juce::CharPointer_UTF8 (" kHz: va a sonar raro. Cambi\xc3\xa1 la frecuencia en Audio a "))
                 + juce::String ((int) expected) + ".";
    }
    return {};
}
