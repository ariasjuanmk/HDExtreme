#include "Tone3000.h"

#include "T3K/AuthFlow.h"
#include "T3K/Client.h"
#include "T3K/T3KConfig.h"

using namespace juce;

namespace
{

    t3k::CatalogOptions catalogFor (Library::Kind kind)
    {
        t3k::CatalogOptions c;
        c.locale = "es";
        c.preview = true;
        c.architecture = t3k::config::demoArchitecture;
        switch (kind)
        {
            case Library::Kind::amp:   c.gears = "amp_amp-cab"; c.format = "nam"; break;
            case Library::Kind::pedal: c.gears = "pedal";       c.format = "nam"; break;
            case Library::Kind::cab:   c.format = "ir"; break;
        }
        return c;
    }

    constexpr int kMaxModelsPerTone = 12;
}

// Una sola conexión por programa (aunque haya varias instancias del plugin).
struct Tone3000::Shared
{
    Shared()
    {
        PropertiesFile::Options o;
        o.applicationName     = "tone3000";
        o.filenameSuffix      = "settings";
        o.folderName          = "HD Extreme";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<PropertiesFile> (o);

        auto key = settings->getValue ("publishableKey");
        if (key.isEmpty()) key = t3k::config::publishableKey;
        client.setPublishableKey (key);
    }

    std::unique_ptr<PropertiesFile> settings;
    t3k::Client client;
    std::unique_ptr<t3k::AuthFlow> flow;
    int downloads = 0;
};

Tone3000::Tone3000 (Library& lib) : library (lib) {}
Tone3000::~Tone3000() { *alive = false; }

bool Tone3000::hasKey() const      { return shared->client.publishableKey().startsWith ("t3k_pub_"); }
String Tone3000::getKey() const    { return shared->client.publishableKey(); }
bool Tone3000::isConnected() const { return shared->client.isConnected(); }
void Tone3000::disconnect()        { shared->client.clearTokens(); }
bool Tone3000::isBusy() const      { return (shared->flow != nullptr && shared->flow->isActive()) || shared->downloads > 0; }

void Tone3000::setKey (const String& key)
{
    shared->client.setPublishableKey (key.trim());
    shared->settings->setValue ("publishableKey", key.trim());
    shared->settings->saveIfNeeded();
}

Library::Kind Tone3000::kindForGear (const String& gear, const String& format)
{
    if (format == "ir" || gear == "cab" || gear == "ir") return Library::Kind::cab;
    if (gear == "pedal" || gear == "outboard")             return Library::Kind::pedal;
    return Library::Kind::amp;
}

//==============================================================================
bool Tone3000::canShowInsideApp()
{
    String reason;
    return t3k::isWebViewFlowAvailable (reason);
}

static std::unique_ptr<t3k::AuthFlow> makeFlow (Component* centreOn)
{
    // Dentro de la app si hay WebView2; si no, el navegador del sistema.
    return t3k::makeAuthFlow (Tone3000::canShowInsideApp() ? t3k::FlowMode::embeddedWebView : t3k::FlowMode::systemBrowser, centreOn);
}

void Tone3000::connect (std::function<void (bool, String)> done, Component* centreOn)
{
    if (! hasKey()) { done (false, String (CharPointer_UTF8 ("Falta la clave de TONE3000 (t3k_pub_...)."))); return; }
    if (isConnected()) { done (true, {}); return; }
    if (shared->flow != nullptr && shared->flow->isActive()) { done (false, "Ya hay una ventana de TONE3000 abierta."); return; }
    t3k::FlowRequest req;
    req.kind = t3k::FlowRequest::Kind::login;
    std::weak_ptr<bool> weak = alive;
    shared->flow = makeFlow (centreOn);
    shared->flow->start (req, [weak, done] (t3k::FlowResult r)
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;
        done (r.connected(), r.connected() ? String ("Cuenta de TONE3000 conectada.") : (r.canceled() ? String ("Cancelado.") : "TONE3000: " + r.error));
    });
}

void Tone3000::listFeed (Feed feed, Library::Kind kind, std::function<void (bool, String, juce::Array<ToneInfo>)> done)
{
    std::weak_ptr<bool> weak = alive;
    const String gear = kind == Library::Kind::amp ? "amp" : kind == Library::Kind::pedal ? "pedal" : "cab";
    auto finish = [weak, done, kind] (const t3k::Error* err, juce::Array<t3k::Tone> tones)
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;
        if (err != nullptr) { done (false, err->userMessage ("TONE3000"), {}); return; }
        juce::Array<ToneInfo> out;
        for (auto& t : tones)
        {
            ToneInfo i;
            i.id = t.id; i.title = t.title; i.creator = t.user.creatorName(); i.gear = t.gear;
            i.format = t.format; i.license = t.license; i.downloads = t.downloadsCount;
            i.kind = kindForGear (t.gear, t.format);
            if (i.kind == kind) out.add (i);
        }
        done (true, {}, out);
    };

    switch (feed)
    {
        case Feed::trending:
            shared->client.listTrendingTones (gear, [finish] (t3k::Result<juce::Array<t3k::Tone>> r)
                { if (r.ok()) finish (nullptr, *r); else finish (&r.error, {}); });
            break;
        case Feed::latest:
            shared->client.listLatestTones ([finish] (t3k::Result<juce::Array<t3k::Tone>> r)
                { if (r.ok()) finish (nullptr, *r); else finish (&r.error, {}); });
            break;
        case Feed::favorites:
        case Feed::downloaded:
        {
            t3k::ListLibraryParams p;
            p.gear = kind == Library::Kind::cab ? String() : gear;
            p.pageSize = 100;
            auto cb = [finish] (t3k::Result<t3k::Page<t3k::Tone>> r)
                { if (r.ok()) finish (nullptr, r->data); else finish (&r.error, {}); };
            if (feed == Feed::favorites) shared->client.listFavoritedTones (p, cb);
            else                         shared->client.listDownloadedTones (p, cb);
            break;
        }
    }
}

void Tone3000::browse (Library::Kind kind, Done done, Component* centreOn)
{
    if (! hasKey())
    {
        done ({ false, false, juce::String ("Falta la clave de TONE3000 (t3k_pub_...)."), {}, kind });
        return;
    }
    if (isBusy())
    {
        done ({ false, false, juce::String (juce::CharPointer_UTF8 ("Ya hay una b\303\272squeda o descarga de TONE3000 en curso.")), {}, kind });
        return;
    }

    t3k::FlowRequest req;
    req.kind = t3k::FlowRequest::Kind::selectTone;
    req.catalog = catalogFor (kind);

    lastCentreOn = centreOn;
    std::weak_ptr<bool> weak = alive;
    shared->flow = makeFlow (centreOn);
    shared->flow->start (req, [this, weak, kind, done] (t3k::FlowResult r)
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;

        if (r.canceled() || (r.connected() && r.toneId.isEmpty()))
        {
            done ({ false, true, juce::String (juce::CharPointer_UTF8 ("B\303\272squeda en TONE3000 cancelada.")), {}, kind });
            return;
        }
        if (! r.connected())
        {
            done ({ false, false, "No se pudo conectar con TONE3000: " + r.error, {}, kind });
            return;
        }
        shared->client.getToneWithModels (r.toneId.getIntValue(), [this, weak, kind, done] (t3k::Result<t3k::ToneWithModels> twm)
        {
            auto a2 = weak.lock();
            if (a2 == nullptr || ! *a2) return;
            if (! twm.ok())
            {
                done ({ false, false, twm.error.userMessage ("TONE3000"), {}, kind });
                return;
            }
            // Si se eligió algo de otro tipo (por ejemplo una caja desde Amplis), va a su lugar.
            const auto actualKind = kindForGear (twm->tone.gear, twm->tone.format);
            downloadFromTone (*twm, actualKind, 0, done);
        });
    });
}

void Tone3000::fetchTone (int toneId, int preferredModelId, Library::Kind kind, Done done)
{
    if (! hasKey())
    {
        done ({ false, false, juce::String ("Falta la clave de TONE3000 (t3k_pub_...)."), {}, kind });
        return;
    }
    if (! isConnected())
    {
        loadToneFlow (toneId, preferredModelId, kind, done);
        return;
    }

    std::weak_ptr<bool> weak = alive;
    shared->client.getToneWithModels (toneId, [this, weak, toneId, preferredModelId, kind, done] (t3k::Result<t3k::ToneWithModels> twm)
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;
        if (twm.ok())
            downloadFromTone (*twm, kind, preferredModelId, done);
        else if (twm.error.isNotFound() || twm.error.isForbidden() || twm.error.status == 401)
            loadToneFlow (toneId, preferredModelId, kind, done); // privado, borrado o sin sesión: que TONE3000 lo resuelva
        else
            done ({ false, false, twm.error.userMessage ("TONE3000"), {}, kind });
    });
}

void Tone3000::loadToneFlow (int toneId, int preferredModelId, Library::Kind kind, Done done)
{
    if (shared->flow != nullptr && shared->flow->isActive())
    {
        done ({ false, false, juce::String ("Ya hay una ventana de TONE3000 abierta en el navegador."), {}, kind });
        return;
    }

    t3k::FlowRequest req;
    req.kind = t3k::FlowRequest::Kind::loadTone;
    req.toneId = String (toneId);
    req.catalog = catalogFor (kind);

    std::weak_ptr<bool> weak = alive;
    shared->flow = makeFlow (lastCentreOn.getComponent());
    shared->flow->start (req, [this, weak, toneId, preferredModelId, kind, done] (t3k::FlowResult r)
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;
        if (! r.connected() || r.toneId.isEmpty())
        {
            done ({ false, r.canceled(), r.canceled() ? juce::String ("Cancelado.") : "TONE3000: " + r.error, {}, kind });
            return;
        }
        const int resolved = r.toneId.getIntValue();
        shared->client.getToneWithModels (resolved, [this, weak, resolved, toneId, preferredModelId, kind, done] (t3k::Result<t3k::ToneWithModels> twm)
        {
            auto a2 = weak.lock();
            if (a2 == nullptr || ! *a2) return;
            if (! twm.ok()) { done ({ false, false, twm.error.userMessage ("TONE3000"), {}, kind }); return; }
            // Si el usuario eligió un reemplazo, ya no vale el modelo pedido.
            downloadFromTone (*twm, kind, resolved == toneId ? preferredModelId : 0, done);
        });
    });
}

void Tone3000::downloadFromTone (const t3k::ToneWithModels& twm, Library::Kind kind, int preferredModelId, Done done)
{
    juce::Array<t3k::Model> chosen;
    for (auto& m : twm.models)
        if (preferredModelId > 0 && m.id == preferredModelId)
            chosen.add (m);

    if (chosen.isEmpty())
    {
        // Preferir el tamaño "standard" si el tono trae varios tamaños del mismo modelo.
        bool hasStandard = false;
        for (auto& m : twm.models) hasStandard |= m.size.equalsIgnoreCase ("standard");
        for (auto& m : twm.models)
            if (! hasStandard || m.size.equalsIgnoreCase ("standard") || m.size.isEmpty())
                if (chosen.size() < kMaxModelsPerTone)
                    chosen.add (m);
    }
    if (chosen.isEmpty())
    {
        done ({ false, false, juce::String ("Este tono no tiene archivos para bajar."), {}, kind });
        return;
    }

    const auto& tone = twm.tone;
    const auto creator = tone.user.creatorName();
    auto folder = library.getDir (kind).getChildFile (File::createLegalFileName (tone.title + (creator.isNotEmpty() ? " - " + creator : String())));
    folder.createDirectory();

    struct State
    {
        juce::Array<t3k::Model> models;
        juce::Array<File> files;
        StringArray errors;
        int next = 0;
    };
    auto state = std::make_shared<State>();
    state->models = chosen;
    ++shared->downloads;

    std::weak_ptr<bool> weak = alive;
    auto step = std::make_shared<std::function<void()>>();
    *step = [this, weak, state, step, folder, tone, creator, kind, done]
    {
        auto a = weak.lock();
        if (a == nullptr || ! *a) return;

        if (state->next >= state->models.size())
        {
            --shared->downloads;
            const bool ok = ! state->files.isEmpty();
            String msg = ok ? juce::String ("Bajado de TONE3000: ") + tone.title + " (" + String (state->files.size())
                                  + (state->files.size() == 1 ? " archivo)" : " archivos)")
                            : juce::String ("No se pudo bajar: ") + state->errors.joinIntoString ("; ");
            done ({ ok, false, msg, state->files, kind });
            *step = nullptr; // corta el ciclo de referencias
            return;
        }

        const auto model = state->models[state->next++];
        shared->client.downloadModelFile (model, [weak, state, step, folder, tone, creator, model] (t3k::Result<File> r)
        {
            auto a2 = weak.lock();
            if (a2 == nullptr || ! *a2) return;
            if (r.ok())
            {
                auto ext = r->getFileExtension().isNotEmpty() ? r->getFileExtension() : model.extension();
                auto name = File::createLegalFileName (model.name.isNotEmpty() ? model.name : tone.title);
                auto dest = folder.getChildFile (name + ext);
                if (dest.existsAsFile() && Library::readCredit (dest).modelId != model.id)
                    dest = dest.getNonexistentSibling (false);
                if (r->copyFileTo (dest))
                {
                    Credit c;
                    c.toneId = tone.id; c.modelId = model.id;
                    c.title = tone.title; c.creator = creator; c.license = tone.license;
                    c.url = tone.url; c.modelName = model.name;
                    Library::writeCredit (dest, c);
                    state->files.add (dest);
                }
                else state->errors.add ("no pude guardar " + dest.getFileName());
            }
            else state->errors.add (r.error.userMessage());
            if (*step) (*step)();
        });
    };
    (*step)();
}
