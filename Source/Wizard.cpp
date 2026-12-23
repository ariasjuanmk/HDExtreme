#include "Wizard.h"
#include "AudioSetup.h"
#include "PluginEditor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_devices/juce_audio_devices.h>
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;

namespace
{
    String t (const char* s) { return String::fromUTF8 (s); }

    const int kPedalChoices[] = { P::pedalOn, P::boostOn, P::ampOn, P::eqOn, P::irOn,
                                  P::compOn, P::delayOn, P::revOn, P::gateOn };
}

void WizardComponent::Meter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (HDXLookAndFeel::bg);
    g.fillRoundedRectangle (r, 4.0f);
    const float db = Decibels::gainToDecibels (level, -60.0f);
    const float frac = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    g.setColour (db > -6.0f ? HDXLookAndFeel::warn : HDXLookAndFeel::good);
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * frac), 4.0f);
}

WizardComponent::WizardComponent (HDXProcessor& p, std::function<void()> finish)
    : proc (p), onFinish (std::move (finish))
{
    title.setFont (FontOptions (24.0f, Font::bold));
    title.setColour (Label::textColourId, HDXLookAndFeel::accent);
    body.setFont (FontOptions (15.0f));
    body.setJustificationType (Justification::topLeft);
    stepLabel.setFont (FontOptions (13.0f));
    stepLabel.setColour (Label::textColourId, HDXLookAndFeel::textDim);
    stepLabel.setJustificationType (Justification::centredRight);
    for (auto* c : std::initializer_list<Component*> { &title, &body, &stepLabel, &backButton, &nextButton, &skipButton })
        addAndMakeVisible (c);

    backButton.onClick = [this] { showPage (page - 1); };
    nextButton.onClick = [this]
    {
        if (page == numPages - 1)
        {
            proc.switches.stopLearning();
            proc.saveSwitches();
            proc.setWizardDone();
            if (onFinish) onFinish();
            return;
        }
        showPage (page + 1);
    };
    skipButton.onClick = [this]
    {
        proc.switches.stopLearning();
        proc.setWizardDone();
        if (onFinish) onFinish();
    };

    // --- Audio
    autoAudioButton.onClick = [this]
    {
       #if JucePlugin_Build_Standalone
        if (auto* h = StandalonePluginHolder::getInstance())
        {
            auto err = AudioSetup::applyRecommended (h->deviceManager);
            h->getMuteInputValue().setValue (false);
            h->saveAudioDeviceState();
            deviceLabel.setText (err.isEmpty() ? AudioSetup::describe (h->deviceManager) : err, dontSendNotification);
        }
       #endif
    };
    audioDialogButton.onClick = []
    {
       #if JucePlugin_Build_Standalone
        if (auto* h = StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog();
       #endif
    };
    inputCombo.addItem ("La guitarra entra por el canal 1", 1);
    inputCombo.addItem ("La guitarra entra por el canal 2", 2);
    inputCombo.addItem ("La guitarra entra por los canales 1 + 2 (recomendado con el HD300)", 3);
    inputCombo.setSelectedId (proc.inputMode.load() + 1, dontSendNotification);
    inputCombo.onChange = [this] { proc.inputMode = inputCombo.getSelectedId() - 1; proc.saveSwitches(); };
    deviceLabel.setFont (FontOptions (14.0f, Font::bold));
    meterHint.setText (t ("Toc\303\241 la guitarra: esta barra se tiene que mover."), dontSendNotification);
    meterHint.setColour (Label::textColourId, HDXLookAndFeel::textDim);
    for (auto* c : std::initializer_list<Component*> { &autoAudioButton, &audioDialogButton, &inputCombo, &deviceLabel, &meterHint, &meter })
        addChildComponent (c);

    // --- Switches
    auto addRow = [this] (const String& name, SwitchAction::Type type, int param)
    {
        auto r = std::make_unique<Row>();
        r->name.setText (name, dontSendNotification);
        r->name.setFont (FontOptions (15.0f, Font::bold));
        r->type = type;
        r->param = param;
        r->status.setFont (FontOptions (13.0f));
        if (type == SwitchAction::togglePedal)
        {
            int id = 1;
            for (int pp : kPedalChoices)
                r->target.addItem (t ("Prende/apaga: ") + String::fromUTF8 (P::info (pp).label), id++);
            int sel = 1;
            for (int k = 0; k < (int) std::size (kPedalChoices); ++k)
                if (kPedalChoices[k] == param) sel = k + 1;
            r->target.setSelectedId (sel, dontSendNotification);
        }
        else if (type == SwitchAction::tapTempo)  r->target.addItem ("Tap tempo del delay", 1);
        else                                      r->target.addItem (t ("Pedal de volumen"), 1);
        if (type != SwitchAction::togglePedal) { r->target.setSelectedId (1, dontSendNotification); r->target.setEnabled (false); }

        const int rowIndex = (int) rows.size();
        r->target.onChange = [this, rowIndex]
        {
            auto& row = *rows[(size_t) rowIndex];
            assignRowPedal (rowIndex, kPedalChoices[jlimit (0, (int) std::size (kPedalChoices) - 1, row.target.getSelectedId() - 1)]);
        };
        r->learn.onClick = [this, rowIndex] { learnRow (rowIndex); };
        for (auto* c : std::initializer_list<Component*> { &r->name, &r->status, &r->target, &r->learn })
            addChildComponent (c);
        rows.push_back (std::move (r));
    };
    addRow (t ("Switch A (AMP)"), SwitchAction::togglePedal, proc.footParam[0]);
    addRow (t ("Switch B (FX1)"), SwitchAction::togglePedal, proc.footParam[1]);
    addRow (t ("Switch C (FX2)"), SwitchAction::togglePedal, proc.footParam[2]);
    addRow (t ("Switch D (FX3)"), SwitchAction::togglePedal, proc.footParam[3]);
    addRow (t ("TAP"), SwitchAction::tapTempo, -1);
    addRow (t ("Pedal de expresi\303\263n"), SwitchAction::expression, P::volPedal);

    pcToggle.setToggleState (proc.switches.programChangeLoadsPresets, dontSendNotification);
    pcToggle.onClick = [this] { proc.switches.programChangeLoadsPresets = pcToggle.getToggleState(); proc.saveSwitches(); };
    addChildComponent (pcToggle);

    // --- Salida
    outStereo.setRadioGroupId (77);
    outConsole.setRadioGroupId (77);
    const bool mono = proc.engine.params.on (P::outMono);
    outConsole.setToggleState (mono, dontSendNotification);
    outStereo.setToggleState (! mono, dontSendNotification);
    limiter.setToggleState (proc.engine.params.on (P::limiterOn), dontSendNotification);
    outStereo.onClick  = [this] { if (outStereo.getToggleState())  proc.setParam (P::outMono, 0.0f); };
    outConsole.onClick = [this] { if (outConsole.getToggleState()) { proc.setParam (P::outMono, 1.0f); proc.setParam (P::limiterOn, 1.0f); limiter.setToggleState (true, dontSendNotification); } };
    limiter.onClick    = [this] { proc.setParam (P::limiterOn, limiter.getToggleState() ? 1.0f : 0.0f); };
    for (auto* c : std::initializer_list<Component*> { &outStereo, &outConsole, &limiter })
        addChildComponent (c);

    setWantsKeyboardFocus (true);
    setSize (820, 600);
    showPage (0);
    startTimerHz (15);
}

WizardComponent::~WizardComponent()
{
    proc.switches.stopLearning();
}

void WizardComponent::paint (Graphics& g)
{
    g.fillAll (HDXLookAndFeel::panel);
    g.setColour (HDXLookAndFeel::panelLight);
    g.fillRect (getLocalBounds().removeFromBottom (64));
}

void WizardComponent::showPage (int newPage)
{
    page = jlimit (0, numPages - 1, newPage);
    proc.switches.stopLearning();
    learningRow = -1;

    for (auto* c : std::initializer_list<Component*> { &autoAudioButton, &audioDialogButton, &inputCombo, &deviceLabel, &meterHint,
                                                       &meter, &pcToggle, &outStereo, &outConsole, &limiter })
        c->setVisible (false);
    for (auto& r : rows)
        for (auto* c : std::initializer_list<Component*> { &r->name, &r->status, &r->target, &r->learn })
            c->setVisible (false);

    const bool standalone = proc.isStandalone();
    stepLabel.setText ("Paso " + String (page + 1) + " de " + String (numPages), dontSendNotification);
    backButton.setEnabled (page > 0);
    nextButton.setButtonText (page == numPages - 1 ? "Terminar" : "Siguiente");

    switch (page)
    {
        case 0:
            title.setText (t ("Bienvenido a HD Extreme"), dontSendNotification);
            body.setText (t ("Vamos a dejar todo listo con tu POD HD300 en unos 5 minutos:\n\n"
                             "1. Que el sonido entre y salga por el POD.\n"
                             "2. Preparar el POD para que mande la guitarra limpia.\n"
                             "3. Que los switches A, B, C, D, TAP, los bancos y el pedal funcionen como en el POD.\n"
                             "4. Elegir la salida: auriculares o consola (sonidista).\n\n"
                             "Queda guardado para siempre. Si m\303\241s adelante quer\303\251s cambiar algo, toc\303\241 \"Asistente...\" arriba.\n\n"
                             "Antes de seguir: conect\303\241 el POD a la PC por USB y prendelo."), dontSendNotification);
            break;

        case 1:
            title.setText (t ("1. Audio"), dontSendNotification);
            if (standalone)
            {
                body.setText (t ("Toc\303\241 el bot\303\263n: busca el driver ASIO del POD y lo deja en 48 kHz y 128 muestras (latencia baja).\n"
                                 "Si no aparece el POD, instal\303\241 el driver de line6.com, reinici\303\241 y volv\303\251 a probar."),
                              dontSendNotification);
                for (auto* c : std::initializer_list<Component*> { &autoAudioButton, &audioDialogButton, &inputCombo, &deviceLabel, &meterHint, &meter })
                    c->setVisible (true);
               #if JucePlugin_Build_Standalone
                if (auto* h = StandalonePluginHolder::getInstance())
                    deviceLabel.setText (AudioSetup::describe (h->deviceManager), dontSendNotification);
               #endif
            }
            else
                body.setText (t ("Est\303\241s usando HD Extreme como plugin: el audio lo maneja tu DAW (Reaper, Cubase...). "
                                 "En el DAW eleg\303\255 el driver ASIO del POD, 48 kHz y buffer 128. Segu\303\255 al paso siguiente."),
                              dontSendNotification);
            break;

        case 2:
            title.setText (t ("2. Preparar el POD"), dontSendNotification);
            body.setText (t ("El POD le manda a la PC el sonido de SU preset. Para que HD Extreme reciba la guitarra limpia:\n\n"
                             "\342\200\242 USB Monitor al m\303\255nimo: en el POD entr\303\241 a SETUP y baj\303\241 \"USB Monitor Level\" "
                             "(si no, escuch\303\241s la guitarra limpia mezclada).\n\n"
                             "\342\200\242 Presets limpios: con HD Edit, arm\303\241 un preset con AMP, FX1, FX2 y FX3 apagados y copialo en "
                             "los bancos que vayas a usar. As\303\255, aunque cambies de banco o de preset en el POD, la se\303\261al sigue limpia.\n\n"
                             "\342\200\242 Para el modo PEDAL: en esos presets dej\303\241 los efectos del POD sin efecto audible "
                             "(delay y reverb con la mezcla en 0, modulaci\303\263n con profundidad 0). Al pisar A-D el POD los prende, "
                             "pero no cambian el sonido: el que cambia es HD Extreme.\n\n"
                             "\342\200\242 Si vas a ir a la consola: atr\303\241s del POD pon\303\251 OUTPUT MODE en STUDIO y us\303\241 la salida XLR."),
                          dontSendNotification);
            break;

        case 3:
            title.setText (t ("3. Switches del POD"), dontSendNotification);
            body.setText (t ("Pon\303\251 el POD en modo PEDAL (apret\303\241 MODE hasta que la luz quede amarilla). "
                             "En cada fila eleg\303\255 qu\303\251 prende ese switch, toc\303\241 \"Pisar ahora\" y pis\303\241 el switch del POD. "
                             "Para el pedal, movelo de punta a punta. Lo que no configures sigue funcionando con el teclado."),
                          dontSendNotification);
            for (auto& r : rows)
                for (auto* c : std::initializer_list<Component*> { &r->name, &r->status, &r->target, &r->learn })
                    c->setVisible (true);
            pcToggle.setVisible (true);
            refreshSwitchRows();
            break;

        case 4:
            title.setText (t ("4. Salida"), dontSendNotification);
            body.setText (t ("El sonido procesado sale por las salidas del POD (y por sus auriculares).\n\n"
                             "Para el sonidista: us\303\241 la salida balanceada XLR LEFT de atr\303\241s del POD directo a la consola (no hace falta caja directa), "
                             "con OUTPUT MODE en STUDIO. Si hay zumbido, prob\303\241 el interruptor de masa (ground lift). Para un ampli de guitarra, us\303\241 la salida de 1/4\" L/MONO con OUTPUT MODE en LIVE.\n\n"
                             "Eleg\303\255 \"Consola\": suma izquierda y derecha y activa el limitador para que no sature.\n\n"
                             "El volumen final ajustalo con la perilla Salida de HD Extreme y el MASTER del POD."),
                          dontSendNotification);
            for (auto* c : std::initializer_list<Component*> { &outStereo, &outConsole, &limiter })
                c->setVisible (true);
            break;

        case 5:
            title.setText (t ("\302\241Listo!"), dontSendNotification);
            body.setText (t ("La configuraci\303\263n qued\303\263 guardada.\n\n"
                             "C\303\263mo funciona ahora, igual que tu HD300:\n"
                             "\342\200\242 Modo PRESET (luz verde): A-D y los bancos (A+B / B+C) cargan el preset de HD Extreme "
                             "guardado en la misma ubicaci\303\263n. Al guardar un preset, eleg\303\255 \"Guardar en 1A\", \"1B\", etc.\n"
                             "\342\200\242 Modo PEDAL (luz amarilla): A-D prenden y apagan los pedales que elegiste.\n"
                             "\342\200\242 TAP marca el tiempo del delay y el pedal controla el volumen.\n\n"
                             "Siguiente paso: busc\303\241 un ampli y una caja en TONE3000 y guard\303\241 tu primer preset en 1A."),
                          dontSendNotification);
            break;
    }
    resized();
    repaint();
}

void WizardComponent::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto footer = getLocalBounds().removeFromBottom (64).reduced (24, 14);
    r.removeFromBottom (64);

    skipButton.setBounds (footer.removeFromLeft (170));
    nextButton.setBounds (footer.removeFromRight (120));
    footer.removeFromRight (8);
    backButton.setBounds (footer.removeFromRight (100));
    footer.removeFromRight (12);
    stepLabel.setBounds (footer);

    title.setBounds (r.removeFromTop (36));
    r.removeFromTop (6);

    if (page == 1)
    {
        body.setBounds (r.removeFromTop (70));
        r.removeFromTop (8);
        auto b = r.removeFromTop (36);
        autoAudioButton.setBounds (b.removeFromLeft (300));
        b.removeFromLeft (10);
        audioDialogButton.setBounds (b.removeFromLeft (160));
        r.removeFromTop (10);
        deviceLabel.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        inputCombo.setBounds (r.removeFromTop (30).removeFromLeft (520));
        r.removeFromTop (16);
        meterHint.setBounds (r.removeFromTop (22));
        meter.setBounds (r.removeFromTop (18).removeFromLeft (520));
    }
    else if (page == 3)
    {
        body.setBounds (r.removeFromTop (66));
        r.removeFromTop (6);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (40).reduced (0, 4);
            row->name.setBounds (line.removeFromLeft (150));
            row->target.setBounds (line.removeFromLeft (230));
            line.removeFromLeft (8);
            row->learn.setBounds (line.removeFromLeft (110));
            line.removeFromLeft (8);
            row->status.setBounds (line);
        }
        r.removeFromTop (8);
        pcToggle.setBounds (r.removeFromTop (44));
    }
    else if (page == 4)
    {
        body.setBounds (r.removeFromTop (200));
        r.removeFromTop (6);
        outConsole.setBounds (r.removeFromTop (30));
        outStereo.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        limiter.setBounds (r.removeFromTop (30));
    }
    else
        body.setBounds (r);
}

bool WizardComponent::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey && learningRow >= 0)
    {
        proc.switches.stopLearning();
        learningRow = -1;
        refreshSwitchRows();
        return true;
    }
    return false;
}

void WizardComponent::timerCallback()
{
    meter.level = proc.engine.inputPeak.load();
    meter.repaint();
    if (page == 3)
    {
        if (learningRow >= 0 && proc.switches.getLearning() < 0)
            learningRow = -1; // ya se asignó
        refreshSwitchRows();
    }
}

static int entryFor (const SwitchMap& m, SwitchAction::Type type, int param)
{
    if (type == SwitchAction::togglePedal) return m.indexOf (SwitchAction::togglePedal, param);
    if (type == SwitchAction::tapTempo)    return m.indexOf (SwitchAction::tapTempo);
    return m.indexOf (SwitchAction::expression, param);
}

void WizardComponent::refreshSwitchRows()
{
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto& r = *rows[(size_t) i];
        const int idx = entryFor (proc.switches, r.type, r.param);
        if (idx < 0) continue;
        const auto& b = proc.switches.entries()[(size_t) idx].binding;
        const bool learning = learningRow == i;
        const bool fromPod = b.isSet() && b.source != SwitchBinding::key;
        r.learn.setButtonText (learning ? "Cancelar" : (fromPod ? "Volver a pisar" : "Pisar ahora"));
        r.status.setText (learning ? t ("Esperando... pis\303\241 el switch del POD") :
                          fromPod  ? t ("\342\234\223 ") + b.describe()
                                   : t ("Sin asignar (sigue andando: ") + b.describe() + ")", dontSendNotification);
        r.status.setColour (Label::textColourId, learning ? HDXLookAndFeel::accent : fromPod ? HDXLookAndFeel::good : HDXLookAndFeel::textDim);
    }
}

void WizardComponent::learnRow (int row)
{
    if (learningRow == row)
    {
        proc.switches.stopLearning();
        learningRow = -1;
        refreshSwitchRows();
        return;
    }
    auto& r = *rows[(size_t) row];
    const int idx = entryFor (proc.switches, r.type, r.param);
    if (idx < 0) return;
    proc.switches.startLearning (idx);
    learningRow = row;
    grabKeyboardFocus();
    refreshSwitchRows();
}

void WizardComponent::assignRowPedal (int row, int pedalParam)
{
    auto& r = *rows[(size_t) row];
    if (pedalParam == r.param) return;
    // Pasar lo que ya se aprendió del POD al pedal nuevo.
    const int oldIdx = proc.switches.indexOf (SwitchAction::togglePedal, r.param);
    const int newIdx = proc.switches.indexOf (SwitchAction::togglePedal, pedalParam);
    if (oldIdx >= 0 && newIdx >= 0)
    {
        auto& entries = proc.switches.entries();
        auto oldBinding = entries[(size_t) oldIdx].binding;
        if (oldBinding.isSet() && oldBinding.source != SwitchBinding::key)
        {
            entries[(size_t) newIdx].binding = oldBinding;
            entries[(size_t) oldIdx].binding = {};
            proc.saveSwitches();
        }
    }
    r.param = pedalParam;
    if (row < 4) proc.setFootParam (row, pedalParam);
    refreshSwitchRows();
}
