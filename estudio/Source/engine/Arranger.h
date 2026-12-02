#pragma once
#include "Session.h"

// Crear la rola completa: a selection (a loop of a few bars on several channels) becomes a whole song.
// Forma::rola (the default): a shape for the genre's family and one instrument per job at a time.
//   Club (house, techno, trance, dnb, breaks, afro house, ambient...): the form Racoon always had, intro 8, verso
//   16, subida 8, estribillo 16 (two or more times), puente 8, subida 8, estribillo 16 and final 8. The kick enters
//   with the first verso and only stops in the puente, which lands past the middle (bar 88 of 128). Canción (trap, hip hop, reggaetón, dembow, cumbia, pop, lo-fi...): intro,
//   estribillo, verso, estribillo, verso, estribillo, puente and outro, as beats for a voice are made.
//   In every bar: the drums, one bass, one pad, one rhythmic harmony, one lead and at most one answer that only
//   plays in the lead's gaps (50 hacks, 14 and 44). The second and third channels of a job take turns with the
//   first (another phrase, another timbre: hack 39) instead of piling up. The kick never falls in the middle of a
//   section; the only silence is an eighth before the drops, or the estribillo after the puente (hack 06); loose hits only close the bar before a
//   bigger section; the crash marks the one of the drops and estribillos, every 16 bars.
// Forma::fiesta (the shape of the video): the loop is the song, layers are only taken away. Intro 8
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
enum class Forma { rola, fiesta, dj };
// the genre's family for Forma::rola
enum class Familia { club, cancion };
Familia familiaDe (const juce::String& genreId, double bpm);
Familia familiaDe (Session&);
struct Section { Part part; juce::String name; int startBar = 0, bars = 0; };

constexpr int phraseBars = 8;
int minBars (Forma = Forma::rola, Familia = Familia::club);   // rola club 96, canción 64; fiesta 64; dj 96
int maxBars (Forma = Forma::rola, Familia = Familia::club);   // rola club 184, canción 120; fiesta 208; dj 320
// the lengths a rola can have: club 96, 136, 152, 184; canción 64, 96, 120
std::vector<int> rolaLengths (Familia);
// the lengths a fiesta song can have: 64, 88 (a subida and an estribillo after the puente), 128, 168, 208 (one more
// verso, subida and estribillo each time)
std::vector<int> fiestaLengths();
int barsForMinutes (double minutes, double bpm, Forma = Forma::rola, Familia = Familia::club);    // the nearest length the shape allows
double minutesForBars (int bars, double bpm);
juce::String clock (double seconds);                // "3:06"
std::vector<Section> plan (int totalBars, Forma = Forma::rola, Familia = Familia::club);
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
    Forma forma = Forma::rola;
    Familia familia = Familia::club;    // Forma::rola: build() reads it from the song's genre when the edit has one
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
juce::StringArray describe (Session&, const juce::Array<te::AudioTrack*>&, double startBeat, double endBeat, Forma = Forma::rola);

// Forma::rola: the job of each channel of a selection and its rank among the channels with the same job
// (0 the main one, 1 the next...), in the order the channels have in the song
struct Puesto { te::AudioTrack* track = nullptr; Role role = Role::other; int rank = 0; bool drums = false; };
std::vector<Puesto> puestos (Session&, const juce::Array<te::AudioTrack*>&, double startBeat, double endBeat);

// The 16 bars of a new block, put in order: the kick and the bass play the whole block, and in each phrase of 4
// bars every job has one instrument (phrase 1 the base, 2 the lead comes in, 3 the second channels take their
// turn and the voice sings, 4 the lead comes back with the choir). Notes of an answer that fall on the lead go.
void acomodarBloque (Session&, int bars = 16);

// writes the song on the selected channels from the selection's first bar on, in one undo step
Result build (Session&, const juce::Array<te::AudioTrack*>& tracks, double startBeat, double endBeat, const Options&);

// the channel and the plugin the song maker adds (found again when it runs a second time)
extern const juce::Identifier fxTrackProp, sweepProp;
}
