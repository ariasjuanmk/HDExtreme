#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

#include "Library.h"

namespace t3k { class Client; class AuthFlow; struct ToneWithModels; }

// Conexión con TONE3000 (tone3000.com): elegir un tono en su catálogo y bajarlo
// a la biblioteca de HD Extreme, siempre con la cuenta del propio usuario.
// Respeta sus condiciones: no se empaqueta ni se redistribuye nada; los presets
// compartidos guardan solo la referencia y cada persona baja el tono con su cuenta.
class Tone3000
{
public:
    explicit Tone3000 (Library& library);
    ~Tone3000();

    // Clave pública de la app (t3k_pub_...): viene al compilar o se carga en la app.
    bool hasKey() const;
    juce::String getKey() const;
    void setKey (const juce::String& key);

    bool isConnected() const;
    void disconnect();
    bool isBusy() const;

    struct Outcome
    {
        bool ok = false, canceled = false;
        juce::String message;            // error o resumen para mostrar
        juce::Array<juce::File> files;   // archivos bajados (ya en la biblioteca)
        Library::Kind kind = Library::Kind::amp;
    };
    using Done = std::function<void (Outcome)>;

    // Abre el catálogo de TONE3000 para elegir un tono de ese tipo: en una ventana dentro
    // de la app (Windows con WebView2) o, si no se puede, en el navegador.
    void browse (Library::Kind kind, Done done, juce::Component* centreOn = nullptr);
    static bool canShowInsideApp();

    // Conectar la cuenta (para las listas).
    void connect (std::function<void (bool ok, juce::String message)> done, juce::Component* centreOn = nullptr);

    // Listas de TONE3000 dentro de la app.
    enum class Feed { trending, latest, favorites, downloaded };
    struct ToneInfo
    {
        int id = 0;
        juce::String title, creator, gear, format, license;
        int downloads = 0;
        Library::Kind kind = Library::Kind::amp;
    };
    void listFeed (Feed feed, Library::Kind kind, std::function<void (bool ok, juce::String error, juce::Array<ToneInfo>)> done);

    // Baja un tono conocido (por ejemplo, el que pide un preset compartido).
    void fetchTone (int toneId, int preferredModelId, Library::Kind kind, Done done);

    static Library::Kind kindForGear (const juce::String& gear, const juce::String& format);

private:
    void downloadFromTone (const t3k::ToneWithModels&, Library::Kind, int preferredModelId, Done);
    void loadToneFlow (int toneId, int preferredModelId, Library::Kind, Done);
    juce::Component::SafePointer<juce::Component> lastCentreOn;

    struct Shared;
    juce::SharedResourcePointer<Shared> shared;
    Library& library;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
