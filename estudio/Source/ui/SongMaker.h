#pragma once
#include "engine/Arranger.h"
#include "Widgets.h"

namespace racoon::ui
{
// "Crear la rola completa": how long the song lasts, the sections it will have (drawn to scale, with the minute
// where each one starts) and what the selection holds. The loop is only copied and stripped: nothing is added.
class SongMakerPanel : public juce::Component
{
public:
    SongMakerPanel (Session&, juce::Array<te::AudioTrack*> tracks, double startBeat, double endBeat);
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose;
    std::function<void (const arranger::Result&)> onDone;

    // opens the window. Returns false (and says why in "why") when the selection cannot make a song
    static bool show (Session&, juce::Array<te::AudioTrack*> tracks, double startBeat, double endBeat,
                      std::function<void (const arranger::Result&)> done, juce::String& why);

    int totalBars() const;
    void setMinutes (double);
    arranger::Result create();          // builds the song
    void accept();                      // the button: builds, reports, closes

private:
    Session& session;
    juce::Array<te::AudioTrack*> tracks;
    double start, end;
    arranger::Familia familia = arranger::Familia::club;   // the genre's family: the shape of the song
    juce::StringArray found;
    juce::Slider minutes;
    juce::TextButton createButton { "CREAR LA ROLA" }, cancelButton { "CANCELAR" };
    juce::Rectangle<int> planArea, foundArea, howArea;
};
}
