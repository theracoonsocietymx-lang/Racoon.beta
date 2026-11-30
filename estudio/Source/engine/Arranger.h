#pragma once
#include "Session.h"

// Crear la rola completa: a selection (a loop of a few bars on several channels) becomes a whole song.
// Forma::fiesta (the default, Crear la rola completa): the loop is the song, layers are only taken away. Intro 8
// (the chords and the hats, half a bar of the hook in its last bar), verso 16 (the kick and the bass come in),
// subida 8 (the same, the kick and the bass out in its last two bars, the last eighth silent), estribillo 16
// (everything, the loop's own fill closing each 8 bars), puente 8 (no kick, no bass, no drums in its first half)
// and the final 8, one layer out at a time until a single sound is left. Like a party: few people at first, full
// in the chorus, empty at the end. Longer songs repeat verso, subida and estribillo, and after the puente a subida
// and an estribillo again. No rolls, no crashes, no risers: only the loop.
// Forma::dj (Modo DJ) keeps the older shape, the one of "El arte de contar historias" (module 04): intro, build-up, drop, breakdown, second
// build-up, second drop and outro, every section a whole number of 8-bar phrases, every change on the one of a
// phrase. What plays in each part follows the usual practice of house and techno: DJ intros and outros with kick
// and percussion only, the bass enters in the build-up, the breakdown loses the kick, the bass and the lows,
// the build-ups end with a snare roll, a riser, a high-pass sweep and one beat of silence, the drops start with a
// crash and an impact.
namespace racoon::arranger
{
enum class Part { intro, build, drop, breakdown, build2, drop2, outro,
                  verse, lift, chorus, bridge, ending };      // the last five: Forma::fiesta
enum class Forma { fiesta, dj };
struct Section { Part part; juce::String name; int startBar = 0, bars = 0; };

constexpr int phraseBars = 8;
int minBars (Forma = Forma::fiesta);                // fiesta 64 (the video's song), dj 96
int maxBars (Forma = Forma::fiesta);                // fiesta 208, dj 320
// the lengths a fiesta song can have: 64, 88 (a subida and an estribillo after the puente), 128, 168, 208 (one more
// verso, subida and estribillo each time)
std::vector<int> fiestaLengths();
int barsForMinutes (double minutes, double bpm, Forma = Forma::fiesta);    // the nearest length the shape allows
double minutesForBars (int bars, double bpm);
juce::String clock (double seconds);                // "3:06"
std::vector<Section> plan (int totalBars, Forma = Forma::fiesta);
juce::String partName (Part);

// what each channel is in the song
// the kit is split by sound: each kind of percussion has its own moment (a shaker is not a conga, a ride is not a hat)
enum class Role { kick, snare, clap, hats, openHat, ride, rim, shaker, conga, toms, bell, perc, incidental, crash,
                  bass, pad, chords, lead, choir, texture, voice, other };
juce::String roleName (Role);
// the arrangement table: does this role sound in phrase "phrase" (of "phrases") of this part
bool activeIn (Role, Part, int phrase, int phrases);
// Forma::fiesta: does this role sound in bar "bar" (of "bars") of this part. The final is worked out in build()
// (one layer out at a time, in the order of fiestaExitOrder); here it answers true
bool activeInFiesta (Role, Part, int bar, int bars);
// the order in which the layers leave in the final: the melody first, the chords last
const std::vector<Role>& fiestaExitOrder();

struct Options
{
    Forma forma = Forma::fiesta;
    int totalBars = 128;
    // Forma::dj only (fiesta adds nothing)
    bool transitions = true;    // riser, impact and downlifter on their own channel
    bool sweep = true;          // the high-pass on the master: lows out in the breakdown, the sweep in the build-ups
    bool soloBateriaEnBordes = false;   // DJ tools: the intro and the outro with drums and percussion only
};

struct Result
{
    bool ok = false;
    juce::String message;
    std::vector<Section> sections;
    double startBeat = 0.0;
    int loopBars = 0;
    int harmonicBars = 0;       // how often the harmony repeats inside the loop
    juce::StringArray found;    // "Hamster · Batería: bombo, caja, hats"
    te::AudioTrack* fxTrack = nullptr;
    te::Plugin* sweepPlugin = nullptr;
};

// what the song maker will use from these channels (for the dialog, before building)
juce::StringArray describe (Session&, const juce::Array<te::AudioTrack*>&, double startBeat, double endBeat, Forma = Forma::fiesta);

// writes the song on the selected channels from the selection's first bar on, in one undo step
Result build (Session&, const juce::Array<te::AudioTrack*>& tracks, double startBeat, double endBeat, const Options&);

// the channel and the plugin the song maker adds (found again when it runs a second time)
extern const juce::Identifier fxTrackProp, sweepProp;
}
