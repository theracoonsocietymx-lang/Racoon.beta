#pragma once
#include "engine/ComputerKeys.h"
#include "GenrePicker.h"
#include "LanguagePicker.h"
#include "HarmonizePanel.h"
#include "TarareoPanel.h"
#include "DjPanel.h"
#include "Arrangement.h"
#include "PianoRoll.h"
#include "Mixer.h"
#include "Browser.h"
#include "Panels.h"
#include "ChannelView.h"

namespace racoon::ui
{
class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::ApplicationCommandTarget,
                      public juce::MenuBarModel,
                      private juce::ChangeListener,
                      private Session::Listener,
                      private juce::Timer
{
public:
    explicit MainComponent (Session&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    enum CommandIDs
    {
        fileNew = 0x2000, fileNewHousito, fileOpen, fileSave, fileSaveAs, fileExport, fileSaveTemplate,
        fileAudioSettings, fileScanPlugins,
        editUndo, editRedo, editDelete, editDuplicate, editSplit, editQuantise, editCopy, editCut, editPaste,
        trackAudio, trackInstrument, trackBadger, trackHamster,
        editReverse, editMuteClips, editLoopSelection, editConsolidate, editOctaveUp, editOctaveDown,
        trackGroup, trackMidiClip, viewDetail,
        playToggle, playRecord, playLoop, playToStart, playMetronome,
        viewBrowser, viewEditor, viewMixer, viewZoomIn, viewZoomOut, viewZoomFit, viewEasy, viewFollow,
        helpShortcuts, helpAbout, editMakeSong, editRandomAll, editHarmonize, viewComputerKeys, editMixMaster, fileNewFromHum, fileDjMode
    };

    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override {}

    juce::ApplicationCommandManager commandManager;

    // file operations (also used by the application on quit / open)
    void openProject (const juce::File&);
    void checkSessionHealth();          // after opening: missing audio, clips longer than their audio, plugins that did not load
    void searchMissingAudio();
    juce::Array<te::MidiClip*> midiClipsInRange();     // the MIDI clips a chosen piece of the arrangement touches          // BUSCAR: finds the missing audio by name in the usual folders, by itself
    void chooseFolderForMissingAudio(); // ELEGIR CARPETA...: the same, in a folder the person points to
    void saveAs (std::function<void (bool)> done = {});
    void maybeSaveThen (std::function<void()> next);   // asks to save unsaved changes first
    void openClipEditor (te::Clip*, bool focusNotes = true);
    void reverseSelection();
    void transposeSelectedClips (int semitones);
    void consolidateSelection();
    void makeSong();
    void randomAll();
    void mixAndMaster();
    void loadClip (te::Clip*);                 // into the Piano tab without switching to it
    void loadClipOf (te::Track&);              // that channel's clip under the playhead, or its first one
    te::Track* editorClipTrack() const;
    void clickPianoTab() { if (editorTab.onClick) editorTab.onClick(); }   // what a click on the Piano tab does (tests)
    juce::String windowTitle() const;
    std::function<void()> onTitleChanged;

    enum class Bottom { none, editor, channel, mixer };
    void showBottom (Bottom);
    Bottom getBottom() const { return bottom; }
    void setEasyMode (bool);

    // ---- control remoto: Racoon reads orders left as files in Música/Racoon/Control and answers there, so another
    // program on this computer (an assistant, a script) can make a block, change a sequence, write notes or press Play.
    // controlRun does one order (what the files carry) and returns its answer; controlTick looks for new files.
    juce::var controlRun (const juce::var& orden);
    void controlTick();
    static juce::File controlFolder();
    static juce::File controlFolderOverride;     // the tests point the orders at a folder of their own

    // for the tests
    ViewState& getViewState()             { return vs; }
    ArrangementView& getArrangement()     { return arrangement; }
    PianoRoll& getPianoRoll()             { return pianoRoll; }
    AudioClipPanel& getAudioPanel()       { return audioPanel; }
    MixerView& getMixer()                 { return mixer; }
    Browser& getBrowser()                 { return browser; }
    ChannelView& getChannelView()         { return channel; }

private:
    Session& session;
    ViewState vs;

    // header
    class Header;
    std::unique_ptr<Header> header;
    ArrangementView arrangement;
    PianoRoll pianoRoll;
    AudioClipPanel audioPanel;
    MixerView mixer;
    ChannelView channel;
    Browser browser;

    juce::TextButton editorTab { "PIANO" }, channelTab { "CANAL" }, mixerTab { "MASTER" }, closeBottom { "OCULTAR" };
    // el teclado de la compu toca el instrumento del canal de abajo: TECLADO lo prende, Oct - / Oct + (o Z / X) mueven
    // la octava; el nombre de la nota de la A queda entre los dos
    ComputerKeys computerKeys;
    // the timer of ComputerKeys plays the notes; this listener only swallows the key presses (and the repeats of a
    // held key) that nothing else used, so the Mac does not answer each one with its "this key does nothing" sound
    struct ComputerKeysSwallow : juce::KeyListener
    {
        MainComponent& owner;
        explicit ComputerKeysSwallow (MainComponent& o) : owner (o) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component*) override;
    } computerKeysSwallow { *this };
    juce::TextButton keysBtn { "TECLADO" }, keysOctDown { "Oct -" }, keysOctUp { "Oct +" };
    juce::Label keysOctave;
    te::Track::Ptr keysTarget[128];
    te::AudioTrack* computerKeysTrack();
    void sendComputerKey (const juce::MidiMessage&);
public:
    ComputerKeys& getComputerKeys() { return computerKeys; }    // tests
    juce::TextButton& getKeysButton() { return keysBtn; }
private:
    // the icon of the instrument of the channel shown below, in the corner of the tabs: a component of its own, square,
    // so it moves with the panel and never leaves a trail or stretches when the panel is resized
    struct InstrumentIcon : public juce::Component, public juce::SettableTooltipClient
    {
        juce::String name;               // product name, "Master", "Audio", "Grupo" or empty
        juce::Colour fill;
        void paint (juce::Graphics&) override;
    } instrumentIcon;
    Bottom bottom = Bottom::editor;
    bool browserVisible = true;
    int bottomHeight = 360;    // an octave of 14 px rows in the Piano, with its toolbar and velocities
public:
    // the height of the panel below the song (what the divider sets); the tests use it too
    void setBottomHeight (int h) { bottomHeight = juce::jlimit (160, juce::jmax (160, getHeight() - 260), h); resized(); repaint(); }
private:
    struct Divider : public juce::Component
    {
        std::function<void (int)> onDrag;
        int start = 0;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { start = getY(); }
        void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag (start + e.getDistanceFromDragStartY()); }
    } divider;

    // first steps banner
    struct Welcome : public juce::Component
    {
        std::function<void()> onClose;
        juce::TextButton close { "ENTENDIDO" };
        Welcome() { addAndMakeVisible (close); close.onClick = [this] { if (onClose) onClose(); }; }
        void paint (juce::Graphics&) override;
        void resized() override { close.setBounds (getLocalBounds().removeFromRight (120).reduced (10, 12)); }
    } welcome;

    // status bar
    juce::String hint, transientHint;
public:
    // Aleatoria que aprende tu gusto: on the status bar after the sounds of a song were chosen
    juce::TextButton likeBtn, dislikeBtn;
    // a newer Racoon on GitHub: the button at the bottom downloads it and Racoon updates itself when it closes
    juce::TextButton updateBtn;
    juce::String updateVersion, updateUrl, updateName;
    juce::int64 updateSize = 0;
    void offerUpdate();
    void startUpdate();
private:
    void updateTasteButtons();
    juce::uint32 transientUntil = 0;
    juce::TooltipWindow tooltipWindow { nullptr, 900 };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
public:
    void addInstrument (const CatalogItem&);   // new instrument track with a clip ready to write (menus, browser, tests)
private:
    void editReplaced();
    void editAboutToBeReplaced() override;
    void deleteSelection();
    void duplicateSelection();
    void copySelection (bool cut);
public:
    // "¿Qué vamos a producir?": the genres; picking one builds its block
    void showGenrePicker (bool atStart = false);
    GenrePicker* getGenrePicker() const { return genrePicker.get(); }
    // "¿En qué idioma...? / Which language...?": asked once, before the genres
    LanguagePicker* getLanguagePicker() const { return languagePicker.get(); }
    void setLanguage (bool english);
    // ARMONIZAR: the Camelot wheel; a click moves the song to that key, Armonizar keeps it, Cancelar puts it back
    void showHarmonize();
    HarmonizePanel* getHarmonizePanel() const { return harmonizePanel.get(); }
    // TARAREO A ROLA: a new block from a hummed melody and a beatbox
    void showTarareo (const juce::String& genreId = {});
    TarareoPanel* getTarareoPanel() const { return tarareoPanel.get(); }
    // MODO DJ: songs measured, a set ordered by the Camelot wheel, and a track to mix with one of them
    void showDj();
    DjPanel* getDjPanel() const { return djPanel.get(); }              // saves it for Racoon and the plugins and repaints everything
private:
    std::unique_ptr<GenrePicker> genrePicker;
    juce::uint32 controlNext = 0;                // when to look for remote orders again
    bool controlRunning = false;                 // an order is being done right now
    bool blockPending = false;                   // a genre was picked and its block is on its way
    std::unique_ptr<LanguagePicker> languagePicker;
    std::unique_ptr<HarmonizePanel> harmonizePanel;
    std::unique_ptr<TarareoPanel> tarareoPanel;
    std::unique_ptr<DjPanel> djPanel;
    void closeHarmonize();
    void pasteClipboard();
    void splitSelection();
    // the bottom panel takes the colour of the channel it shows (Master keeps the window's colour)
    juce::Rectangle<int> bottomArea;
    juce::Colour bottomTint;
    juce::Colour currentBottomTint();
    te::Track* currentBottomTrack();
    void refreshInstrumentIcon();
public:
    juce::Rectangle<int> instrumentIconBounds() const { return instrumentIcon.getBounds(); }
    juce::String instrumentIconName() const { return instrumentIcon.name; }
private:
    juce::Rectangle<int> statusBounds() const { return getLocalBounds().removeFromBottom (26); }
};
}
