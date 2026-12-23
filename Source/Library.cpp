#include "Library.h"

//==============================================================================
static juce::var refToVar (const T3KRef& r)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("toneId", r.toneId);
    o->setProperty ("modelId", r.modelId);
    return juce::var (o);
}

static T3KRef refFromVar (const juce::var& v)
{
    T3KRef r;
    if (v.isObject())
    {
        r.toneId  = juce::jmax (0, (int) v.getProperty ("toneId", 0));
        r.modelId = juce::jmax (0, (int) v.getProperty ("modelId", 0));
    }
    return r;
}

juce::String Credit::describe() const
{
    if (! isValid()) return {};
    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    juce::StringArray parts;
    if (creator.isNotEmpty()) parts.add ("por " + creator);
    if (license.isNotEmpty()) parts.add (license.toUpperCase());
    parts.add ("TONE3000");
    return parts.joinIntoString (dot);
}

juce::var Preset::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "hdextreme-preset");
    o->setProperty ("version", 3);
    o->setProperty ("name", name);
    o->setProperty ("author", author);
    o->setProperty ("notes", notes);
    o->setProperty ("amp", ampFile);
    o->setProperty ("pedal", pedalFile);
    o->setProperty ("ir", irFile);
    o->setProperty ("slot", slot);

    auto* t3k = new juce::DynamicObject();
    if (ampRef.isSet())   t3k->setProperty ("amp", refToVar (ampRef));
    if (pedalRef.isSet()) t3k->setProperty ("pedal", refToVar (pedalRef));
    if (irRef.isSet())    t3k->setProperty ("ir", refToVar (irRef));
    o->setProperty ("tone3000", juce::var (t3k));

    auto* ps = new juce::DynamicObject();
    for (int i = 0; i < P::count; ++i)
        ps->setProperty (P::info (i).id, values[(size_t) i]);
    o->setProperty ("params", juce::var (ps));
    return juce::var (o);
}

Preset Preset::fromVar (const juce::var& v)
{
    Preset p;
    p.name    = v["name"].toString().substring (0, 120);
    p.author  = v["author"].toString().substring (0, 120);
    p.notes   = v["notes"].toString().substring (0, 2000);
    // Solo nombres de archivo: nunca rutas (por seguridad al compartir).
    p.ampFile   = juce::File::createLegalFileName (v["amp"].toString());
    p.pedalFile = juce::File::createLegalFileName (v["pedal"].toString());
    p.irFile    = juce::File::createLegalFileName (v["ir"].toString());

    p.slot = juce::jlimit (-1, 127, (int) v.getProperty ("slot", -1));
    const auto& t3k = v["tone3000"];
    p.ampRef   = refFromVar (t3k["amp"]);
    p.pedalRef = refFromVar (t3k["pedal"]);
    p.irRef    = refFromVar (t3k["ir"]);

    const auto& ps = v["params"];
    for (int i = 0; i < P::count; ++i)
    {
        const auto& in = P::info (i);
        const auto& x = ps[in.id];
        if (x.isDouble() || x.isInt() || x.isInt64() || x.isBool())
        {
            float f = juce::jlimit (in.min, in.max, (float) (double) x);
            if (in.isSwitch) f = f >= 0.5f ? 1.0f : 0.0f;
            p.values[(size_t) i] = f;
        }
    }
    return p;
}

//==============================================================================
juce::File Library::defaultRoot()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("HD Extreme");
}

Library::Library (juce::File r) : root (std::move (r))
{
    for (auto d : { getAmpsDir(), getPedalsDir(), getCabsDir(), getPresetsDir() })
        d.createDirectory();
}

juce::File Library::getDir (Kind k) const
{
    switch (k)
    {
        case Kind::amp:   return root.getChildFile ("Amps");
        case Kind::pedal: return root.getChildFile ("Pedales");
        case Kind::cab:   return root.getChildFile ("Cajas");
    }
    return root;
}

juce::String Library::safeFileName (const juce::String& s)
{
    auto n = juce::File::createLegalFileName (s.trim());
    return n.isEmpty() ? juce::String ("sin nombre") : n;
}

juce::Array<juce::File> Library::listIn (const juce::File& dir, const juce::String& pattern) const
{
    auto files = dir.findChildFiles (juce::File::findFiles, true, pattern);
    struct ByName
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getRelativePathFrom (a.getParentDirectory().getParentDirectory())
                    .compareNatural (b.getRelativePathFrom (b.getParentDirectory().getParentDirectory()));
        }
    } cmp;
    files.sort (cmp);
    return files;
}

juce::Array<juce::File> Library::list (Kind k) const
{
    return listIn (getDir (k), k == Kind::cab ? "*.wav" : "*.nam");
}

static int slotOfFile (const juce::File& f)
{
    auto v = juce::JSON::parse (f.loadFileAsString());
    return v.isObject() ? juce::jlimit (-1, 127, (int) v.getProperty ("slot", -1)) : -1;
}

juce::Array<juce::File> Library::listPresets() const
{
    auto files = getPresetsDir().findChildFiles (juce::File::findFiles, true, "*.hdxpreset");
    // Orden como en el POD: 1A, 1B, ... y al final los que no tienen ubicación.
    std::vector<std::pair<int, juce::File>> withSlot;
    for (auto& f : files) withSlot.push_back ({ slotOfFile (f), f });
    std::sort (withSlot.begin(), withSlot.end(), [] (const auto& a, const auto& b)
    {
        const int sa = a.first < 0 ? 1000 : a.first, sb = b.first < 0 ? 1000 : b.first;
        if (sa != sb) return sa < sb;
        return a.second.getFileNameWithoutExtension().compareNatural (b.second.getFileNameWithoutExtension()) < 0;
    });
    juce::Array<juce::File> out;
    for (auto& p : withSlot) out.add (p.second);
    return out;
}

juce::File Library::findPresetAtSlot (int slot) const
{
    if (slot < 0) return {};
    for (auto& f : getPresetsDir().findChildFiles (juce::File::findFiles, true, "*.hdxpreset"))
        if (slotOfFile (f) == slot)
            return f;
    return {};
}

int Library::nextFreeSlot (int from) const
{
    std::array<bool, 128> used {};
    for (auto& f : getPresetsDir().findChildFiles (juce::File::findFiles, true, "*.hdxpreset"))
    {
        const int s = slotOfFile (f);
        if (s >= 0) used[(size_t) s] = true;
    }
    for (int i = 0; i < 128; ++i)
        if (! used[(size_t) ((from + i) % 128)]) return (from + i) % 128;
    return -1;
}

juce::File Library::findIn (const juce::File& dir, const juce::String& fileName) const
{
    if (fileName.isEmpty())
        return {};
    auto direct = dir.getChildFile (fileName);
    if (direct.existsAsFile())
        return direct;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, true, "*"))
        if (f.getFileName().equalsIgnoreCase (fileName))
            return f;
    return {};
}

juce::File Library::find (Kind k, const juce::String& n) const { return findIn (getDir (k), n); }

juce::Result Library::copyInto (const juce::File& source, const juce::File& dir, juce::File& copied)
{
    if (source.isAChildOf (dir))
    {
        copied = source;
        return juce::Result::ok();
    }

    auto dest = dir.getChildFile (juce::File::createLegalFileName (source.getFileName()));
    if (dest.existsAsFile())
    {
        if (dest.getSize() == source.getSize() && dest.hasIdenticalContentTo (source))
        {
            copied = dest;
            return juce::Result::ok();
        }
        dest = dest.getNonexistentSibling (false);
    }
    if (! source.copyFileTo (dest))
        return juce::Result::fail ("No pude copiar " + source.getFileName());
    copied = dest;
    return juce::Result::ok();
}

juce::Result Library::addFile (const juce::File& source, juce::File& copied, Kind namDestination)
{
    if (isAmpFile (source))    return copyInto (source, getDir (namDestination == Kind::cab ? Kind::amp : namDestination), copied);
    if (isIRFile (source))     return copyInto (source, getCabsDir(), copied);
    if (isPresetFile (source)) return copyInto (source, getPresetsDir(), copied);
    return juce::Result::fail (source.getFileName()
                               + juce::String (juce::CharPointer_UTF8 (": solo se aceptan .nam (amplis y pedales), .wav (cajas) y .hdxpreset")));
}

juce::Result Library::savePreset (const Preset& p, juce::File& written, juce::String* displaced)
{
    auto f = getPresetsDir().getChildFile (safeFileName (p.name) + ".hdxpreset");
    // Una ubicación (1A...32D) tiene un solo preset: el que estaba ahí queda sin ubicación.
    if (p.slot >= 0)
        for (auto& other : getPresetsDir().findChildFiles (juce::File::findFiles, true, "*.hdxpreset"))
            if (other != f && slotOfFile (other) == p.slot)
            {
                Preset op;
                if (loadPreset (other, op).wasOk())
                {
                    op.slot = -1;
                    other.replaceWithText (juce::JSON::toString (op.toVar()));
                    if (displaced != nullptr) *displaced = op.name;
                }
            }
    if (! f.replaceWithText (juce::JSON::toString (p.toVar())))
        return juce::Result::fail ("No pude guardar el preset en " + f.getFullPathName());
    written = f;
    return juce::Result::ok();
}

juce::Result Library::loadPreset (const juce::File& f, Preset& out) const
{
    juce::var v;
    auto r = juce::JSON::parse (f.loadFileAsString(), v);
    if (r.failed() || ! v.isObject())
        return juce::Result::fail (juce::String (juce::CharPointer_UTF8 ("El preset est\303\241 da\303\261ado: ")) + f.getFileName());
    out = Preset::fromVar (v);
    if (out.name.isEmpty())
        out.name = f.getFileNameWithoutExtension();
    return juce::Result::ok();
}

//==============================================================================
Credit Library::readCredit (const juce::File& f)
{
    Credit c;
    auto cf = creditFileFor (f);
    if (! cf.existsAsFile())
        return c;
    auto v = juce::JSON::parse (cf.loadFileAsString());
    if (! v.isObject())
        return c;
    c.toneId    = juce::jmax (0, (int) v.getProperty ("toneId", 0));
    c.modelId   = juce::jmax (0, (int) v.getProperty ("modelId", 0));
    c.title     = v["title"].toString();
    c.creator   = v["creator"].toString();
    c.license   = v["license"].toString();
    c.url       = v["url"].toString();
    c.modelName = v["modelName"].toString();
    return c;
}

void Library::writeCredit (const juce::File& f, const Credit& c)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("source", "TONE3000");
    o->setProperty ("toneId", c.toneId);
    o->setProperty ("modelId", c.modelId);
    o->setProperty ("title", c.title);
    o->setProperty ("creator", c.creator);
    o->setProperty ("license", c.license);
    o->setProperty ("url", c.url);
    o->setProperty ("modelName", c.modelName);
    creditFileFor (f).replaceWithText (juce::JSON::toString (juce::var (o)));
}

T3KRef Library::refFor (const juce::File& f)
{
    const auto c = readCredit (f);
    return { c.toneId, c.modelId };
}

//==============================================================================
juce::Result Library::exportPack (const Preset& p, const juce::File& destination, int* excludedFromT3K) const
{
    Preset out = p;
    int excluded = 0;
    juce::ZipFile::Builder zip;

    struct Item { juce::String* name; T3KRef* ref; Kind kind; const char* folder; const char* what; };
    Item items[] = { { &out.ampFile, &out.ampRef, Kind::amp, "amps/", "ampli" },
                     { &out.pedalFile, &out.pedalRef, Kind::pedal, "pedales/", "pedal" },
                     { &out.irFile, &out.irRef, Kind::cab, "cajas/", "IR" } };

    for (auto& it : items)
    {
        if (it.name->isEmpty()) continue;
        auto f = find (it.kind, *it.name);
        if (! f.existsAsFile())
        {
            if (it.ref->isSet()) { ++excluded; continue; } // ya es una referencia
            return juce::Result::fail ("No encuentro el " + juce::String (it.what) + " " + *it.name + " en la biblioteca.");
        }
        const auto ref = refFor (f);
        if (ref.isSet())
        {
            // Viene de TONE3000: no se redistribuye, viaja solo la referencia.
            *it.ref = ref;
            ++excluded;
            continue;
        }
        zip.addFile (f, 9, juce::String (it.folder) + f.getFileName());
    }

    auto tmp = juce::File::createTempFile (".hdxpreset");
    tmp.replaceWithText (juce::JSON::toString (out.toVar()));
    zip.addFile (tmp, 9, "preset.hdxpreset");

    destination.deleteFile();
    bool ok = false;
    {
        juce::FileOutputStream os (destination);
        if (os.openedOk())
        {
            ok = zip.writeToStream (os, nullptr);
            os.flush();
        }
    }
    tmp.deleteFile();
    if (excludedFromT3K != nullptr) *excludedFromT3K = excluded;
    return ok ? juce::Result::ok() : juce::Result::fail ("No pude escribir " + destination.getFullPathName());
}

juce::Result Library::importPack (const juce::File& pack, Preset& imported)
{
    juce::ZipFile zip (pack);
    if (zip.getNumEntries() == 0)
        return juce::Result::fail (juce::String (juce::CharPointer_UTF8 ("El paquete est\303\241 vac\303\255o o da\303\261ado.")));

    const juce::int64 maxEntry = 200 * 1024 * 1024; // límite de seguridad por archivo
    bool havePreset = false;
    juce::String ampName, pedalName, irName;
    auto tempDir = juce::File::createTempFile ("hdxpack");
    tempDir.createDirectory();

    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto* e = zip.getEntry (i);
        if (e == nullptr || e->isSymbolicLink || e->uncompressedSize > maxEntry)
            continue;

        // Solo el nombre del archivo, nunca la ruta (evita escribir fuera de la biblioteca).
        const auto folder = e->filename.upToLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("/", false, false);
        const auto name = juce::File::createLegalFileName (e->filename.fromLastOccurrenceOf ("/", false, false));
        if (name.isEmpty())
            continue;

        std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
        if (in == nullptr)
            continue;

        auto tmp = tempDir.getChildFile (name);
        {
            juce::FileOutputStream os (tmp);
            if (! os.openedOk())
                continue;
            os.writeFromInputStream (*in, maxEntry);
        }

        const juce::File asFile (name);
        if (isPresetFile (asFile) && ! havePreset)
        {
            auto r = loadPreset (tmp, imported);
            if (r.failed()) { tempDir.deleteRecursively(); return r; }
            havePreset = true;
        }
        else if (isAmpFile (asFile) || isIRFile (asFile))
        {
            const bool isPedal = folder.equalsIgnoreCase ("pedales");
            juce::File copied;
            auto r = addFile (tmp, copied, isPedal ? Kind::pedal : Kind::amp);
            if (r.failed()) { tempDir.deleteRecursively(); return r; }
            if (isIRFile (copied))   irName = copied.getFileName();
            else if (isPedal)        pedalName = copied.getFileName();
            else                     ampName = copied.getFileName();
        }
    }
    tempDir.deleteRecursively();

    if (! havePreset)
        return juce::Result::fail ("El paquete no tiene preset.");

    // La ubicación del que lo compartió no se respeta: va al primer lugar libre.
    imported.slot = nextFreeSlot();

    // Por si al copiar hubo que renombrar un archivo.
    if (ampName.isNotEmpty())   imported.ampFile = ampName;
    if (pedalName.isNotEmpty()) imported.pedalFile = pedalName;
    if (irName.isNotEmpty())    imported.irFile = irName;

    juce::File written;
    return savePreset (imported, written);
}
