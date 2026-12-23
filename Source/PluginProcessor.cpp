#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < P::count; ++i)
    {
        const auto& in = P::info (i);
        if (in.isSwitch)
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { in.id, 1 }, String::fromUTF8 (in.label), in.def > 0.5f));
        else
        {
            NormalisableRange<float> range (in.min, in.max, 0.1f);
            if (i == P::delayMs) range = NormalisableRange<float> (in.min, in.max, 1.0f, 0.5f);
            if (i == P::compRatio) range.setSkewForCentre (4.0f);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { in.id, 1 }, String::fromUTF8 (in.label), range, in.def,
                                                               AudioParameterFloatAttributes().withLabel (String (in.suffix).trim())));
        }
    }
    return layout;
}

HDXProcessor::HDXProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Entrada", AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < P::count; ++i)
        engine.params.bind (i, apvts.getRawParameterValue (P::info (i).id));

    PropertiesFile::Options opts;
    opts.applicationName     = "HD Extreme-switches";
    opts.filenameSuffix      = "settings";
    opts.folderName          = "HD Extreme";
    opts.osxLibrarySubFolder = "Application Support";
    globalSettings = std::make_unique<PropertiesFile> (opts);
    switches.fromVar (JSON::parse (globalSettings->getValue ("switches")));
    inputMode = jlimit (0, 2, globalSettings->getIntValue ("inputMode", 2));
    for (int i = 0; i < 4; ++i)
    {
        const int v = globalSettings->getIntValue ("foot" + String::charToString ((juce_wchar) ('A' + i)), footParam[(size_t) i]);
        if (isPositiveAndBelow (v, (int) P::count) && P::info (v).isSwitch) footParam[(size_t) i] = v;
    }

    startTimerHz (30);
}

HDXProcessor::~HDXProcessor()
{
    *alive = false;
    stopTimer();
    loader.removeAllJobs (false, 10000);
    saveSwitches();
}

bool HDXProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const bool inOk  = in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
    const bool outOk = out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
    return inOk && outOk;
}

void HDXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rightScratch.assign ((size_t) jmax (32, samplesPerBlock), 0.0f);
    engine.prepare (sampleRate, jmax (32, samplesPerBlock));
}

void HDXProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;

    // MIDI (switches del POD / pedalera) -> cola para la interfaz
    for (const auto meta : midi)
    {
        if (meta.numBytes <= 0 || meta.numBytes > 64) continue;
        const auto scope = midiFifo.write (1);
        if (scope.blockSize1 > 0)
        {
            auto& slot = midiQueue[(size_t) scope.startIndex1];
            slot.size = meta.numBytes;
            for (int b = 0; b < meta.numBytes; ++b) slot.bytes[b] = meta.data[b];
        }
    }

    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (n <= 0 || buffer.getNumChannels() == 0) return;

    if ((int) rightScratch.size() < n) return; // no debería pasar; evita reservar memoria acá

    float* left = buffer.getWritePointer (0);
    const int mode = inputMode.load (std::memory_order_relaxed);
    if (numIn >= 2)
    {
        const float* r = buffer.getReadPointer (1);
        if (mode == 2)      { FloatVectorOperations::add (left, r, n); FloatVectorOperations::multiply (left, 0.5f, n); }
        else if (mode == 1) FloatVectorOperations::copy (left, r, n);
    }
    else if (numIn == 0)
        FloatVectorOperations::clear (left, n);

    float* right = numOut >= 2 ? buffer.getWritePointer (1) : rightScratch.data();
    engine.process (left, right, n);

    if (numOut == 1)
    {
        FloatVectorOperations::add (left, right, n);
        FloatVectorOperations::multiply (left, 0.5f, n);
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);
}

//==============================================================================
void HDXProcessor::timerCallback()
{
    bool changed = false;
    const auto scope = midiFifo.read (midiFifo.getNumReady());
    auto handle = [&] (int start, int size)
    {
        for (int i = start; i < start + size; ++i)
        {
            const auto& raw = midiQueue[(size_t) i];
            MidiMessage m (raw.bytes, raw.size);
            midiLog.insert (0, Time::getCurrentTime().toString (false, true, true, true) + "   " + SwitchMap::describeMidi (m));
            if (midiLog.size() > 14) midiLog.removeRange (14, midiLog.size());
            auto res = switches.handleMidi (m, Time::getMillisecondCounterHiRes());
            // El modo sigue al POD: cambio de preset = modo Preset; switch de bloque (SysEx) = modo Pedal.
            if (res.presetSlot >= 0) podMode = 0;
            if (m.isSysEx())
                for (auto& h : res.hits)
                    if (switches.entries()[(size_t) h.entry].action.type == SwitchAction::togglePedal) podMode = 1;
            handleSwitchResult (res);
            changed = true;
        }
    };
    handle (scope.startIndex1, scope.blockSize1);
    handle (scope.startIndex2, scope.blockSize2);
    if (changed) sendChangeMessage();
}

void HDXProcessor::handleSwitchResult (const SwitchMap::Result& r)
{
    if (r.learned)
    {
        saveSwitches();
        setStatus ("Switch asignado: " + switches.entries()[(size_t) r.learnedEntry].action.label());
    }
    for (auto& h : r.hits)
    {
        if (h.entry < 0 || h.entry >= (int) switches.entries().size()) continue;
        const auto& a = switches.entries()[(size_t) h.entry].action;
        switch (a.type)
        {
            case SwitchAction::togglePedal:
                if (h.state < 0) togglePedal (a.param);
                else
                {
                    // El POD dice el estado: copiarlo (así su luz y HD Extreme coinciden).
                    setParam (a.param, (float) h.state);
                    setStatus (String::fromUTF8 (P::info (a.param).label) + (h.state ? ": PRENDIDO" : ": apagado"));
                }
                break;
            case SwitchAction::expression:
            {
                const auto& in = P::info (a.param);
                setParam (a.param, in.min + h.value * (in.max - in.min));
                break;
            }
            case SwitchAction::nextPreset: stepPreset (+1); break;
            case SwitchAction::prevPreset: stepPreset (-1); break;
            case SwitchAction::bankUp:     stepBank (+1); break;
            case SwitchAction::bankDown:   stepBank (-1); break;
            case SwitchAction::tapTempo:   tapTempo(); break;
        }
    }
    if (r.presetSlot >= 0) loadPresetAtSlot (r.presetSlot);
}

void HDXProcessor::handleKey (int keyCode)
{
    handleSwitchResult (switches.handleKey (keyCode));
    sendChangeMessage();
}

void HDXProcessor::saveSwitches()
{
    globalSettings->setValue ("switches", JSON::toString (switches.toVar(), true));
    globalSettings->setValue ("inputMode", inputMode.load());
    globalSettings->saveIfNeeded();
}

void HDXProcessor::pressFootswitch (int letter)
{
    letter = jlimit (0, 3, letter);
    if (podMode.load() == 0)
    {
        const int bank = currentSlot < 0 ? 0 : currentSlot / 4;
        loadPresetAtSlot (bank * 4 + letter);
    }
    else
        togglePedal (footParam[(size_t) letter]);
}

void HDXProcessor::setFootParam (int letter, int param)
{
    if (! isPositiveAndBelow (letter, 4)) return;
    footParam[(size_t) letter] = param;
    globalSettings->setValue ("foot" + String::charToString ((juce_wchar) ('A' + letter)), param);
    globalSettings->saveIfNeeded();
    sendChangeMessage();
}

void HDXProcessor::setParam (int id, float value)
{
    if (auto* p = apvts.getParameter (P::info (id).id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void HDXProcessor::togglePedal (int id)
{
    const bool nowOn = ! engine.params.on (id);
    setParam (id, nowOn ? 1.0f : 0.0f);
    setStatus (String::fromUTF8 (P::info (id).label) + (nowOn ? ": PRENDIDO" : ": apagado"));
}

void HDXProcessor::tapTempo()
{
    const double now = Time::getMillisecondCounterHiRes();
    if (! tapTimes.empty() && now - tapTimes.back() > 2000.0) tapTimes.clear();
    tapTimes.push_back (now);
    lastTapMs = now;
    if (tapTimes.size() > 5) tapTimes.erase (tapTimes.begin());
    if (tapTimes.size() >= 2)
    {
        const double ms = (tapTimes.back() - tapTimes.front()) / (double) (tapTimes.size() - 1);
        setParam (P::delayMs, (float) ms);
        tapIntervalMs = ms;
        setStatus ("Delay: " + String (roundToInt (ms)) + " ms (" + String (roundToInt (60000.0 / ms)) + " BPM)");
    }
}

void HDXProcessor::setStatus (const String& s, bool isError)
{
    status = s;
    statusIsError = isError;
    sendChangeMessage();
}

//==============================================================================
void HDXProcessor::loadAmpAsync (const File& f)   { loadModelAsync (false, f); }
void HDXProcessor::loadPedalAsync (const File& f) { loadModelAsync (true, f); }

void HDXProcessor::loadModelAsync (bool isPedal, const File& f)
{
    auto& counter = isPedal ? pedalCounter : loadCounter;
    const int id = ++counter;
    setStatus ("Cargando " + f.getFileNameWithoutExtension() + "...");
    auto aliveFlag = alive;
    loader.addJob ([this, f, id, aliveFlag, isPedal, &counter]
    {
        if (id != counter.load()) return; // ya se pidió otro
        auto r = isPedal ? engine.loadPedal (f) : engine.loadAmp (f);
        MessageManager::callAsync ([this, r, f, id, aliveFlag, isPedal, &counter]
        {
            if (! *aliveFlag) return; // el procesador ya se cerró
            if (id != counter.load() && r.wasOk()) return;
            setStatus (r.wasOk() ? String (isPedal ? "Pedal: " : "Ampli: ") + f.getFileNameWithoutExtension()
                                 : r.getErrorMessage(), r.failed());
        });
    });
}

void HDXProcessor::loadFile (Library::Kind kind, const File& f)
{
    if (kind == Library::Kind::amp)        loadAmpAsync (f);
    else if (kind == Library::Kind::pedal) loadPedalAsync (f);
    else                                   loadIR (f);
}

void HDXProcessor::clearPedal() { engine.clearPedal(); sendChangeMessage(); }

void HDXProcessor::downloadTone3000 (int toneId, Library::Kind kind)
{
    setStatus ("Bajando de TONE3000...");
    auto aliveFlag = alive;
    tone3000.fetchTone (toneId, 0, kind, [this, aliveFlag] (Tone3000::Outcome o)
    {
        if (! *aliveFlag) return;
        ++libraryVersion;
        setStatus (o.message, ! o.ok && ! o.canceled);
        if (o.ok && ! o.files.isEmpty())
            loadFile (o.kind, o.files.getFirst());
    });
}

void HDXProcessor::browseTone3000 (Library::Kind kind, Component* centreOn)
{
    setStatus (Tone3000::canShowInsideApp() ? String (CharPointer_UTF8 ("Abriendo TONE3000: eleg\303\255 un tono y se baja solo."))
                                            : String (CharPointer_UTF8 ("Abriendo TONE3000 en tu navegador: eleg\303\255 un tono y volv\303\251 a HD Extreme.")));
    auto aliveFlag = alive;
    tone3000.browse (kind, [this, aliveFlag] (Tone3000::Outcome o)
    {
        if (! *aliveFlag) return;
        ++libraryVersion;
        setStatus (o.message, ! o.ok && ! o.canceled);
        if (o.ok && ! o.files.isEmpty())
            loadFile (o.kind, o.files.getFirst());
    }, centreOn);
}

void HDXProcessor::fetchMissingFromTone3000()
{
    if (missingT3K.empty()) return;
    auto item = missingT3K.front();
    missingT3K.erase (missingT3K.begin());
    setStatus ("Bajando de TONE3000...");
    auto aliveFlag = alive;
    tone3000.fetchTone (item.ref.toneId, item.ref.modelId, item.kind, [this, aliveFlag, item] (Tone3000::Outcome o)
    {
        if (! *aliveFlag) return;
        ++libraryVersion;
        if (o.ok)
        {
            // Usar el archivo del modelo pedido (o el primero que se bajó).
            File chosen = o.files.getFirst();
            for (auto& f : o.files)
                if (Library::readCredit (f).modelId == item.ref.modelId) chosen = f;
            auto& name = item.kind == Library::Kind::amp ? missingFor.ampFile
                       : item.kind == Library::Kind::pedal ? missingFor.pedalFile : missingFor.irFile;
            name = chosen.getFileName();
        }
        else
            setStatus (o.message, ! o.canceled);

        if (! missingT3K.empty()) fetchMissingFromTone3000();
        else if (o.ok) applyPreset (missingFor);
    });
}

void HDXProcessor::loadIR (const File& f)
{
    auto r = engine.loadIR (f);
    setStatus (r.wasOk() ? "IR: " + f.getFileNameWithoutExtension() : r.getErrorMessage(), r.failed());
}

void HDXProcessor::clearAmp() { engine.clearAmp(); sendChangeMessage(); }
void HDXProcessor::clearIR()  { engine.clearIR();  sendChangeMessage(); }

Preset HDXProcessor::currentPreset() const
{
    Preset p;
    p.name = presetName.trim();
    p.author = presetAuthor.trim();
    p.ampFile = engine.getAmpFile().getFileName();
    p.pedalFile = engine.getPedalFile().getFileName();
    p.irFile = engine.getIRFile().getFileName();
    p.ampRef = Library::refFor (engine.getAmpFile());
    p.pedalRef = Library::refFor (engine.getPedalFile());
    p.irRef = Library::refFor (engine.getIRFile());
    p.slot = currentSlot;
    for (int i = 0; i < P::count; ++i)
        p[i] = engine.params.get (i);
    return p;
}

void HDXProcessor::applyPreset (const Preset& p)
{
    presetName = p.name;
    presetAuthor = p.author;
    for (int i = 0; i < P::count; ++i)
        if (! P::isGlobal (i))
            setParam (i, p[i]);
    if (p.slot >= 0) currentSlot = p.slot;

    StringArray missing;
    missingT3K.clear();
    struct Slot { Library::Kind kind; const String* name; const T3KRef* ref; File current; const char* what; };
    const Slot slots[] = { { Library::Kind::amp, &p.ampFile, &p.ampRef, engine.getAmpFile(), "ampli " },
                           { Library::Kind::pedal, &p.pedalFile, &p.pedalRef, engine.getPedalFile(), "pedal " },
                           { Library::Kind::cab, &p.irFile, &p.irRef, engine.getIRFile(), "IR " } };
    for (auto& s : slots)
    {
        if (s.name->isEmpty() && ! s.ref->isSet())
        {
            if (s.kind == Library::Kind::amp) engine.clearAmp();
            else if (s.kind == Library::Kind::pedal) engine.clearPedal();
            else engine.clearIR();
            continue;
        }
        auto f = library.find (s.kind, *s.name);
        if (f.existsAsFile())
        {
            if (f != s.current) loadFile (s.kind, f);
        }
        else
        {
            missing.add (String (s.what) + *s.name);
            if (s.ref->isSet()) missingT3K.push_back ({ s.kind, *s.ref });
        }
    }

    if (! missingT3K.empty())
    {
        missingFor = p;
        ++missingPromptVersion; // la interfaz pregunta si bajarlos
    }
    if (! missing.isEmpty())
        setStatus ("Preset \"" + p.name + "\": falta " + missing.joinIntoString (" y ") + " en tu biblioteca.", true);
    else
        setStatus ("Preset: " + p.name + (p.author.isNotEmpty() ? "  (por " + p.author + ")" : String()));
}

void HDXProcessor::loadPresetByIndex (int index)
{
    auto all = library.listPresets();
    if (! isPositiveAndBelow (index, all.size()))
    {
        setStatus (juce::String (juce::CharPointer_UTF8 ("No hay preset n\303\272mero ")) + String (index + 1) + juce::String (juce::CharPointer_UTF8 (" en HD Extreme (ten\303\251s ")) + String (all.size()) + ").", true);
        return;
    }
    Preset p;
    auto r = library.loadPreset (all[index], p);
    if (r.failed()) setStatus (r.getErrorMessage(), true);
    else applyPreset (p);
}

int HDXProcessor::getCurrentPresetIndex() const
{
    auto all = library.listPresets();
    const auto want = Library::safeFileName (presetName);
    for (int i = 0; i < all.size(); ++i)
        if (all[i].getFileNameWithoutExtension() == want)
            return i;
    return -1;
}

void HDXProcessor::loadPresetAtSlot (int slot)
{
    slot = jlimit (0, 127, slot);
    currentSlot = slot;
    auto f = library.findPresetAtSlot (slot);
    if (! f.existsAsFile())
    {
        setStatus (SwitchMap::slotName (slot) + String::fromUTF8 (": no hay ning\303\272n preset guardado en esa ubicaci\303\263n."), true);
        return;
    }
    Preset p;
    auto r = library.loadPreset (f, p);
    if (r.failed()) { setStatus (r.getErrorMessage(), true); return; }
    p.slot = slot;
    applyPreset (p);
    setStatus (SwitchMap::slotName (slot) + "  " + p.name);
}

void HDXProcessor::stepPreset (int delta)
{
    // Como el POD: pasa por las ubicaciones con preset (1A, 1B, ... 32D).
    for (int i = 1; i <= 128; ++i)
    {
        const int s = ((currentSlot < 0 ? (delta > 0 ? -1 : 0) : currentSlot) + delta * i + 128 * 4) % 128;
        if (library.findPresetAtSlot (s).existsAsFile()) { loadPresetAtSlot (s); return; }
    }
    setStatus (String::fromUTF8 ("Todav\303\255a no guardaste presets en ubicaciones (1A, 1B...)."), true);
}

void HDXProcessor::stepBank (int delta)
{
    // Como A+B / B+C en el HD300: mismo switch (A-D) en el banco siguiente/anterior.
    const int cur = currentSlot < 0 ? 0 : currentSlot;
    const int bank = ((cur / 4) + delta + 32) % 32;
    loadPresetAtSlot (bank * 4 + cur % 4);
}

//==============================================================================
void HDXProcessor::getStateInformation (MemoryBlock& dest)
{
    XmlElement root ("HDExtreme");
    root.setAttribute ("version", 2);
    root.setAttribute ("amp", engine.getAmpFile().getFileName());
    root.setAttribute ("ampPath", engine.getAmpFile().getFullPathName());
    root.setAttribute ("pedal", engine.getPedalFile().getFileName());
    root.setAttribute ("pedalPath", engine.getPedalFile().getFullPathName());
    root.setAttribute ("ir", engine.getIRFile().getFileName());
    root.setAttribute ("irPath", engine.getIRFile().getFullPathName());
    root.setAttribute ("presetName", presetName);
    root.setAttribute ("slot", currentSlot);
    root.setAttribute ("presetAuthor", presetAuthor);
    root.setAttribute ("inputMode", inputMode.load());
    if (auto xml = apvts.copyState().createXml())
        root.addChildElement (xml.release());
    copyXmlToBinary (root, dest);
}

void HDXProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("HDExtreme")) return;

    if (auto* params = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (ValueTree::fromXml (*params));

    presetName = xml->getStringAttribute ("presetName");
    currentSlot = jlimit (-1, 127, xml->getIntAttribute ("slot", -1));
    presetAuthor = xml->getStringAttribute ("presetAuthor");
    inputMode = jlimit (0, 2, xml->getIntAttribute ("inputMode", inputMode.load()));

    auto resolve = [] (const String& path, const File& fallback)
    {
        if (path.isNotEmpty() && File::isAbsolutePath (path) && File (path).existsAsFile()) return File (path);
        return fallback;
    };
    const auto amp = resolve (xml->getStringAttribute ("ampPath"), library.findAmp (File::createLegalFileName (xml->getStringAttribute ("amp"))));
    const auto ir  = resolve (xml->getStringAttribute ("irPath"),  library.findIR (File::createLegalFileName (xml->getStringAttribute ("ir"))));
    const auto pedal = resolve (xml->getStringAttribute ("pedalPath"), library.findPedal (File::createLegalFileName (xml->getStringAttribute ("pedal"))));
    if (amp.existsAsFile()) loadAmpAsync (amp);
    if (pedal.existsAsFile()) loadPedalAsync (pedal);
    if (ir.existsAsFile())  loadIR (ir);
    sendChangeMessage();
}

AudioProcessorEditor* HDXProcessor::createEditor() { return new HDXEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HDXProcessor(); }
