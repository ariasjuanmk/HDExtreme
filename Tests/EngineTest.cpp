// Prueba del motor sin placa de audio:
//   EngineTest <modelo.nam> [carpeta_temporal]
// Genera un IR sintético, procesa una señal de guitarra simulada y verifica
// que la salida sea válida, que la puerta funcione y que los presets/paquetes
// se guarden y se importen bien.

#include "Engine.h"
#include "Library.h"

#include <cmath>
#include <cstdio>
#include <chrono>

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) std::printf ("  ok   %s\n", msg); \
    else { std::printf ("  FAIL %s\n", msg); ++failures; } } while (0)

static juce::File makeTestIR (const juce::File& dir)
{
    // IR simple: impulso con decaimiento y paso bajo, estilo caja.
    const double sr = 48000.0;
    const int n = 2048;
    juce::AudioBuffer<float> ir (1, n);
    juce::Random rng (42);
    float lp = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float noise = (i == 0 ? 1.0f : (rng.nextFloat() * 2.0f - 1.0f) * 0.3f);
        lp += 0.2f * (noise - lp);
        ir.setSample (0, i, lp * std::exp (-(float) i / 300.0f));
    }
    auto f = dir.getChildFile ("caja_prueba.wav");
    f.deleteFile();
    juce::WavAudioFormat wav;
    auto* os = new juce::FileOutputStream (f);
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os, sr, 1, 24, {}, 0));
    if (writer == nullptr) delete os;
    if (writer) writer->writeFromAudioSampleBuffer (ir, 0, n);
    return f;
}

static float rms (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return (float) std::sqrt (s / (double) (to - from));
}

int main (int argc, char** argv)
{
    // (no hace falta inicializar la interfaz para el motor)
    if (argc < 2) { std::printf ("uso: EngineTest modelo.nam [carpeta]\n"); return 2; }

    juce::File model (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    juce::File work = argc > 2 ? juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]))
                               : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hdx_test");
    work.deleteRecursively();
    work.createDirectory();

    const double sr = 48000.0;
    const int block = 128;

    std::printf ("Motor:\n");
    Engine engine;
    engine.prepare (sr, block);

    auto r = engine.loadAmp (model);
    CHECK (r.wasOk(), ("carga del ampli: " + r.getErrorMessage()).toRawUTF8());
    CHECK (engine.getAmpWarning().isEmpty(), "sin aviso de frecuencia a 48 kHz");

    auto irFile = makeTestIR (work);
    r = engine.loadIR (irFile);
    CHECK (r.wasOk(), "carga del IR");
    // La convolución carga en segundo plano; damos tiempo.
    juce::Thread::sleep (500);

    // Señal: 1 s de silencio con un poco de ruido, 2 s de "acorde", 1 s de silencio.
    const int total = (int) sr * 4;
    std::vector<float> sig ((size_t) total);
    juce::Random rng (7);
    for (int i = 0; i < total; ++i)
    {
        const double t = i / sr;
        float v = (rng.nextFloat() * 2 - 1) * 0.0005f;          // ruido de fondo (-66 dB)
        if (t >= 1.0 && t < 3.0)
        {
            const double env = std::exp (-(t - 1.0) * 1.5);
            v += (float) (0.3 * env * (std::sin (2 * juce::MathConstants<double>::pi * 82.4 * t) + 0.6 * std::sin (2 * juce::MathConstants<double>::pi * 123.5 * t)
                                       + 0.4 * std::sin (2 * juce::MathConstants<double>::pi * 164.8 * t)));
        }
        sig[(size_t) i] = v;
    }

    engine.params.set (P::gateDb, -50.0f);
    std::vector<float> rightCh ((size_t) total);
    auto out = sig;
    // Prueba de cambio de ampli en pleno procesamiento (hilo aparte).
    std::atomic<bool> swapped { false };
    std::thread swapper ([&] { juce::Thread::sleep (5); engine.loadAmp (model); swapped = true; });

    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < total; pos += block)
        engine.process (out.data() + pos, rightCh.data() + pos, std::min (block, total - pos));
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    swapper.join();

    bool finite = true;
    for (auto v : out) finite &= std::isfinite (v);
    CHECK (finite, "salida sin NaN/Inf");
    CHECK (swapped.load(), "cambio de ampli mientras suena");

    const float noteRms = rms (out, (size_t) (sr * 1.1), (size_t) (sr * 1.6));
    const float quietRms = rms (out, (size_t) (sr * 0.3), (size_t) (sr * 0.9));
    std::printf ("       rms nota=%.4f  rms silencio=%.6f  tiempo real x%.1f\n",
                 noteRms, quietRms, 4.0 / secs);
    CHECK (noteRms > 0.005f, "hay sonido cuando se toca");
    CHECK (quietRms < noteRms * 0.01f, "la puerta corta el ruido en silencio");
    CHECK (4.0 / secs > 1.5, "procesa más rápido que tiempo real");

    // Bloques de tamaño raro y más grandes que el máximo
    std::vector<float> big (1000, 0.1f);
    std::vector<float> bigR (1000);
    engine.process (big.data(), bigR.data(), 1000);
    engine.process (big.data(), bigR.data(), 1);
    bool finite2 = true; for (auto v : big) finite2 &= std::isfinite (v);
    CHECK (finite2, "bloques de 1000 y 1 muestras");

    // Ampli apagado + IR apagado = pasa casi limpio
    engine.params.set (P::ampOn, 0); engine.params.set (P::irOn, 0); engine.params.set (P::gateOn, 0); engine.params.set (P::eqOn, 0);
    std::vector<float> dry (480);
    float maxErr = 0;
    for (int k = 0; k < 20; ++k)
    {
        for (int i = 0; i < 480; ++i) dry[(size_t) i] = 0.25f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * (k * 480 + i) / sr);
        auto ref = dry;
        std::vector<float> dr (480);
        engine.process (dry.data(), dr.data(), 480);
        if (k > 10) for (int i = 0; i < 480; ++i) maxErr = std::max (maxErr, std::abs (dry[(size_t) i] - ref[(size_t) i]));
    }
    CHECK (maxErr < 0.02f, "bypass deja pasar la señal (EQ plano)");

    // Pedales: delay y reverb dejan cola, compresor reduce, booster sube
    {
        Engine e;
        e.params.set (P::gateOn, 0); e.params.set (P::ampOn, 0); e.params.set (P::irOn, 0);
        e.params.set (P::delayOn, 1); e.params.set (P::delayMs, 100); e.params.set (P::delayMix, 50);
        e.prepare (sr, block);
        std::vector<float> L ((size_t) sr), R ((size_t) sr);
        for (int i = 0; i < 480; ++i) L[(size_t) i] = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440.0 * i / sr);
        for (int pos = 0; pos < (int) sr; pos += block) e.process (L.data() + pos, R.data() + pos, block);
        const float echo = rms (L, (size_t) (0.1 * sr), (size_t) (0.11 * sr));
        CHECK (echo > 0.02f, "delay repite a los 100 ms");

        Engine e2; e2.prepare (sr, block);
        e2.params.set (P::gateOn, 0); e2.params.set (P::ampOn, 0); e2.params.set (P::irOn, 0);
        e2.params.set (P::revOn, 1); e2.params.set (P::revMix, 60);
        std::vector<float> L2 ((size_t) sr), R2 ((size_t) sr);
        for (int i = 0; i < 480; ++i) L2[(size_t) i] = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440.0 * i / sr);
        for (int pos = 0; pos < (int) sr; pos += block) e2.process (L2.data() + pos, R2.data() + pos, block);
        const float tail = rms (L2, (size_t) (0.3 * sr), (size_t) (0.5 * sr));
        bool differ = false; for (size_t i = 4800; i < 9600; ++i) differ |= std::abs (L2[i] - R2[i]) > 1e-4f;
        CHECK (tail > 0.001f, "reverb deja cola");
        CHECK (differ, "reverb en estéreo");

        auto levelWith = [&] (int pedal, float on)
        {
            Engine e3; e3.prepare (sr, block);
            e3.params.set (P::gateOn, 0); e3.params.set (P::ampOn, 0); e3.params.set (P::irOn, 0);
            e3.params.set (P::compMakeup, 0);
            e3.params.set (pedal, on);
            std::vector<float> a ((size_t) sr / 2), b ((size_t) sr / 2);
            for (size_t i = 0; i < a.size(); ++i) a[i] = 0.7f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * (double) i / sr);
            for (int pos = 0; pos < (int) a.size(); pos += block) e3.process (a.data() + pos, b.data() + pos, std::min (block, (int) a.size() - pos));
            return rms (a, a.size() / 2, a.size());
        };
        CHECK (levelWith (P::compOn, 1) < levelWith (P::compOn, 0) * 0.6f, "compresor baja los picos");
        CHECK (levelWith (P::boostOn, 1) > levelWith (P::boostOn, 0) * 1.5f, "booster sube el nivel");
    }

    // Archivo inválido
    auto bad = work.getChildFile ("roto.nam"); bad.replaceWithText ("{ no es json");
    CHECK (engine.loadAmp (bad).failed(), "rechaza un .nam roto");
    CHECK (engine.loadIR (bad).failed(), "rechaza un IR que no es audio");

    // Frecuencia distinta
    Engine e44; e44.prepare (44100.0, 256); e44.loadAmp (model);
    CHECK (e44.getAmpWarning().isNotEmpty(), "avisa si la placa está a 44.1 kHz");

    std::printf ("Biblioteca:\n");
    Library lib (work.getChildFile ("Lib"));
    juce::File copiedAmp, copiedIR;
    CHECK (lib.addFile (model, copiedAmp).wasOk(), "agrega ampli");
    CHECK (lib.addFile (irFile, copiedIR).wasOk(), "agrega IR");
    CHECK (lib.listAmps().size() == 1 && lib.listIRs().size() == 1, "lista amplis e IRs");
    juce::File again; lib.addFile (model, again);
    CHECK (lib.listAmps().size() == 1, "no duplica un archivo idéntico");

    Preset p;
    p.name = "Rítmica / pesada"; p.author = "Prueba";
    p.ampFile = copiedAmp.getFileName(); p.irFile = copiedIR.getFileName();
    p[P::bassDb] = 3; p[P::trebleDb] = -2; p[P::gateDb] = -55; p[P::delayOn] = 1;
    juce::File presetFile;
    CHECK (lib.savePreset (p, presetFile).wasOk(), "guarda preset (nombre con /)");
    Preset q;
    CHECK (lib.loadPreset (presetFile, q).wasOk() && q[P::bassDb] == 3 && q[P::delayOn] == 1 && q.ampFile == p.ampFile, "relee el preset");

    auto pack = work.getChildFile ("compartir.hdextreme");
    CHECK (lib.exportPack (p, pack).wasOk() && pack.getSize() > 0, "exporta paquete");

    Library lib2 (work.getChildFile ("Lib2"));
    Preset imp;
    r = lib2.importPack (pack, imp);
    CHECK (r.wasOk(), ("importa paquete en otra biblioteca " + r.getErrorMessage()).toRawUTF8());
    CHECK (lib2.findAmp (imp.ampFile).existsAsFile() && lib2.findIR (imp.irFile).existsAsFile(),
           "el paquete trae ampli e IR");
    CHECK (lib2.listPresets().size() == 1 && imp[P::trebleDb] == -2, "el preset importado conserva ajustes");

    // Paquete malicioso con rutas raras
    {
        juce::ZipFile::Builder zb;
        auto evil = work.getChildFile ("evil.hdxpreset");
        evil.replaceWithText (R"({"name":"x","amp":"../../hack.nam","params":{"bassDb":999}})");
        zb.addFile (evil, 6, "../../../preset.hdxpreset");
        auto evilPack = work.getChildFile ("evil.hdextreme");
        { juce::FileOutputStream os (evilPack); zb.writeToStream (os, nullptr); }
        Preset ep;
        Library lib3 (work.getChildFile ("Lib3"));
        lib3.importPack (evilPack, ep);
        CHECK (! work.getParentDirectory().getChildFile ("preset.hdxpreset").exists()
               && ! ep.ampFile.contains ("/") && ep[P::bassDb] <= 12, "paquete con rutas peligrosas se neutraliza");
    }

    // Pedal NAM antes del ampli
    {
        Engine e; e.prepare (sr, block);
        e.params.set (P::gateOn, 0); e.params.set (P::irOn, 0); e.params.set (P::ampOn, 0);
        CHECK (e.loadPedal (model).wasOk(), "carga un pedal NAM");
        std::vector<float> a ((size_t) sr / 4), b ((size_t) sr / 4), dry ((size_t) sr / 4);
        for (size_t i = 0; i < a.size(); ++i) dry[i] = a[i] = 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 220.0 * (double) i / sr);
        for (int pos = 0; pos < (int) a.size(); pos += block) e.process (a.data() + pos, b.data() + pos, std::min (block, (int) a.size() - pos));
        float diff = 0; for (size_t i = a.size() / 2; i < a.size(); ++i) diff = std::max (diff, std::abs (a[i] - dry[i]));
        bool fin = true; for (auto v : a) fin &= std::isfinite (v);
        CHECK (fin && diff > 0.01f, "el pedal cambia el sonido");
        // Referencia: el mismo motor sin pedal cargado
        Engine ref; ref.prepare (sr, block);
        ref.params.set (P::gateOn, 0); ref.params.set (P::irOn, 0); ref.params.set (P::ampOn, 0);
        auto r1 = dry; std::vector<float> rb (r1.size());
        for (int pos = 0; pos < (int) r1.size(); pos += block) ref.process (r1.data() + pos, rb.data() + pos, std::min (block, (int) r1.size() - pos));
        e.params.set (P::pedalOn, 0);
        std::copy (dry.begin(), dry.end(), a.begin());
        for (int pos = 0; pos < (int) a.size(); pos += block) e.process (a.data() + pos, b.data() + pos, std::min (block, (int) a.size() - pos));
        float diff2 = 0; for (size_t i = a.size() / 2; i < a.size(); ++i) diff2 = std::max (diff2, std::abs (a[i] - r1[i]));
        CHECK (diff2 < 0.02f, "pedal apagado = sin efecto");
    }

    // Lo bajado de TONE3000 no se redistribuye: viaja como referencia
    {
        Library lt (work.getChildFile ("LibT3K"));
        juce::File amp2, pedal2;
        lt.addFile (model, amp2);
        lt.addFile (model, pedal2, Library::Kind::pedal);
        CHECK (pedal2.isAChildOf (lt.getPedalsDir()), "un .nam puede ir a Pedales");
        Credit c; c.toneId = 1234; c.modelId = 5678; c.title = "JCM800"; c.creator = "alguien"; c.license = "cc-by";
        Library::writeCredit (amp2, c);
        CHECK (Library::readCredit (amp2).modelId == 5678 && Library::readCredit (amp2).describe().contains ("alguien"), "guarda y lee los créditos");
        Preset pt; pt.name = "Con T3K"; pt.ampFile = amp2.getFileName(); pt.pedalFile = pedal2.getFileName();
        auto pk = work.getChildFile ("t3k.hdextreme");
        int excluded = 0;
        CHECK (lt.exportPack (pt, pk, &excluded).wasOk() && excluded == 1, "exporta sin incluir el archivo de TONE3000");
        juce::ZipFile z (pk);
        bool hasAmp = false, hasPedal = false;
        for (int i = 0; i < z.getNumEntries(); ++i)
        {
            hasAmp   |= z.getEntry (i)->filename.startsWith ("amps/");
            hasPedal |= z.getEntry (i)->filename.startsWith ("pedales/");
        }
        CHECK (! hasAmp && hasPedal, "el paquete trae el pedal propio pero no el ampli de TONE3000");
        Library lr (work.getChildFile ("LibRecv"));
        Preset got;
        CHECK (lr.importPack (pk, got).wasOk() && got.ampRef.toneId == 1234 && got.ampRef.modelId == 5678
               && lr.findPedal (got.pedalFile).existsAsFile(), "quien lo recibe tiene la referencia para bajarlo");
    }

    std::printf (failures == 0 ? "\nTODO OK\n" : "\n%d FALLAS\n", failures);
    return failures == 0 ? 0 : 1;
}
