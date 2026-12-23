#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include "Params.h"

// Referencia a un tono de TONE3000 (para bajarlo con la cuenta de cada uno, sin redistribuirlo).
struct T3KRef
{
    int toneId = 0, modelId = 0;
    bool isSet() const { return toneId > 0; }
};

// Datos del autor de un archivo bajado de TONE3000 (se guardan al lado del archivo).
struct Credit
{
    int toneId = 0, modelId = 0;
    juce::String title, creator, license, url, modelName;
    bool isValid() const { return toneId > 0; }
    juce::String describe() const;   // "por Juan · CC BY · TONE3000"
};

// Un preset: qué ampli, pedal NAM e IR, y cómo están las perillas.
struct Preset
{
    juce::String name;
    juce::String author;
    juce::String notes;
    juce::String ampFile, pedalFile, irFile;   // solo nombres de archivo (se buscan en la biblioteca)
    T3KRef ampRef, pedalRef, irRef;            // si vienen de TONE3000
    std::array<float, P::count> values;        // todas las perillas y pedales
    int slot = -1;                             // ubicación como en el POD HD300: 0 = 1A ... 127 = 32D

    Preset() { for (int i = 0; i < P::count; ++i) values[(size_t) i] = P::info (i).def; }
    float& operator[] (int i) { return values[(size_t) i]; }
    float  operator[] (int i) const { return values[(size_t) i]; }

    juce::var toVar() const;
    static Preset fromVar (const juce::var& v);
};

// Biblioteca en Documentos/HD Extreme: Amps, Pedales, Cajas (IRs) y Presets.
class Library
{
public:
    enum class Kind { amp, pedal, cab };

    explicit Library (juce::File root = defaultRoot());

    static juce::File defaultRoot();

    juce::File getRoot() const       { return root; }
    juce::File getDir (Kind k) const;
    juce::File getAmpsDir() const    { return getDir (Kind::amp); }
    juce::File getPedalsDir() const  { return getDir (Kind::pedal); }
    juce::File getCabsDir() const    { return getDir (Kind::cab); }
    juce::File getPresetsDir() const { return root.getChildFile ("Presets"); }

    juce::Array<juce::File> list (Kind k) const;
    juce::Array<juce::File> listAmps() const    { return list (Kind::amp); }
    juce::Array<juce::File> listPedals() const  { return list (Kind::pedal); }
    juce::Array<juce::File> listIRs() const     { return list (Kind::cab); }
    juce::Array<juce::File> listPresets() const;

    static bool isAmpFile (const juce::File& f)    { return f.hasFileExtension ("nam"); }
    static bool isIRFile (const juce::File& f)     { return f.hasFileExtension ("wav"); }
    static bool isPresetFile (const juce::File& f) { return f.hasFileExtension ("hdxpreset"); }
    static bool isPackFile (const juce::File& f)   { return f.hasFileExtension ("hdextreme;zip"); }

    // Copia un .nam (a Amps, o a Pedales si se indica), un .wav (a Cajas) o un preset.
    juce::Result addFile (const juce::File& source, juce::File& copied, Kind namDestination = Kind::amp);

    // Busca por nombre de archivo (incluye subcarpetas).
    juce::File find (Kind k, const juce::String& fileName) const;
    juce::File findAmp (const juce::String& n) const   { return find (Kind::amp, n); }
    juce::File findPedal (const juce::String& n) const { return find (Kind::pedal, n); }
    juce::File findIR (const juce::String& n) const    { return find (Kind::cab, n); }

    juce::Result savePreset (const Preset& p, juce::File& written, juce::String* displaced = nullptr);
    juce::File findPresetAtSlot (int slot) const;
    int nextFreeSlot (int from = 0) const;
    juce::Result loadPreset (const juce::File& f, Preset& out) const;

    // Paquete para compartir (.hdextreme = zip con el preset y los archivos propios).
    // Lo bajado de TONE3000 NO se incluye: viaja como referencia y cada uno lo baja con su cuenta.
    juce::Result exportPack (const Preset& p, const juce::File& destination, int* excludedFromT3K = nullptr) const;
    juce::Result importPack (const juce::File& pack, Preset& imported);

    // Créditos de TONE3000 guardados junto al archivo ("archivo.nam.t3k.json").
    static juce::File creditFileFor (const juce::File& f) { return f.getSiblingFile (f.getFileName() + ".t3k.json"); }
    static Credit readCredit (const juce::File& f);
    static void writeCredit (const juce::File& f, const Credit& c);
    static T3KRef refFor (const juce::File& f);

    static juce::String safeFileName (const juce::String& s);

private:
    juce::Array<juce::File> listIn (const juce::File& dir, const juce::String& pattern) const;
    juce::File findIn (const juce::File& dir, const juce::String& fileName) const;
    juce::Result copyInto (const juce::File& source, const juce::File& dir, juce::File& copied);

    juce::File root;
};
