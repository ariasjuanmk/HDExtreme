#include "PluginEditor.h"
#include "AudioSetup.h"
#include "Wizard.h"

#if JucePlugin_Build_Standalone
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;

//==============================================================================
const Colour HDXLookAndFeel::bg         { 0xff1b1816 };
const Colour HDXLookAndFeel::panel      { 0xff262220 };
const Colour HDXLookAndFeel::panelLight { 0xff342f2b };
const Colour HDXLookAndFeel::accent     { 0xffe8a43e };
const Colour HDXLookAndFeel::text       { 0xfff1ebe4 };
const Colour HDXLookAndFeel::textDim    { 0xff9d938a };
const Colour HDXLookAndFeel::warn       { 0xffff7a45 };
const Colour HDXLookAndFeel::good       { 0xff7fb069 };

HDXLookAndFeel::HDXLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, bg);
    setColour (Label::textColourId, text);
    setColour (TextButton::buttonColourId, panelLight);
    setColour (TextButton::buttonOnColourId, accent);
    setColour (TextButton::textColourOffId, text);
    setColour (TextButton::textColourOnId, bg);
    setColour (ToggleButton::textColourId, text);
    setColour (ToggleButton::tickColourId, accent);
    setColour (TextEditor::backgroundColourId, bg);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, panelLight);
    setColour (TextEditor::focusedOutlineColourId, accent);
    setColour (TextEditor::highlightColourId, accent.withAlpha (0.35f));
    setColour (ListBox::backgroundColourId, panel);
    setColour (ComboBox::backgroundColourId, panelLight);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::outlineColourId, panelLight);
    setColour (ComboBox::arrowColourId, accent);
    setColour (PopupMenu::backgroundColourId, panel);
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, accent);
    setColour (PopupMenu::highlightedTextColourId, bg);
    setColour (Slider::textBoxTextColourId, text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, accent);
    setColour (Slider::rotarySliderOutlineColourId, panelLight);
    setColour (ScrollBar::thumbColourId, panelLight);
    setColour (AlertWindow::backgroundColourId, panel);
    setColour (AlertWindow::textColourId, text);
    setColour (DocumentWindow::backgroundColourId, bg);
}

void HDXLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                        float start, float end, Slider& s)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float size = jmin (bounds.getWidth(), bounds.getHeight());
    auto r = bounds.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float radius = size * 0.5f;
    const float angle = start + pos * (end - start);
    const auto fill = s.findColour (Slider::rotarySliderFillColourId);

    Path track;
    track.addCentredArc (c.x, c.y, radius - 3, radius - 3, 0, start, end, true);
    g.setColour (panelLight);
    g.strokePath (track, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (c.x, c.y, radius - 3, radius - 3, 0, start, angle, true);
    g.setColour (fill);
    g.strokePath (value, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));

    auto knob = r.reduced (size * 0.2f);
    g.setGradientFill (ColourGradient (Colour (0xff4a423c), knob.getCentreX(), knob.getY(),
                                       Colour (0xff221e1b), knob.getCentreX(), knob.getBottom(), false));
    g.fillEllipse (knob);
    g.setColour (Colour (0xff11100f));
    g.drawEllipse (knob, 1.2f);

    const float kr = knob.getWidth() * 0.5f;
    Point<float> p1 (c.x + kr * 0.3f * std::sin (angle), c.y - kr * 0.3f * std::cos (angle));
    Point<float> p2 (c.x + kr * 0.85f * std::sin (angle), c.y - kr * 0.85f * std::cos (angle));
    g.setColour (text);
    g.drawLine ({ p1, p2 }, 2.5f);
}

void HDXLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? accent : base;
    if (down) c = c.darker (0.2f);
    else if (over) c = c.brighter (0.08f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 6.0f);
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (HDXLookAndFeel::bg);
    g.fillRoundedRectangle (r, 3.0f);
    const float db = Decibels::gainToDecibels (level, -60.0f);
    const float frac = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    g.setColour (db > -1.0f ? HDXLookAndFeel::warn : (db > -12.0f ? HDXLookAndFeel::accent : HDXLookAndFeel::good));
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * frac), 3.0f);
}

void FootSwitch::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat();
    const float d = jmin (r.getWidth(), r.getHeight() - 12.0f);
    auto led = Rectangle<float> (r.getCentreX() - 5, r.getY(), 10, 10);
    auto sw = Rectangle<float> (r.getCentreX() - d * 0.5f, r.getY() + 14, d, d).reduced (2);
    const bool on = getToggleState();

    g.setColour (on ? Colour (0xffff4e3a) : Colour (0xff4a1d18));
    g.fillEllipse (led);
    if (on)
    {
        g.setColour (Colour (0xffff4e3a).withAlpha (0.35f));
        g.fillEllipse (led.expanded (4));
    }

    g.setGradientFill (ColourGradient (Colour (0xffd9d4ce), sw.getCentreX(), sw.getY(),
                                       Colour (0xff6f6962), sw.getCentreX(), sw.getBottom(), false));
    g.fillEllipse (down ? sw.reduced (2) : sw);
    g.setColour (over ? HDXLookAndFeel::accent : Colour (0xff11100f));
    g.drawEllipse (sw, 1.5f);
    g.setColour (Colour (0xff8f8880));
    g.drawEllipse (sw.reduced (d * 0.18f), 1.0f);
}

//==============================================================================
PedalComponent::PedalComponent (HDXProcessor& p, int sw, std::initializer_list<int> knobParams, Colour c)
    : proc (p), switchParam (sw), colour (c)
{
    title.setText (String::fromUTF8 (P::info (sw).label).toUpperCase(), dontSendNotification);
    title.setFont (FontOptions (14.0f, Font::bold));
    title.setJustificationType (Justification::centred);
    title.setColour (Label::textColourId, HDXLookAndFeel::bg);
    addAndMakeVisible (title);

    bindingLabel.setFont (FontOptions (11.0f));
    bindingLabel.setJustificationType (Justification::centred);
    bindingLabel.setColour (Label::textColourId, HDXLookAndFeel::textDim);
    addAndMakeVisible (bindingLabel);

    footswitch.setClickingTogglesState (true);
    footswitch.setTooltip (juce::String (juce::CharPointer_UTF8 ("Prender/apagar. Asign\303\241 un switch del POD en \"Switches / MIDI...\"")));
    switchAttachment = std::make_unique<ButtonAttachment> (proc.apvts, P::info (sw).id, footswitch);
    addAndMakeVisible (footswitch);

    for (int id : knobParams)
    {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 64, 16);
        k->slider.setColour (Slider::rotarySliderFillColourId, colour);
        k->slider.setTextValueSuffix (P::info (id).suffix);
        k->att = std::make_unique<SliderAttachment> (proc.apvts, P::info (id).id, k->slider);
        k->slider.setDoubleClickReturnValue (true, P::info (id).def);
        k->label.setText (String::fromUTF8 (P::info (id).label), dontSendNotification);
        k->label.setFont (FontOptions (12.0f));
        k->label.setJustificationType (Justification::centred);
        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);
        knobs.push_back (std::move (k));
    }
    addChildComponent (extraButton);
}

void PedalComponent::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3);
    const bool on = proc.engine.params.on (switchParam);
    g.setColour (HDXLookAndFeel::panelLight.interpolatedWith (colour, on ? 0.10f : 0.0f));
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (on ? colour : colour.withMultipliedSaturation (0.3f).withMultipliedBrightness (0.6f));
    g.fillRoundedRectangle (r.removeFromTop (26), 9.0f);
    g.setColour (Colour (0xff11100f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3), 9.0f, 1.0f);
}

void PedalComponent::resized()
{
    auto r = getLocalBounds().reduced (6);
    title.setBounds (r.removeFromTop (20));
    r.removeFromTop (4);
    bindingLabel.setBounds (r.removeFromBottom (14));
    footswitch.setBounds (r.removeFromBottom (62).withSizeKeepingCentre (56, 62));
    if (hasExtra)
    {
        extraButton.setVisible (true);
        extraButton.setBounds (r.removeFromBottom (24).withSizeKeepingCentre (70, 22));
    }
    const int n = (int) knobs.size();
    const int cols = n <= 1 ? 1 : 2;
    const int rows = (n + cols - 1) / cols;
    const int cw = r.getWidth() / cols;
    const int rh = rows > 0 ? r.getHeight() / rows : r.getHeight();
    for (int i = 0; i < n; ++i)
    {
        auto cell = Rectangle<int> (r.getX() + (i % cols) * cw, r.getY() + (i / cols) * rh, cw, rh);
        if (n == 3 && i == 2) cell = Rectangle<int> (r.getX(), r.getY() + rh, r.getWidth(), rh);
        knobs[(size_t) i]->label.setBounds (cell.removeFromTop (15));
        knobs[(size_t) i]->slider.setBounds (cell.withSizeKeepingCentre (jmin (cell.getWidth(), 76), cell.getHeight()));
    }
}

//==============================================================================
// Ventana de asignación de switches (MIDI del POD / pedalera / teclado)
class SwitchesComponent : public Component, private Timer
{
public:
    explicit SwitchesComponent (HDXProcessor& p) : proc (p)
    {
        intro.setText (juce::String (juce::CharPointer_UTF8 ("1) Toc\303\241 \"Aprender\" en una acci\303\263n.  2) Pis\303\241 el switch del POD (o toc\303\241 una tecla).  ")) +
                       juce::String (juce::CharPointer_UTF8 ("Si en el monitor de abajo no aparece nada al pisar, el POD no est\303\241 mandando MIDI por USB: ")) +
                       juce::String (juce::CharPointer_UTF8 ("us\303\241 teclas o el cambio de preset del POD.")), dontSendNotification);
        intro.setFont (FontOptions (13.0f));
        intro.setJustificationType (Justification::topLeft);
        addAndMakeVisible (intro);

        for (int i = 0; i < (int) proc.switches.entries().size(); ++i)
        {
            auto row = std::make_unique<Row>();
            row->name.setText (proc.switches.entries()[(size_t) i].action.label(), dontSendNotification);
            row->learn.setButtonText ("Aprender");
            row->clear.setButtonText ("Borrar");
            row->learn.onClick = [this, i]
            {
                if (proc.switches.getLearning() == i) proc.switches.stopLearning();
                else proc.switches.startLearning (i);
                grabKeyboardFocus();
                refresh();
            };
            row->clear.onClick = [this, i]
            {
                proc.switches.entries()[(size_t) i].binding = {};
                proc.saveSwitches();
                refresh();
            };
            for (auto* c : std::initializer_list<Component*> { &row->name, &row->binding, &row->learn, &row->clear })
                addAndMakeVisible (c);
            rows.push_back (std::move (row));
        }

        pcToggle.setButtonText ("Cambiar de preset en el POD cambia de preset en HD Extreme (programa 1 = primer preset de la lista)");
        pcToggle.setToggleState (proc.switches.programChangeLoadsPresets, dontSendNotification);
        pcToggle.onClick = [this] { proc.switches.programChangeLoadsPresets = pcToggle.getToggleState(); proc.saveSwitches(); };
        addAndMakeVisible (pcToggle);

        monitorTitle.setText ("Monitor MIDI (lo que llega del POD u otra pedalera):", dontSendNotification);
        monitorTitle.setFont (FontOptions (13.0f, Font::bold));
        addAndMakeVisible (monitorTitle);
        monitor.setMultiLine (true);
        monitor.setReadOnly (true);
        monitor.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::plain));
        addAndMakeVisible (monitor);

       #if JucePlugin_Build_Standalone
        if (auto* holder = StandalonePluginHolder::getInstance())
        {
            midiButton.setButtonText ("Entradas MIDI...");
            midiButton.onClick = [holder] { holder->showAudioSettingsDialog(); };
            addAndMakeVisible (midiButton);
        }
       #endif

        setWantsKeyboardFocus (true);
        setSize (760, 640);
        refresh();
        startTimerHz (10);
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::escapeKey && proc.switches.getLearning() >= 0) { proc.switches.stopLearning(); refresh(); return true; }
        proc.handleKey (k.getKeyCode());
        refresh();
        return true;
    }

    void paint (Graphics& g) override { g.fillAll (HDXLookAndFeel::panel); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        intro.setBounds (r.removeFromTop (52));
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (28);
            row->name.setBounds (line.removeFromLeft (250));
            row->clear.setBounds (line.removeFromRight (80).reduced (2));
            row->learn.setBounds (line.removeFromRight (100).reduced (2));
            row->binding.setBounds (line);
        }
        r.removeFromTop (8);
        pcToggle.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        auto t = r.removeFromTop (22);
        if (midiButton.isVisible()) midiButton.setBounds (t.removeFromRight (140));
        monitorTitle.setBounds (t);
        monitor.setBounds (r);
    }

private:
    void timerCallback() override { refresh(); }

    void refresh()
    {
        const int learning = proc.switches.getLearning();
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& b = proc.switches.entries()[(size_t) i].binding;
            auto& row = *rows[(size_t) i];
            row.binding.setText (learning == i ? juce::String (juce::CharPointer_UTF8 ("Pis\303\241 el switch o toc\303\241 una tecla... (Esc cancela)")) : b.describe(), dontSendNotification);
            row.binding.setColour (Label::textColourId, learning == i ? HDXLookAndFeel::accent
                                                                      : (b.isSet() ? HDXLookAndFeel::text : HDXLookAndFeel::textDim));
            row.learn.setToggleState (learning == i, dontSendNotification);
        }
        const auto log = proc.midiLog.isEmpty() ? String (juce::String (juce::CharPointer_UTF8 ("(todav\303\255a no lleg\303\263 nada)"))) : proc.midiLog.joinIntoString ("\n");
        if (monitor.getText() != log) monitor.setText (log, false);
    }

    struct Row { Label name, binding; TextButton learn, clear; };
    HDXProcessor& proc;
    Label intro, monitorTitle;
    std::vector<std::unique_ptr<Row>> rows;
    ToggleButton pcToggle;
    TextEditor monitor;
    TextButton midiButton;
};

//==============================================================================
static void styleSmallLabel (Label& l, const String& t, bool dim = true)
{
    l.setText (t, dontSendNotification);
    l.setFont (FontOptions (13.0f));
    l.setColour (Label::textColourId, dim ? HDXLookAndFeel::textDim : HDXLookAndFeel::text);
}

HDXPanel::HDXPanel (HDXProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    // --- Encabezado
    titleLabel.setText ("HD Extreme", dontSendNotification);
    titleLabel.setFont (FontOptions (26.0f, Font::bold));
    titleLabel.setColour (Label::textColourId, HDXLookAndFeel::accent);
    addAndMakeVisible (titleLabel);
    styleSmallLabel (deviceLabel, "");
    addAndMakeVisible (deviceLabel);

   #if JucePlugin_Build_Standalone
    if (proc.isStandalone())
    {
        audioButton.onClick = [] { if (auto* h = StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog(); };
        audioButton.setTooltip ("Elegir placa de audio, frecuencia, buffer y entradas MIDI");
        recommendedButton.onClick = [this]
        {
            if (auto* h = StandalonePluginHolder::getInstance())
            {
                auto err = AudioSetup::applyRecommended (h->deviceManager);
                h->getMuteInputValue().setValue (false);
                h->saveAudioDeviceState();
                proc.setStatus (err.isEmpty() ? "Listo: " + AudioSetup::describe (h->deviceManager) : err, err.isNotEmpty());
            }
        };
        recommendedButton.setTooltip ("Busca el ASIO de Line 6 / POD y lo deja en 48 kHz y 128 muestras");
        addAndMakeVisible (audioButton);
        addAndMakeVisible (recommendedButton);
    }
   #endif

    inputCombo.addItem ("Guitarra: canal 1", 1);
    inputCombo.addItem ("Guitarra: canal 2", 2);
    inputCombo.addItem ("Guitarra: 1 + 2", 3);
    inputCombo.setSelectedId (proc.inputMode.load() + 1, dontSendNotification);
    inputCombo.onChange = [this] { proc.inputMode = inputCombo.getSelectedId() - 1; proc.saveSwitches(); };
    inputCombo.setTooltip (juce::String (juce::CharPointer_UTF8 ("Por qu\303\251 canal llega la guitarra. Con el POD HD300 normalmente 1 + 2.")));
    addAndMakeVisible (inputCombo);

    switchesButton.onClick = [this] { showSwitches(); };
    switchesButton.setTooltip ("Asignar los switches del POD, una pedalera MIDI o teclas a cada pedal");
    addAndMakeVisible (switchesButton);
    helpButton.onClick = [this] { showGuide(); };
    addAndMakeVisible (helpButton);
    zoomButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Tama\303\261o de la ventana (tambi\303\251n Ctrl + / Ctrl - / Ctrl 0, o arrastr\303\241 la esquina)")));
    zoomButton.onClick = [this] { showZoomMenu(); };
    addAndMakeVisible (zoomButton);

    // --- Biblioteca
    for (auto* b : { &ampsTab, &pedalsTab, &cabsTab, &presetsTab, &exploreTab })
        addAndMakeVisible (b);
    exploreTab.onClick = [this] { setTab (Tab::explore); };
    exploreTab.setTooltip (juce::String (juce::CharPointer_UTF8 ("Tendencias, \303\272ltimos y tus favoritos de TONE3000, sin salir de la app")));
    feedCombo.addItem ("Tendencias", 1);
    feedCombo.addItem (juce::String (juce::CharPointer_UTF8 ("\303\232ltimos publicados")), 2);
    feedCombo.addItem ("Mis favoritos", 3);
    feedCombo.addItem ("Mis descargas", 4);
    feedCombo.setSelectedId (1, dontSendNotification);
    feedKindCombo.addItem ("Amplis", 1);
    feedKindCombo.addItem ("Pedales", 2);
    feedKindCombo.addItem ("Cajas", 3);
    feedKindCombo.setSelectedId (1, dontSendNotification);
    feedCombo.onChange = [this] { loadFeed(); };
    feedKindCombo.onChange = [this] { loadFeed(); };
    addChildComponent (feedCombo);
    addChildComponent (feedKindCombo);
    ampsTab.onClick    = [this] { setTab (Tab::amps); };
    pedalsTab.onClick  = [this] { setTab (Tab::pedals); };
    cabsTab.onClick    = [this] { setTab (Tab::cabs); };
    presetsTab.onClick = [this] { setTab (Tab::presets); };

    t3kButton.setColour (TextButton::buttonColourId, Colour (0xff3a2f25));
    t3kButton.onClick = [this] { startTone3000(); };
    t3kButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Abre el cat\303\241logo de TONE3000 en tu navegador; lo que elijas se baja a tu biblioteca con tu cuenta")));
    t3kMenuButton.onClick = [this] { showTone3000Menu(); };
    poweredBy.setFont (FontOptions (12.0f), false, Justification::centredLeft);
    poweredBy.setColour (HyperlinkButton::textColourId, HDXLookAndFeel::textDim);
    for (auto* c : std::initializer_list<Component*> { &t3kButton, &t3kMenuButton, &poweredBy })
        addAndMakeVisible (c);

    searchBox.setTextToShowWhenEmpty ("Buscar...", HDXLookAndFeel::textDim);
    searchBox.onTextChange = [this] { refreshList(); };
    addAndMakeVisible (searchBox);

    list.setRowHeight (34);
    list.setColour (ListBox::outlineColourId, HDXLookAndFeel::panelLight);
    list.setOutlineThickness (1);
    addAndMakeVisible (list);

    addButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (juce::String (juce::CharPointer_UTF8 ("Eleg\303\255 amplis o pedales (.nam), cajas (.wav), presets o paquetes")),
                                                 File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"),
                                                 "*.nam;*.wav;*.hdxpreset;*.hdextreme");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles
                                  | FileBrowserComponent::canSelectMultipleItems,
                              [this] (const FileChooser& fc) { addFiles (fc.getResults()); });
    };
    folderButton.onClick = [this]
    {
        dirOf (tab).startAsProcess();
    };
    importButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (juce::String (juce::CharPointer_UTF8 ("Eleg\303\255 un paquete .hdextreme")),
                                                 File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"),
                                                 "*.hdextreme;*.zip");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this] (const FileChooser& fc) { if (fc.getResult().existsAsFile()) importPack (fc.getResult()); });
    };
    refreshButton.onClick = [this] { refreshList(); };
    for (auto* b : { &addButton, &folderButton, &importButton, &refreshButton })
        addAndMakeVisible (b);

    // --- Cadena
    styleSmallLabel (pedalTitle, "PEDAL (captura NAM)");
    styleSmallLabel (ampTitle, "AMPLI (modelo NAM)");
    styleSmallLabel (irTitle, "CAJA (IR)");
    for (auto* l : { &pedalName, &ampName, &irName })
    {
        l->setFont (FontOptions (16.0f, Font::bold));
        l->setMinimumHorizontalScale (0.6f);
    }
    for (auto* l : { &pedalCredit, &ampCredit, &irCredit })
    {
        l->setFont (FontOptions (11.5f));
        l->setColour (Label::textColourId, HDXLookAndFeel::textDim);
        l->setMinimumHorizontalScale (0.7f);
    }
    warningLabel.setColour (Label::textColourId, HDXLookAndFeel::warn);
    warningLabel.setFont (FontOptions (12.5f));
    warningLabel.setJustificationType (Justification::topLeft);
    pedalSwitch.setClickingTogglesState (true);
    ampSwitch.setClickingTogglesState (true);
    irSwitch.setClickingTogglesState (true);
    pedalAtt = std::make_unique<ButtonAttachment> (proc.apvts, P::info (P::pedalOn).id, pedalSwitch);
    ampAtt = std::make_unique<ButtonAttachment> (proc.apvts, P::info (P::ampOn).id, ampSwitch);
    irAtt  = std::make_unique<ButtonAttachment> (proc.apvts, P::info (P::irOn).id, irSwitch);
    pedalClear.onClick = [this] { proc.clearPedal(); };
    ampClear.onClick = [this] { proc.clearAmp(); };
    irClear.onClick  = [this] { proc.clearIR(); };
    for (auto* c : std::initializer_list<Component*> { &pedalTitle, &pedalName, &pedalCredit, &ampTitle, &ampName, &ampCredit,
                                                       &irTitle, &irName, &irCredit, &warningLabel, &pedalSwitch, &ampSwitch,
                                                       &irSwitch, &pedalClear, &ampClear, &irClear })
        addAndMakeVisible (c);

    // --- Pedalera
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::gateOn,  std::initializer_list<int> { P::gateDb }, Colour (0xff7fb069)));
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::boostOn, std::initializer_list<int> { P::boostDb, P::boostTone }, Colour (0xff6fbf73)));
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::eqOn,    std::initializer_list<int> { P::bassDb, P::midDb, P::trebleDb }, Colour (0xffd9c36a)));
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::compOn,  std::initializer_list<int> { P::compThresh, P::compRatio, P::compMakeup }, Colour (0xff5fa8d3)));
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::delayOn, std::initializer_list<int> { P::delayMs, P::delayFb, P::delayMix, P::delayTone }, Colour (0xffb08ad8)));
    pedals.push_back (std::make_unique<PedalComponent> (proc, P::revOn,   std::initializer_list<int> { P::revSize, P::revDamp, P::revMix }, Colour (0xff6cc5c0)));
    pedals[4]->hasExtra = true;
    pedals[4]->extraButton.setButtonText ("TAP");
    pedals[4]->extraButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Toc\303\241 al ritmo para fijar el tiempo del delay")));
    pedals[4]->extraButton.onClick = [this] { proc.tapTempo(); };
    for (auto& ped : pedals) addAndMakeVisible (*ped);

    // --- Entrada / salida
    for (auto [k, l, id, name] : { std::tuple { &inputKnob, &inputLabel, (int) P::inputDb, "Entrada" },
                                   std::tuple { &outputKnob, &outputLabel, (int) P::outputDb, "Salida" } })
    {
        k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (Slider::TextBoxBelow, false, 64, 16);
        k->setTextValueSuffix (" dB");
        k->setDoubleClickReturnValue (true, 0.0);
        l->setText (name, dontSendNotification);
        l->setJustificationType (Justification::centred);
        l->setFont (FontOptions (13.0f, Font::bold));
        addAndMakeVisible (k);
        addAndMakeVisible (l);
        (id == P::inputDb ? inputAtt : outputAtt) = std::make_unique<SliderAttachment> (proc.apvts, P::info (id).id, *k);
    }
    inputKnob.setTooltip (juce::String (juce::CharPointer_UTF8 ("Si el ampli suena sin fuerza, sub\303\255 la entrada; si distorsiona de m\303\241s, bajala.")));
    styleSmallLabel (gateLed, "");
    styleSmallLabel (compLed, "");
    for (auto* c : std::initializer_list<Component*> { &inMeter, &outMeter, &gateLed, &compLed })
        addAndMakeVisible (c);

    // --- Presets
    styleSmallLabel (presetTitle, "PRESET");
    presetName.setTextToShowWhenEmpty (juce::String (juce::CharPointer_UTF8 ("Nombre del preset (ej: R\303\255tmica Metal)")), HDXLookAndFeel::textDim);
    presetAuthor.setTextToShowWhenEmpty ("Tu nombre (opcional)", HDXLookAndFeel::textDim);
    presetName.onTextChange   = [this] { proc.presetName = presetName.getText(); };
    presetAuthor.onTextChange = [this] { proc.presetAuthor = presetAuthor.getText(); };
    saveButton.onClick   = [this] { savePreset(); };
    exportButton.onClick = [this] { exportPack(); };
    bankDownButton.onClick = [this] { proc.stepBank (-1); };
    bankUpButton.onClick   = [this] { proc.stepBank (+1); };
    prevButton.setTooltip ("Preset anterior (como el POD)");
    nextButton.setTooltip ("Preset siguiente (como el POD)");
    slotCombo.addItem (juce::String (juce::CharPointer_UTF8 ("Sin ubicaci\303\263n")), 1000);
    for (int i = 0; i < 128; ++i)
        slotCombo.addItem ("Guardar en " + SwitchMap::slotName (i), i + 1);
    slotCombo.setTooltip (juce::String (juce::CharPointer_UTF8 ("Ubicaci\303\263n del preset, igual que en el POD (banco 1-32, switch A-D)")));
    for (auto* c : std::initializer_list<Component*> { &bankDownButton, &bankUpButton, &podDisplay, &slotCombo })
        addAndMakeVisible (c);

    footStrip = std::make_unique<FootStrip> (proc);
    addAndMakeVisible (*footStrip);

    // --- Salida
    styleSmallLabel (outTitle, "SALIDA");
    monoAtt = std::make_unique<ButtonAttachment> (proc.apvts, P::info (P::outMono).id, monoButton);
    limiterAtt = std::make_unique<ButtonAttachment> (proc.apvts, P::info (P::limiterOn).id, limiterButton);
    monoButton.setTooltip ("Suma izquierda y derecha: lo que suele pedir el sonidista para la consola");
    limiterButton.setTooltip ("Evita picos que saturen la consola");
    volPedalSlider.setSliderStyle (Slider::LinearHorizontal);
    volPedalSlider.setTextBoxStyle (Slider::TextBoxRight, false, 54, 18);
    volPedalSlider.setTextValueSuffix (" %");
    volPedalSlider.setColour (Slider::trackColourId, HDXLookAndFeel::accent);
    volPedalAtt = std::make_unique<SliderAttachment> (proc.apvts, P::info (P::volPedal).id, volPedalSlider);
    styleSmallLabel (volPedalLabel, juce::String (juce::CharPointer_UTF8 ("Pedal de volumen (expresi\303\263n)")));
    wizardButton.onClick = [this] { showWizard(); };
    wizardButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Vuelve a abrir la configuraci\303\263n guiada de la primera vez")));
    for (auto* c : std::initializer_list<Component*> { &outTitle, &monoButton, &limiterButton, &volPedalSlider, &volPedalLabel, &wizardButton })
        addAndMakeVisible (c);

    prevButton.onClick   = [this] { proc.stepPreset (-1); };
    nextButton.onClick   = [this] { proc.stepPreset (+1); };
    exportButton.setTooltip ("Crea un archivo .hdextreme con el preset, el ampli y el IR, listo para pasar a otra persona");
    for (auto* c : std::initializer_list<Component*> { &presetTitle, &presetName, &presetAuthor, &saveButton, &exportButton,
                                                       &prevButton, &nextButton })
        addAndMakeVisible (c);

    styleSmallLabel (statusLabel, juce::String (juce::CharPointer_UTF8 ("Arrastr\303\241 archivos .nam, .wav o .hdextreme a la ventana para agregarlos.")));
    addAndMakeVisible (statusLabel);

    setWantsKeyboardFocus (true);
    setSize (HDXEditor::designW, HDXEditor::designH);

    proc.addChangeListener (this);
    if (! proc.isWizardDone())
    {
        SafePointer<HDXPanel> safe (this);
        Timer::callAfterDelay (600, [safe] { if (safe != nullptr && safe->isShowing()) safe->showWizard(); });
    }
    setTab (Tab::amps);
    updateLabels();
    startTimerHz (30);
}

HDXPanel::~HDXPanel()
{
    if (switchesWindow != nullptr) delete switchesWindow.getComponent();
    if (wizardWindow != nullptr) delete wizardWindow.getComponent();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void HDXPanel::paint (Graphics& g)
{
    g.fillAll (HDXLookAndFeel::bg);
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (52);
    area.removeFromBottom (28);
    auto left = area.removeFromLeft (320);
    g.setColour (HDXLookAndFeel::panel);
    g.fillRoundedRectangle (left.toFloat(), 10.0f);
    area.removeFromLeft (12);
    auto chain = area.removeFromTop (128);
    g.fillRoundedRectangle (chain.toFloat(), 10.0f);
    area.removeFromTop (12);
    auto bottom = area.removeFromBottom (172);
    g.fillRoundedRectangle (bottom.toFloat(), 10.0f);
    area.removeFromBottom (12);
    area.removeFromBottom (140);
    g.setColour (Colour (0xff2c2724));
    g.fillRoundedRectangle (area.toFloat(), 10.0f);

    if (dragOver)
    {
        g.setColour (HDXLookAndFeel::accent.withAlpha (0.15f));
        g.fillAll();
        g.setColour (HDXLookAndFeel::accent);
        g.drawRect (getLocalBounds(), 4);
        g.setFont (FontOptions (24.0f, Font::bold));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("Solt\303\241 para agregar a la biblioteca")), getLocalBounds(), Justification::centred);
    }
}

void HDXPanel::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto header = area.removeFromTop (52).withTrimmedBottom (12);
    titleLabel.setBounds (header.removeFromLeft (160));
    helpButton.setBounds (header.removeFromRight (36).reduced (0, 4));
    header.removeFromRight (6);
    zoomButton.setBounds (header.removeFromRight (64).reduced (0, 4));
    header.removeFromRight (8);
    switchesButton.setBounds (header.removeFromRight (150).reduced (0, 4));
    header.removeFromRight (8);
    wizardButton.setBounds (header.removeFromRight (100).reduced (0, 4));
    header.removeFromRight (8);
    if (audioButton.isVisible())
    {
        audioButton.setBounds (header.removeFromRight (90).reduced (0, 4));
        header.removeFromRight (8);
        recommendedButton.setBounds (header.removeFromRight (110).reduced (0, 4));
        header.removeFromRight (8);
    }
    inputCombo.setBounds (header.removeFromRight (170).reduced (0, 4));
    header.removeFromRight (8);
    deviceLabel.setBounds (header);

    statusLabel.setBounds (area.removeFromBottom (24));
    area.removeFromBottom (4);

    // Biblioteca
    auto left = area.removeFromLeft (320).reduced (10);
    {
        auto tabs = left.removeFromTop (30);
        const int w = tabs.getWidth() / 5;
        ampsTab.setBounds (tabs.removeFromLeft (w).reduced (1, 0));
        pedalsTab.setBounds (tabs.removeFromLeft (w).reduced (1, 0));
        cabsTab.setBounds (tabs.removeFromLeft (w).reduced (1, 0));
        presetsTab.setBounds (tabs.removeFromLeft (w).reduced (1, 0));
        exploreTab.setBounds (tabs.reduced (1, 0));
        left.removeFromTop (8);
        auto t3kRow = left.removeFromTop (32);
        t3kMenuButton.setBounds (t3kRow.removeFromRight (36).reduced (2, 0));
        t3kButton.setBounds (t3kRow.reduced (2, 0));
        poweredBy.setBounds (left.removeFromTop (18).reduced (2, 0));
        left.removeFromTop (6);
        {
            auto sb = left.removeFromTop (28);
            searchBox.setBounds (sb);
            feedCombo.setBounds (sb.removeFromLeft (sb.getWidth() * 3 / 5).withTrimmedRight (4));
            feedKindCombo.setBounds (sb);
        }
        left.removeFromTop (8);
        auto bottom = left.removeFromBottom (64);
        auto row1 = bottom.removeFromTop (30);
        addButton.setBounds (row1.removeFromLeft (row1.getWidth() / 2).reduced (2, 0));
        importButton.setBounds (row1.reduced (2, 0));
        bottom.removeFromTop (4);
        folderButton.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).reduced (2, 0));
        refreshButton.setBounds (bottom.reduced (2, 0));
        left.removeFromBottom (8);
        list.setBounds (left);
    }
    area.removeFromLeft (12);

    // Cadena
    auto chain = area.removeFromTop (128).reduced (14, 8);
    {
        podDisplay.setBounds (chain.removeFromRight (300).reduced (0, 2));
        chain.removeFromRight (12);
        warningLabel.setBounds (chain.removeFromBottom (30));
        const int cw = chain.getWidth() / 3;
        auto a = chain.removeFromLeft (cw).withTrimmedRight (8);
        auto b = chain.removeFromLeft (cw).withTrimmedRight (8);
        auto c = chain.withTrimmedRight (8);
        for (auto [box, title, name, credit, sw, clear] :
             { std::tuple { a, &pedalTitle, &pedalName, &pedalCredit, &pedalSwitch, &pedalClear },
               std::tuple { b, &ampTitle, &ampName, &ampCredit, &ampSwitch, &ampClear },
               std::tuple { c, &irTitle, &irName, &irCredit, &irSwitch, &irClear } })
        {
            auto swArea = box.removeFromLeft (58);
            sw->setBounds (swArea.withSizeKeepingCentre (50, 62));
            box.removeFromLeft (6);
            title->setBounds (box.removeFromTop (16));
            name->setBounds (box.removeFromTop (24));
            auto lastRow = box.removeFromTop (24);
            clear->setBounds (lastRow.removeFromRight (64).reduced (0, 2));
            credit->setBounds (lastRow);
        }
    }
    area.removeFromTop (12);

    // Abajo: entrada/salida y presets
    auto bottom = area.removeFromBottom (172).reduced (14, 10);
    {
        auto io = bottom.removeFromLeft (300);
        auto knobsArea = io.removeFromLeft (170);
        auto c1 = knobsArea.removeFromLeft (85), c2 = knobsArea;
        inputLabel.setBounds (c1.removeFromTop (18));
        inputKnob.setBounds (c1);
        outputLabel.setBounds (c2.removeFromTop (18));
        outputKnob.setBounds (c2);
        io.removeFromLeft (10);
        io.removeFromTop (14);
        inMeter.setBounds (io.removeFromTop (12));
        io.removeFromTop (8);
        outMeter.setBounds (io.removeFromTop (12));
        io.removeFromTop (10);
        gateLed.setBounds (io.removeFromTop (20));
        compLed.setBounds (io.removeFromTop (20));

        bottom.removeFromLeft (14);
        auto out = bottom.removeFromLeft (210);
        outTitle.setBounds (out.removeFromTop (20));
        monoButton.setBounds (out.removeFromTop (26));
        limiterButton.setBounds (out.removeFromTop (26));
        volPedalLabel.setBounds (out.removeFromTop (18));
        volPedalSlider.setBounds (out.removeFromTop (24));

        bottom.removeFromLeft (14);
        auto pr = bottom;
        presetTitle.setBounds (pr.removeFromTop (20));
        auto row = pr.removeFromTop (30);
        presetName.setBounds (row.removeFromLeft (row.getWidth() * 3 / 5).withTrimmedRight (8));
        presetAuthor.setBounds (row);
        pr.removeFromTop (8);
        auto row2 = pr.removeFromTop (30);
        prevButton.setBounds (row2.removeFromLeft (34));
        row2.removeFromLeft (4);
        nextButton.setBounds (row2.removeFromLeft (34));
        row2.removeFromLeft (8);
        bankDownButton.setBounds (row2.removeFromLeft (72));
        row2.removeFromLeft (4);
        bankUpButton.setBounds (row2.removeFromLeft (72));
        row2.removeFromLeft (8);
        slotCombo.setBounds (row2);
        pr.removeFromTop (8);
        auto row3 = pr.removeFromTop (30);
        saveButton.setBounds (row3.removeFromLeft (row3.getWidth() * 2 / 5).withTrimmedRight (6));
        exportButton.setBounds (row3);
    }
    area.removeFromBottom (12);

    // Fila de switches como el POD
    footStrip->setBounds (area.removeFromBottom (128));
    area.removeFromBottom (12);

    // Pedalera
    auto board = area.reduced (8);
    const int w = board.getWidth() / (int) pedals.size();
    for (auto& ped : pedals)
        ped->setBounds (board.removeFromLeft (w).reduced (3, 0));
}

//==============================================================================
bool HDXPanel::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && onZoom && getZoom)
    {
        const auto ch = k.getTextCharacter();
        const int code = k.getKeyCode();
        if (ch == '+' || ch == '=' || code == KeyPress::numberPadAdd) { onZoom (getZoom() + 0.1f); return true; }
        if (ch == '-' || code == KeyPress::numberPadSubtract)          { onZoom (getZoom() - 0.1f); return true; }
        if (ch == '0' || code == KeyPress::numberPad0)                 { onZoom (HDXEditor::fitScale()); return true; }
    }
    if (dynamic_cast<TextEditor*> (getCurrentlyFocusedComponent()) != nullptr)
        return false;
    proc.handleKey (k.getKeyCode());
    return true;
}

void HDXPanel::timerCallback()
{
    inMeter.setLevel (proc.engine.inputPeak.load());
    outMeter.setLevel (proc.engine.outputPeak.load());

    const bool gateOn = proc.engine.params.on (P::gateOn);
    const bool open = proc.engine.gateIsOpen.load();
    gateLed.setText (gateOn ? (open ? "Puerta: abierta" : "Puerta: cerrada (silencio)") : "Puerta: apagada", dontSendNotification);
    gateLed.setColour (Label::textColourId, gateOn && open ? HDXLookAndFeel::good : HDXLookAndFeel::textDim);
    const float red = proc.engine.compReductionDb.load();
    compLed.setText (proc.engine.params.on (P::compOn) ? "Compresor: -" + String (red, 1) + " dB" : "", dontSendNotification);

    for (auto& ped : pedals) ped->repaint();

    static int counter = 0;
    if (++counter % 30 == 0) updateLabels();
}

void HDXPanel::changeListenerCallback (ChangeBroadcaster*)
{
    statusLabel.setText (proc.status, dontSendNotification);
    statusLabel.setColour (Label::textColourId, proc.statusIsError ? HDXLookAndFeel::warn : HDXLookAndFeel::textDim);
    if (! presetName.hasKeyboardFocus (true) && presetName.getText() != proc.presetName)
        presetName.setText (proc.presetName, false);
    if (! presetAuthor.hasKeyboardFocus (true) && presetAuthor.getText() != proc.presetAuthor)
        presetAuthor.setText (proc.presetAuthor, false);
    if (proc.libraryVersion.load() != lastLibraryVersion)
    {
        lastLibraryVersion = proc.libraryVersion.load();
        refreshList();
    }
    if (proc.missingPromptVersion.load() != lastMissingPrompt)
    {
        lastMissingPrompt = proc.missingPromptVersion.load();
        if (! proc.missingT3K.empty())
        {
            const int n = (int) proc.missingT3K.size();
            auto opts = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon, "Bajar de TONE3000",
                            "Este preset usa " + String (n) + (n == 1 ? " tono" : " tonos")
                            + juce::String (juce::CharPointer_UTF8 (" de TONE3000 que no ten\303\251s en tu biblioteca.\n\nSe bajan gratis con tu cuenta de TONE3000 ")) +
                              juce::String (juce::CharPointer_UTF8 ("(se abre el navegador si hace falta iniciar sesi\303\263n).")),
                            "Bajar", "Ahora no", this);
            AlertWindow::showAsync (opts, [this] (int r)
            {
                if (r == 1) askForTone3000Key ([this] { proc.fetchMissingFromTone3000(); });
            });
        }
    }
    updateLabels();
    list.repaint();
}

void HDXPanel::updateLabels()
{
    // Asignaciones visibles en cada pedal
    for (auto& ped : pedals)
        for (auto& e : proc.switches.entries())
            if (e.action.type == SwitchAction::togglePedal && e.action.param == ped->getSwitchParam())
                ped->setBindingText (e.binding.describe());

    String warn;
   #if JucePlugin_Build_Standalone
    if (auto* h = StandalonePluginHolder::getInstance())
    {
        deviceLabel.setText (AudioSetup::describe (h->deviceManager), dontSendNotification);
        if ((bool) h->getMuteInputValue().getValue())
            warn << juce::String (juce::CharPointer_UTF8 ("La entrada est\303\241 silenciada: toc\303\241 \"Config. POD\" o desmarc\303\241 \"Mute audio input\" en Audio...\n"));
       #if JUCE_WINDOWS
        if (h->deviceManager.getCurrentAudioDevice() != nullptr
            && ! h->deviceManager.getCurrentAudioDeviceType().containsIgnoreCase ("ASIO"))
            warn << juce::String (juce::CharPointer_UTF8 ("No est\303\241s usando ASIO: la latencia va a ser alta. Instal\303\241 el driver de Line 6 y toc\303\241 \"Config. POD\".\n"));
       #endif
        if (AudioSetup::isLine6 (h->deviceManager))
            warn << juce::String (juce::CharPointer_UTF8 ("\302\277Escuch\303\241s la guitarra limpia mezclada? En el POD baj\303\241 \"USB Monitor\" al m\303\255nimo.\n"));
    }
    else
   #endif
        deviceLabel.setText ("Modo plugin (VST3): la placa la maneja tu DAW", dontSendNotification);

    auto setSlot = [] (Label& name, Label& credit, const File& f, const String& empty)
    {
        name.setText (f.existsAsFile() ? f.getFileNameWithoutExtension() : empty, dontSendNotification);
        name.setColour (Label::textColourId, f.existsAsFile() ? HDXLookAndFeel::text : HDXLookAndFeel::textDim);
        const auto c = Library::readCredit (f);
        credit.setText (f.existsAsFile() ? (c.isValid() ? c.describe() : String ("archivo propio")) : String(), dontSendNotification);
    };
    auto pedal = proc.engine.getPedalFile();
    auto amp = proc.engine.getAmpFile();
    auto ir = proc.engine.getIRFile();
    setSlot (pedalName, pedalCredit, pedal, "(opcional)");
    setSlot (ampName, ampCredit, amp, juce::String (juce::CharPointer_UTF8 ("(eleg\303\255 un ampli)")));
    setSlot (irName, irCredit, ir, "(sin caja)");

    {
        const auto slotTxt = proc.currentSlot >= 0 ? SwitchMap::slotName (proc.currentSlot) : String ("--");
        const auto pad = proc.currentSlot >= 0 && proc.currentSlot < 36 ? "0" + slotTxt : slotTxt;
        const bool empty = proc.currentSlot >= 0 && ! proc.library.findPresetAtSlot (proc.currentSlot).existsAsFile();
        podDisplay.set (pad, "BANK " + pad + (proc.podMode.load() == 0 ? "   PRESET" : "   PEDAL"),
                        empty ? String (juce::String (juce::CharPointer_UTF8 ("(vac\303\255o: Guardar preset)"))) : proc.presetName.isNotEmpty() ? proc.presetName : String ("(sin preset)"));
    }
    if (! slotCombo.isPopupActive())
    {
        const int want = proc.currentSlot >= 0 ? proc.currentSlot : proc.library.nextFreeSlot();
        slotCombo.setSelectedId (want >= 0 ? want + 1 : 1000, dontSendNotification);
    }
    t3kButton.setEnabled (tab != Tab::presets && tab != Tab::explore && ! proc.tone3000.isBusy());
    t3kButton.setButtonText (tab == Tab::pedals ? "Buscar pedales en TONE3000"
                           : tab == Tab::cabs   ? "Buscar cajas en TONE3000"
                                                : "Buscar amplis en TONE3000");

    const auto rateWarn = proc.engine.getAmpWarning();
    if (rateWarn.isNotEmpty()) warn << rateWarn << "\n";
    if (amp.existsAsFile() && ! ir.existsAsFile() && ! Library::readCredit (amp).title.containsIgnoreCase ("full"))
        warn << "Consejo: casi todos los amplis NAM son de cabezal solo y necesitan una caja (IR).";
    warningLabel.setText (warn.trim(), dontSendNotification);
}

//==============================================================================
void HDXPanel::setTab (Tab t)
{
    tab = t;
    ampsTab.setToggleState (t == Tab::amps, dontSendNotification);
    pedalsTab.setToggleState (t == Tab::pedals, dontSendNotification);
    cabsTab.setToggleState (t == Tab::cabs, dontSendNotification);
    presetsTab.setToggleState (t == Tab::presets, dontSendNotification);
    exploreTab.setToggleState (t == Tab::explore, dontSendNotification);
    searchBox.setVisible (t != Tab::explore);
    feedCombo.setVisible (t == Tab::explore);
    feedKindCombo.setVisible (t == Tab::explore);
    if (t == Tab::explore) loadFeed();
    refreshList();
    updateLabels();
}

void HDXPanel::loadFeed()
{
    feedItems.clear();
    feedNeedsConnect = false;
    feedMessage = "Cargando TONE3000...";
    list.updateContent(); list.repaint();
    if (! proc.tone3000.hasKey())
    {
        feedMessage = juce::String (juce::CharPointer_UTF8 ("Falta la clave de TONE3000: toc\303\241 \"Buscar en TONE3000\" para cargarla."));
        list.updateContent(); list.repaint();
        return;
    }
    const int feedId = feedCombo.getSelectedId();
    if ((feedId == 3 || feedId == 4 || ! proc.tone3000.isConnected()) && ! proc.tone3000.isConnected())
    {
        feedNeedsConnect = true;
        feedMessage = juce::String (juce::CharPointer_UTF8 ("Toc\303\241 ac\303\241 para conectar tu cuenta de TONE3000."));
        list.updateContent(); list.repaint();
        return;
    }
    const auto feed = feedId == 2 ? Tone3000::Feed::latest : feedId == 3 ? Tone3000::Feed::favorites
                    : feedId == 4 ? Tone3000::Feed::downloaded : Tone3000::Feed::trending;
    const auto kind = feedKindCombo.getSelectedId() == 2 ? Library::Kind::pedal
                    : feedKindCombo.getSelectedId() == 3 ? Library::Kind::cab : Library::Kind::amp;
    SafePointer<HDXPanel> safe (this);
    proc.tone3000.listFeed (feed, kind, [safe] (bool ok, String err, juce::Array<Tone3000::ToneInfo> items)
    {
        if (safe == nullptr || safe->tab != Tab::explore) return;
        safe->feedItems = items;
        safe->feedMessage = ok ? (items.isEmpty() ? String ("No hay tonos de este tipo en esta lista.") : String()) : err;
        safe->list.updateContent();
        safe->list.repaint();
    });
}

void HDXPanel::refreshList()
{
    if (tab == Tab::explore) { list.updateContent(); list.repaint(); return; }
    Array<File> all = tab == Tab::presets ? proc.library.listPresets() : proc.library.list (kindOf (tab));
    const auto q = searchBox.getText().trim();
    shown.clear();
    shownSlots.clear();
    for (auto& f : all)
    {
        if (q.isEmpty() || f.getRelativePathFrom (proc.library.getRoot()).containsIgnoreCase (q)
            || Library::readCredit (f).creator.containsIgnoreCase (q))
        {
            shown.add (f);
            int slot = -1;
            if (tab == Tab::presets)
            {
                Preset p;
                if (proc.library.loadPreset (f, p).wasOk()) slot = p.slot;
            }
            shownSlots.add (slot);
        }
    }
    list.updateContent();
    list.repaint();
}

int HDXPanel::getNumRows()
{
    if (tab == Tab::explore) return feedItems.isEmpty() ? 1 : feedItems.size();
    return shown.isEmpty() ? 1 : shown.size();
}

void HDXPanel::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (tab == Tab::explore)
    {
        if (feedItems.isEmpty())
        {
            if (row != 0) return;
            g.setColour (feedNeedsConnect ? HDXLookAndFeel::accent : HDXLookAndFeel::textDim);
            g.setFont (FontOptions (13.0f));
            g.drawFittedText (feedMessage, 10, 0, w - 20, h, Justification::centredLeft, 2);
            return;
        }
        if (! isPositiveAndBelow (row, feedItems.size())) return;
        const auto& it = feedItems.getReference (row);
        if (selected)
        {
            g.setColour (HDXLookAndFeel::panelLight);
            g.fillRoundedRectangle (2.0f, 2.0f, (float) w - 4.0f, (float) h - 4.0f, 5.0f);
        }
        g.setColour (HDXLookAndFeel::text);
        g.setFont (FontOptions (14.0f));
        g.drawText (it.title, 10, 2, w - 20, h / 2 + 2, Justification::centredLeft, true);
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (11.5f));
        g.drawText (it.creator + juce::String (juce::CharPointer_UTF8 ("  \302\267  ")) + it.license.toUpperCase() + juce::String (juce::CharPointer_UTF8 ("  \302\267  ")) + String (it.downloads) + " descargas",
                    10, h / 2, w - 20, h / 2 - 2, Justification::centredLeft, true);
        return;
    }
    if (shown.isEmpty())
    {
        if (row != 0) return;
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (13.0f));
        const String msg = tab == Tab::amps   ? juce::String (juce::CharPointer_UTF8 ("Todav\303\255a no hay amplis. Toc\303\241 \"Buscar amplis en TONE3000\" o arrastr\303\241 archivos .nam ac\303\241."))
                         : tab == Tab::pedals ? juce::String (juce::CharPointer_UTF8 ("Todav\303\255a no hay pedales. Toc\303\241 \"Buscar pedales en TONE3000\" o arrastr\303\241 capturas .nam ac\303\241."))
                         : tab == Tab::cabs   ? juce::String (juce::CharPointer_UTF8 ("Todav\303\255a no hay cajas. Toc\303\241 \"Buscar cajas en TONE3000\" o arrastr\303\241 IRs .wav ac\303\241."))
                                              : juce::String (juce::CharPointer_UTF8 ("Todav\303\255a no hay presets. Arm\303\241 un sonido y toc\303\241 \"Guardar preset\"."));
        g.drawFittedText (msg, 10, 0, w - 20, h, Justification::centredLeft, 2);
        return;
    }
    if (! isPositiveAndBelow (row, shown.size())) return;

    const auto& f = shown.getReference (row);
    const bool current = (tab == Tab::amps && f == proc.engine.getAmpFile())
                      || (tab == Tab::pedals && f == proc.engine.getPedalFile())
                      || (tab == Tab::cabs && f == proc.engine.getIRFile())
                      || (tab == Tab::presets && ((shownSlots[row] >= 0 && shownSlots[row] == proc.currentSlot)
                                                  || (shownSlots[row] < 0 && f.getFileNameWithoutExtension() == Library::safeFileName (proc.presetName))));

    if (selected || current)
    {
        g.setColour (current ? HDXLookAndFeel::accent.withAlpha (0.22f) : HDXLookAndFeel::panelLight);
        g.fillRoundedRectangle (2.0f, 2.0f, (float) w - 4.0f, (float) h - 4.0f, 5.0f);
    }

    const auto baseDir = dirOf (tab);
    String sub = f.getParentDirectory() == baseDir ? String() : f.getParentDirectory().getRelativePathFrom (baseDir);
    const auto credit = Library::readCredit (f);
    if (credit.isValid() && sub.isNotEmpty())
        sub = credit.title + juce::String (juce::CharPointer_UTF8 ("  \302\267  ")) + credit.creator;
    const int slot = shownSlots[row];
    const auto name = (tab == Tab::presets ? (slot >= 0 ? SwitchMap::slotName (slot) : String ("--")) + "   " : String())
                      + f.getFileNameWithoutExtension();

    g.setColour (current ? HDXLookAndFeel::accent : HDXLookAndFeel::text);
    g.setFont (FontOptions (15.0f, current ? Font::bold : Font::plain));
    g.drawText (name, 10, sub.isEmpty() ? 0 : 2, w - 20, sub.isEmpty() ? h : h / 2 + 2, Justification::centredLeft, true);
    if (sub.isNotEmpty())
    {
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (12.0f));
        g.drawText (sub, 10, h / 2, w - 20, h / 2 - 2, Justification::centredLeft, true);
    }
}

void HDXPanel::listBoxItemClicked (int row, const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) showRowMenu (row);
    else activateRow (row);
}

void HDXPanel::returnKeyPressed (int row) { activateRow (row); }

void HDXPanel::activateRow (int row)
{
    if (tab == Tab::explore)
    {
        if (feedItems.isEmpty())
        {
            if (feedNeedsConnect)
            {
                SafePointer<HDXPanel> safe (this);
                proc.tone3000.connect ([safe] (bool, String msg)
                {
                    if (safe == nullptr) return;
                    safe->proc.setStatus (msg);
                    safe->loadFeed();
                }, getTopLevelComponent());
            }
            return;
        }
        if (isPositiveAndBelow (row, feedItems.size()))
            proc.downloadTone3000 (feedItems[row].id, feedItems[row].kind);
        return;
    }
    if (! isPositiveAndBelow (row, shown.size())) return;
    const auto f = shown[row];
    if (tab != Tab::presets)
    {
        proc.loadFile (kindOf (tab), f);
        return;
    }
    Preset p;
    auto r = proc.library.loadPreset (f, p);
    if (r.failed()) proc.setStatus (r.getErrorMessage(), true);
    else proc.applyPreset (p);
}

void HDXPanel::showRowMenu (int row)
{
    if (tab == Tab::explore) return;
    if (! isPositiveAndBelow (row, shown.size())) return;
    const auto f = shown[row];
    const auto credit = Library::readCredit (f);
    PopupMenu m;
    m.addItem ("Mostrar en la carpeta", [f] { f.revealToUser(); });
    if (credit.isValid() && credit.url.startsWith ("https://"))
        m.addItem ("Ver en TONE3000 (" + credit.creator + ")", [credit] { URL (credit.url).launchInDefaultBrowser(); });
    m.addSeparator();
    m.addItem ("Mover a la papelera...", [this, f]
    {
        auto opts = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon, "Mover a la papelera",
                        juce::String (juce::CharPointer_UTF8 ("\302\277Mover \"")) + f.getFileName() + juce::String (juce::CharPointer_UTF8 ("\" a la papelera?\n(Lo pod\303\251s recuperar desde la papelera.)")),
                        "Mover", "Cancelar", this);
        AlertWindow::showAsync (opts, [this, f] (int result)
        {
            if (result != 1) return;
            if (f == proc.engine.getAmpFile())   proc.clearAmp();
            if (f == proc.engine.getPedalFile()) proc.clearPedal();
            if (f == proc.engine.getIRFile())    proc.clearIR();
            Library::creditFileFor (f).moveToTrash();
            f.moveToTrash();
            refreshList();
        });
    });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (list));
}

//==============================================================================
void HDXPanel::askForTone3000Key (std::function<void()> then)
{
    if (proc.tone3000.hasKey()) { then(); return; }

    auto* w = new AlertWindow ("Clave de TONE3000",
                               juce::String (juce::CharPointer_UTF8 ("Para buscar en TONE3000 hace falta la clave p\303\272blica de la app (empieza con t3k_pub_).\n")) +
                               juce::String (juce::CharPointer_UTF8 ("Se crea gratis en tone3000.com > Configuraci\303\263n > API. La gu\303\255a explica c\303\263mo.")),
                               MessageBoxIconType::InfoIcon, this);
    w->addTextEditor ("key", proc.tone3000.getKey(), juce::String (juce::CharPointer_UTF8 ("Clave p\303\272blica (t3k_pub_...)")));
    w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Abrir tone3000.com/api", 2);
    w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w, then] (int r)
    {
        if (r == 2) URL ("https://www.tone3000.com/api").launchInDefaultBrowser();
        if (r == 1)
        {
            const auto key = w->getTextEditorContents ("key").trim();
            if (key.startsWith ("t3k_pub_"))
            {
                proc.tone3000.setKey (key);
                then();
            }
            else
                proc.setStatus (juce::String (juce::CharPointer_UTF8 ("Esa no parece una clave p\303\272blica de TONE3000 (tiene que empezar con t3k_pub_).")), true);
        }
    }), true);
}

void HDXPanel::startTone3000()
{
    if (tab == Tab::presets || tab == Tab::explore) setTab (Tab::amps);
    const auto kind = kindOf (tab);
    askForTone3000Key ([this, kind] { proc.browseTone3000 (kind, getTopLevelComponent()); updateLabels(); });
}

void HDXPanel::showTone3000Menu()
{
    PopupMenu m;
    m.addSectionHeader (proc.tone3000.isConnected() ? "TONE3000: cuenta conectada" : "TONE3000: sin conectar");
    m.addItem ("Abrir tone3000.com", [] { URL ("https://www.tone3000.com").launchInDefaultBrowser(); });
    m.addItem ("Cambiar la clave de la app...", [this]
    {
        proc.tone3000.setKey ({});
        askForTone3000Key ([] {});
    });
    m.addItem ("Desconectar mi cuenta", proc.tone3000.isConnected(), false, [this]
    {
        proc.tone3000.disconnect();
        proc.setStatus ("Cuenta de TONE3000 desconectada.");
    });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (t3kMenuButton));
}

//==============================================================================
void HDXPanel::savePreset()
{
    auto p = proc.currentPreset();
    if (p.name.isEmpty())
    {
        proc.setStatus (juce::String (juce::CharPointer_UTF8 ("Pon\303\251 un nombre al preset antes de guardarlo.")), true);
        presetName.grabKeyboardFocus();
        return;
    }
    const int id = slotCombo.getSelectedId();
    p.slot = (id >= 1 && id <= 128) ? id - 1 : -1;
    File written;
    String displaced;
    auto r = proc.library.savePreset (p, written, &displaced);
    if (r.failed()) { proc.setStatus (r.getErrorMessage(), true); return; }
    proc.currentSlot = p.slot;
    proc.setStatus ("Preset guardado" + (p.slot >= 0 ? " en " + SwitchMap::slotName (p.slot) : String()) + ": " + p.name
                    + (displaced.isNotEmpty() ? "  (\"" + displaced + juce::String (juce::CharPointer_UTF8 ("\" qued\303\263 sin ubicaci\303\263n)")) : String()));
    refreshList();
}

void HDXPanel::exportPack()
{
    auto p = proc.currentPreset();
    if (p.name.isEmpty())
    {
        proc.setStatus (juce::String (juce::CharPointer_UTF8 ("Pon\303\251 un nombre al preset antes de exportarlo.")), true);
        presetName.grabKeyboardFocus();
        return;
    }
    if (p.ampFile.isEmpty() && p.irFile.isEmpty() && p.pedalFile.isEmpty())
    {
        proc.setStatus (juce::String (juce::CharPointer_UTF8 ("Carg\303\241 al menos un ampli, un pedal o una caja para exportar.")), true);
        return;
    }
    auto def = File::getSpecialLocation (File::userDesktopDirectory).getChildFile (Library::safeFileName (p.name) + ".hdextreme");
    chooser = std::make_unique<FileChooser> ("Guardar paquete para compartir", def, "*.hdextreme");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this, p] (const FileChooser& fc)
                          {
                              auto dest = fc.getResult();
                              if (dest == File()) return;
                              dest = dest.withFileExtension ("hdextreme");
                              int fromT3K = 0;
                              auto r = proc.library.exportPack (p, dest, &fromT3K);
                              if (r.failed()) { proc.setStatus (r.getErrorMessage(), true); return; }
                              proc.setStatus ("Paquete listo: " + dest.getFileName()
                                              + (fromT3K > 0 ? "  (lo de TONE3000 va como enlace: quien lo abra lo baja con su cuenta)" : String()));
                              dest.revealToUser();
                          });
}

void HDXPanel::importPack (const File& f)
{
    Preset p;
    auto r = proc.library.importPack (f, p);
    if (r.failed()) { proc.setStatus (r.getErrorMessage(), true); return; }
    refreshList();
    proc.applyPreset (p);
    proc.setStatus ("Paquete importado: " + p.name + (p.author.isNotEmpty() ? "  (por " + p.author + ")" : String()));
}

void HDXPanel::addFiles (const Array<File>& files)
{
    int added = 0;
    StringArray errors;
    File last;
    const auto namDest = tab == Tab::pedals ? Library::Kind::pedal : Library::Kind::amp;
    for (auto& f : files)
    {
        if (f.isDirectory())
        {
            addFiles (f.findChildFiles (File::findFiles, true, "*.nam;*.wav;*.hdxpreset"));
            continue;
        }
        if (Library::isPackFile (f)) { importPack (f); continue; }

        File copied;
        auto r = proc.library.addFile (f, copied, namDest);
        if (r.failed()) errors.add (r.getErrorMessage());
        else { ++added; last = copied; }
    }
    if (added > 0)
    {
        if (Library::isIRFile (last))       setTab (Tab::cabs);
        else if (Library::isAmpFile (last)) setTab (namDest == Library::Kind::pedal ? Tab::pedals : Tab::amps);
        else                                setTab (Tab::presets);
        if (added == 1 && ! Library::isPresetFile (last))
            proc.loadFile (Library::isIRFile (last) ? Library::Kind::cab : namDest, last);
    }
    if (! errors.isEmpty()) proc.setStatus (errors.joinIntoString (juce::String (juce::CharPointer_UTF8 ("  \302\267  "))), true);
    else if (added > 1)     proc.setStatus ("Se agregaron " + String (added) + " archivos a la biblioteca.");
}

bool HDXPanel::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& s : files)
    {
        File f (s);
        if (f.isDirectory() || Library::isAmpFile (f) || Library::isIRFile (f) || Library::isPresetFile (f) || Library::isPackFile (f))
            return true;
    }
    return false;
}

void HDXPanel::filesDropped (const StringArray& files, int, int)
{
    dragOver = false;
    repaint();
    Array<File> fs;
    for (auto& s : files) fs.add (File (s));
    addFiles (fs);
}

//==============================================================================
void HDXPanel::showSwitches()
{
    if (switchesWindow != nullptr) { switchesWindow->toFront (true); return; }
    DialogWindow::LaunchOptions o;
    o.content.setOwned (new SwitchesComponent (proc));
    o.dialogTitle = "Switches del POD / MIDI / teclado";
    o.dialogBackgroundColour = HDXLookAndFeel::panel;
    o.escapeKeyTriggersCloseButton = false;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.componentToCentreAround = this;
    switchesWindow = o.launchAsync();
}

void HDXPanel::showWizard()
{
    if (wizardWindow != nullptr) { wizardWindow->toFront (true); return; }
    DialogWindow::LaunchOptions o;
    SafePointer<HDXPanel> safe (this);
    o.content.setOwned (new WizardComponent (proc, [safe]
    {
        // Cerrar la ventana después de salir del clic (si no, se borra el botón mientras se usa).
        MessageManager::callAsync ([safe]
        {
            if (safe == nullptr) return;
            if (safe->wizardWindow != nullptr) delete safe->wizardWindow.getComponent();
            safe->updateLabels();
        });
    }));
    o.dialogTitle = "Configurar HD Extreme";
    o.dialogBackgroundColour = HDXLookAndFeel::panel;
    o.escapeKeyTriggersCloseButton = false;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    wizardWindow = o.launchAsync();
}

void HDXPanel::showGuide()
{
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, juce::String (juce::CharPointer_UTF8 ("Gu\303\255a r\303\241pida")),
        juce::String (juce::CharPointer_UTF8 ("1. Conect\303\241 el POD por USB, abr\303\255 HD Extreme y toc\303\241 \"Config. POD\".\n")) +
        juce::String (juce::CharPointer_UTF8 ("2. En el POD: arm\303\241 un preset con el ampli y los efectos apagados, y baj\303\241 \"USB Monitor\" al m\303\255nimo.\n")) +
        juce::String (juce::CharPointer_UTF8 ("3. En Amplis toc\303\241 \"Buscar amplis en TONE3000\": eleg\303\255 uno en el navegador y se baja solo. Hac\303\251 lo mismo en Cajas.\n")) +
        juce::String (juce::CharPointer_UTF8 ("4. Opcional: en Pedales busc\303\241 la captura de un pedal real (por ejemplo un Tube Screamer).\n")) +
        juce::String (juce::CharPointer_UTF8 ("5. Ajust\303\241 Entrada hasta que suene con fuerza. Prend\303\251 los pedales que quieras y guard\303\241 el preset.\n")) +
        juce::String (juce::CharPointer_UTF8 ("6. En \"Switches / MIDI...\" asign\303\241 los switches del POD (o teclas) a cada pedal.\n")) +
        "7. \"Exportar para compartir\" crea un archivo para pasarle a otra persona. Lo de TONE3000 viaja como enlace.\n\n"
        "Atajos: teclas 1-9 prenden/apagan pedales, flechas cambian de preset, T = tap tempo.", "Entendido", this);
}

//==============================================================================
// Pantalla y fila de switches con el aspecto del POD HD300
void PodDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0d0d0e));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Colour (0xff3a3a3c));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    auto inner = r.reduced (10.0f);
    // Display rojo de 7 segmentos ("06C")
    auto seg = inner.removeFromLeft (92.0f);
    g.setColour (Colour (0xff1a0806));
    g.fillRoundedRectangle (seg, 4.0f);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 38.0f, Font::bold));
    g.setColour (Colour (0xffff3b22).withAlpha (0.10f));
    g.drawText ("888", seg, Justification::centred);
    g.setColour (Colour (0xffff3b22));
    g.drawText (s, seg, Justification::centred);

    inner.removeFromLeft (10.0f);
    // Pantalla azul
    g.setGradientFill (ColourGradient (Colour (0xff5b7fd6), inner.getX(), inner.getY(),
                                       Colour (0xff3e5fb8), inner.getX(), inner.getBottom(), false));
    g.fillRoundedRectangle (inner, 4.0f);
    g.setColour (Colours::white.withAlpha (0.95f));
    auto lines = inner.reduced (8.0f, 6.0f);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 15.0f, Font::bold));
    g.drawText (l1, lines.removeFromTop (lines.getHeight() / 2), Justification::centredLeft, true);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 16.0f, Font::plain));
    g.drawFittedText (l2, lines.toNearestInt(), Justification::centredLeft, 1, 0.7f);
}

void FootStrip::timerCallback()
{
    const int bank = proc.currentSlot < 0 ? 0 : proc.currentSlot / 4;
    if (bank != nameBank || ++tick % 20 == 0)
    {
        nameBank = bank;
        for (int i = 0; i < 4; ++i)
        {
            Preset p;
            auto f = proc.library.findPresetAtSlot (bank * 4 + i);
            names[i] = f.existsAsFile() && proc.library.loadPreset (f, p).wasOk() ? p.name : String ("-");
        }
    }
    repaint();
}

void FootStrip::resized()
{
    auto r = getLocalBounds().toFloat().reduced (14.0f, 8.0f);
    const float d = jmin (58.0f, r.getHeight() - 58.0f);
    expR = r.removeFromRight (78.0f);
    r.removeFromRight (12.0f);
    tapR = r.removeFromLeft (96.0f);
    modeR = r.removeFromLeft (150.0f);
    const float w = r.getWidth() / 4.0f;
    for (int i = 0; i < 4; ++i)
        footR[i] = r.removeFromLeft (w);
    juce::ignoreUnused (d);
    // Flechas de banco como en el POD: ▲ entre A-B y ▼ entre B-C
    const float y = footR[0].getBottom() - 16.0f;
    upR   = Rectangle<float> (footR[0].getRight() - 14.0f, y - 8.0f, 28.0f, 22.0f);
    downR = Rectangle<float> (footR[1].getRight() - 14.0f, y - 8.0f, 28.0f, 22.0f);
}

void FootStrip::drawSwitch (Graphics& g, Rectangle<float> r, bool down)
{
    // Switch metálico redondo
    auto c = r.getCentre();
    const float d = jmin (r.getWidth(), r.getHeight());
    auto outer = Rectangle<float> (d, d).withCentre (c);
    g.setColour (Colour (0xff0b0b0b));
    g.fillEllipse (outer.expanded (3.0f));
    g.setGradientFill (ColourGradient (Colour (0xffe9e6e1), c.x, outer.getY(), Colour (0xff6e6a65), c.x, outer.getBottom(), false));
    g.fillEllipse (down ? outer.reduced (2.0f) : outer);
    g.setColour (Colour (0xff3a3835));
    g.drawEllipse (outer.reduced (d * 0.22f), 1.2f);
    g.setColour (Colour (0xffbdb9b3));
    g.fillEllipse (outer.reduced (d * 0.3f));
}

void FootStrip::paint (Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff1f1f21), 0, 0, Colour (0xff101011), 0, bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (Colour (0xff3a3a3c));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

    const auto gold = Colour (0xffd9b45b);
    const int mode = proc.podMode.load();
    const float swD = 50.0f;

    auto led = [&g] (Rectangle<float> r, Colour col, bool on)
    {
        if (on) { g.setColour (col.withAlpha (0.35f)); g.fillEllipse (r.expanded (4.0f)); }
        g.setColour (on ? col : col.withMultipliedBrightness (0.25f));
        g.fillEllipse (r);
    };

    // TAP
    {
        auto r = tapR;
        g.setColour (gold);
        g.setFont (FontOptions (15.0f, Font::bold));
        g.drawText ("TAP", r.removeFromTop (20.0f), Justification::centred);
        const double now = Time::getMillisecondCounterHiRes();
        const double interval = proc.tapIntervalMs > 0 ? proc.tapIntervalMs : (double) proc.engine.params.get (P::delayMs);
        const bool blink = interval > 0 && std::fmod (now, interval) < 70.0;
        led (Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getCentreX(), r.getY() + 4.0f }), Colour (0xffff3b22), blink);
        r.removeFromTop (10.0f);
        drawSwitch (g, Rectangle<float> (swD, swD).withCentre ({ r.getCentreX(), r.getY() + swD / 2 }), pressed == 10);
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (10.0f));
        g.drawText ("TEMPO DELAY", Rectangle<float> (r.getX(), r.getY() + swD + 6.0f, r.getWidth(), 14.0f), Justification::centred);
    }

    // MODE con sus tres luces
    {
        auto r = modeR;
        auto leds = r.removeFromLeft (62.0f);
        const char* names[] = { "PRESET", "PEDAL", "LOOPER" };
        const Colour cols[] = { Colour (0xff4fd34f), Colour (0xffffd23a), Colour (0xffff3b22) };
        for (int i = 0; i < 3; ++i)
        {
            auto row = Rectangle<float> (leds.getX(), leds.getY() + 22.0f + i * 20.0f, leds.getWidth(), 16.0f);
            led (Rectangle<float> (8.0f, 8.0f).withCentre ({ row.getRight() - 6.0f, row.getCentreY() }), cols[i], i == mode);
            g.setColour (i == 2 ? HDXLookAndFeel::textDim.withAlpha (0.5f) : HDXLookAndFeel::textDim);
            g.setFont (FontOptions (10.0f));
            g.drawText (names[i], row.withTrimmedRight (14.0f), Justification::centredRight);
        }
        g.setColour (gold);
        g.setFont (FontOptions (15.0f, Font::bold));
        g.drawText ("MODE", r.removeFromTop (20.0f), Justification::centred);
        r.removeFromTop (10.0f);
        drawSwitch (g, Rectangle<float> (swD, swD).withCentre ({ r.getCentreX(), r.getY() + swD / 2 }), pressed == 11);
    }

    // A-D
    const char* fx[] = { "AMP", "FX1", "FX2", "FX3" };
    const int bank = proc.currentSlot < 0 ? 0 : proc.currentSlot / 4;
    for (int i = 0; i < 4; ++i)
    {
        auto r = footR[i];
        auto top = r.removeFromTop (20.0f);
        g.setColour (gold);
        g.setFont (FontOptions (15.0f, Font::bold));
        g.drawText (fx[i], top.removeFromLeft (top.getWidth() * 0.4f), Justification::centredRight);
        g.setColour (mode == 1 ? HDXLookAndFeel::text : HDXLookAndFeel::textDim);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText ("  " + String::fromUTF8 (P::info (proc.footParam[(size_t) i]).label).toUpperCase(), top, Justification::centredLeft, true);

        const bool on = mode == 0 ? (proc.currentSlot == bank * 4 + i)
                                  : proc.engine.params.on (proc.footParam[(size_t) i]);
        led (Rectangle<float> (9.0f, 9.0f).withCentre ({ r.getCentreX(), r.getY() + 4.0f }), mode == 0 ? Colour (0xff4fd34f) : Colour (0xffff3b22), on);
        r.removeFromTop (10.0f);
        drawSwitch (g, Rectangle<float> (swD, swD).withCentre ({ r.getCentreX(), r.getY() + swD / 2 }), pressed == i);

        auto label = Rectangle<float> (r.getX(), r.getY() + swD + 4.0f, r.getWidth(), 16.0f);
        g.setColour (HDXLookAndFeel::text);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText (String::charToString ((juce_wchar) ('A' + i)), label, Justification::centred);
        // Preset de esa ubicación en el banco actual (se actualiza en timerCallback)
        const auto pname = names[i];
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (10.5f));
        g.drawText (SwitchMap::slotName (bank * 4 + i) + " " + pname, label.translated (0, 15.0f).reduced (6.0f, 0), Justification::centred, true);
    }

    // Flechas de banco
    g.setColour (gold);
    Path up, dn;
    up.addTriangle (upR.getCentreX(), upR.getY() + 4, upR.getRight() - 6, upR.getBottom() - 4, upR.getX() + 6, upR.getBottom() - 4);
    dn.addTriangle (downR.getX() + 6, downR.getY() + 4, downR.getRight() - 6, downR.getY() + 4, downR.getCentreX(), downR.getBottom() - 4);
    g.fillPath (up);
    g.fillPath (dn);

    // Pedal de expresión con luces WAH / VOL
    {
        auto r = expR;
        auto ledsRow = r.removeFromTop (18.0f);
        led (Rectangle<float> (8.0f, 8.0f).withCentre ({ ledsRow.getX() + 8.0f, ledsRow.getCentreY() }), Colour (0xff4fd34f), false);
        led (Rectangle<float> (8.0f, 8.0f).withCentre ({ ledsRow.getCentreX() + 8.0f, ledsRow.getCentreY() }), Colour (0xff4fd34f), true);
        g.setColour (HDXLookAndFeel::textDim);
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText ("WAH", ledsRow.withTrimmedLeft (14.0f), Justification::centredLeft);
        g.drawText ("VOL", ledsRow.withTrimmedLeft (ledsRow.getWidth() / 2 + 14.0f), Justification::centredLeft);
        r.removeFromTop (4.0f);
        g.setGradientFill (ColourGradient (Colour (0xff2a2a2c), r.getX(), 0, Colour (0xff18181a), r.getRight(), 0, false));
        g.fillRoundedRectangle (r, 6.0f);
        const float v = proc.engine.params.get (P::volPedal) / 100.0f;
        auto fill = r.reduced (6.0f);
        fill = fill.removeFromBottom (fill.getHeight() * v);
        g.setColour (gold.withAlpha (0.75f));
        g.fillRoundedRectangle (fill, 3.0f);
        g.setColour (HDXLookAndFeel::text);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (String (roundToInt (v * 100.0f)) + "%", r, Justification::centred);
    }
}

void FootStrip::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    auto hit = [&p] (Rectangle<float> r) { return r.contains (p); };
    pressed = -1;
    if (hit (upR))        { proc.stepBank (+1); return; }
    if (hit (downR))      { proc.stepBank (-1); return; }
    if (hit (expR))       { mouseDrag (e); return; }
    if (hit (tapR))       { pressed = 10; proc.tapTempo(); }
    else if (hit (modeR)) { pressed = 11; proc.toggleMode(); }
    else
        for (int i = 0; i < 4; ++i)
            if (hit (footR[i])) { pressed = i; proc.pressFootswitch (i); }
    repaint();
    Timer::callAfterDelay (150, [safe = SafePointer<FootStrip> (this)] { if (safe != nullptr) { safe->pressed = -1; safe->repaint(); } });
}

void FootStrip::mouseDrag (const MouseEvent& e)
{
    if (! expR.contains (e.mouseDownPosition)) return;
    auto r = expR.withTrimmedTop (22.0f).reduced (6.0f);
    const float v = jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());
    proc.setParam (P::volPedal, v * 100.0f);
}

//==============================================================================
void HDXPanel::refreshZoomLabel()
{
    if (getZoom) zoomButton.setButtonText (String (roundToInt (getZoom() * 100.0f)) + " %");
}

void HDXPanel::showZoomMenu()
{
    if (! onZoom || ! getZoom) return;
    PopupMenu m;
    m.addSectionHeader (juce::String (juce::CharPointer_UTF8 ("Tama\303\261o de la ventana")));
    m.addItem (1, juce::String (juce::CharPointer_UTF8 ("Ajustar a la pantalla")));
    m.addSeparator();
    const int cur = roundToInt (getZoom() * 100.0f);
    for (int pct : { 50, 60, 70, 80, 90, 100, 110, 125, 150 })
        m.addItem (pct, String (pct) + " %", true, pct == cur);
    SafePointer<HDXPanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (zoomButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0 || ! safe->onZoom) return;
        safe->onZoom (r == 1 ? HDXEditor::fitScale() : (float) r / 100.0f);
    });
}

//==============================================================================
HDXEditor::HDXEditor (HDXProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.getZoom = [this] { return scale; };
    panel.onZoom  = [this] (float s) { applyScale (s); };

    setResizable (true, true);
    setResizeLimits (designW / 2, designH / 2, designW * 2, designH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) designW / (double) designH);

    // Primera vez (o si la pantalla es mas chica que la ultima vez): que entre entera.
    float s = proc.getUiScale();
    const float fit = fitScale();
    if (s <= 0.0f || s > fit) s = fit;
    scale = s;
    setSize (roundToInt (designW * s), roundToInt (designH * s));
    ready = true;
}

float HDXEditor::fitScale()
{
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto ua = d->userArea;   // pantalla menos la barra de tareas
        const float s = jmin ((float) (ua.getWidth() - 24) / (float) designW,
                              (float) (ua.getHeight() - 72) / (float) designH);   // 72: barra de titulo + Options
        return jlimit (0.5f, 1.0f, std::floor (s * 100.0f) / 100.0f);
    }
    return 1.0f;
}

void HDXEditor::applyScale (float s)
{
    s = jlimit (0.5f, 2.0f, s);
    setSize (roundToInt (designW * s), roundToInt (designH * s));

    // En la app standalone, que la ventana no quede fuera de la pantalla.
    if (JUCEApplicationBase::isStandaloneApp())
    {
        SafePointer<HDXEditor> safe (this);
        MessageManager::callAsync ([safe]
        {
            if (safe == nullptr) return;
            if (auto* w = safe->getTopLevelComponent())
                if (auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds()))
                    if (! d->userArea.contains (w->getScreenBounds()))
                        w->setBounds (w->getBounds().constrainedWithin (d->userArea));
        });
    }
}

void HDXEditor::resized()
{
    scale = (float) getWidth() / (float) designW;
    panel.setBounds (0, 0, designW, designH);
    panel.setTransform (AffineTransform::scale (scale));
    panel.refreshZoomLabel();
    if (ready) proc.setUiScale (scale);
}
