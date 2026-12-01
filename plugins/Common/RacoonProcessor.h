#pragma once
#include <JuceHeader.h>
#include "Utf8.h"
#include "PreviewSound.h"
#include "LibrarySampler.h"
#include "LibraryInstrument.h"
#include "../Shared/Automation.h"
#include "../Shared/Maqueta.h"
#include "../Shared/RacoonDsp.h"
#include <bitset>

namespace racoon
{
enum class PluginKind { effect, instrument, midiEffect };

struct PluginInfo
{
    juce::String animal;            // "Chinchilla"
    juce::String function;          // "Reverb" (Spanish, shown under the name)
    juce::Colour colour;            // animal colour (window surface)
    PluginKind kind = PluginKind::effect;
    int stateVersion = 1;
    double tailSeconds = 0.0;       // reported to the host (reverbs, delays)
    bool tailOnBypass = false;      // when bypassed, keep the tail ringing instead of cutting it
    bool canSleep = true;           // stop processing while the input stays silent past the tail
};

// A factory preset stores real (not normalised) parameter values; anything not listed goes back to its default.
struct FactoryPreset
{
    juce::String name, category;
    std::vector<std::pair<juce::String, float>> values;
};

// one note of the built-in sequencer (positions and lengths in beats)
struct SeqNote
{
    double start = 0.0, length = 1.0;
    int pitch = 60, velocity = 100, channel = 1;
    bool operator== (const SeqNote& o) const { return start == o.start && length == o.length && pitch == o.pitch && velocity == o.velocity && channel == o.channel; }
};

// Shared base for every plugin of the family:
// parameters (APVTS), bypass with a smooth crossfade and latency-aligned dry path, tail on bypass,
// sleeping on silence, NaN / denormal guard, factory and user presets, A/B compare and versioned state.
class RacoonProcessor : public juce::AudioProcessor
{
public:
    RacoonProcessor (const BusesProperties&, PluginInfo, juce::AudioProcessorValueTreeState::ParameterLayout);
    ~RacoonProcessor() override = default;

    const PluginInfo info;
    juce::AudioProcessorValueTreeState apvts;

    // ---------------------------------------------------------------- for subclasses
    virtual void prepareDsp (double sampleRate, int maxBlock) = 0;
    virtual void processDsp (juce::AudioBuffer<float>&, juce::MidiBuffer&) = 0;
    virtual void resetDsp() {}
    virtual std::vector<FactoryPreset> factoryPresets() const { return {}; }
    virtual void saveExtraState (juce::ValueTree&) const {}
    virtual void loadExtraState (const juce::ValueTree&) {}
    virtual void migrateState (juce::ValueTree& /*params*/, int /*fromVersion*/) {}
    virtual void bypassStateChanged (bool /*bypassed*/, juce::MidiBuffer&) {}   // audio thread (e.g. send note-offs)
    virtual void bypassedMidi (juce::MidiBuffer&) {}                             // MIDI effects: what passes while bypassed

    // fast parameter access (audio thread safe)
    // the const char* versions never allocate (audio thread); the String versions are for the message thread
    std::atomic<float>* param (const char* id) const;
    std::atomic<float>* param (const juce::String& id) const { return param (id.toRawUTF8()); }
    float value (const char* id) const { return param (id)->load (std::memory_order_relaxed); }
    float value (const juce::String& id) const { return param (id)->load (std::memory_order_relaxed); }
    void setRealValue (const juce::String& id, float realValue);   // message thread, notifies the host

    // transport, refreshed every block
    double bpm() const noexcept          { return hostBpm.load (std::memory_order_relaxed); }
    double ppq() const noexcept          { return hostPpq.load (std::memory_order_relaxed); }
    bool isPlaying() const noexcept      { return hostPlaying.load (std::memory_order_relaxed); }
    double sampleRate() const noexcept   { return sr; }
    static double syncSeconds (int divisionIndex, double bpm);     // index into divisionNames()
    static const juce::StringArray& divisionNames();               // 1/1 .. 1/128 with dotted and triplet

    // meters for the editor (linear peak)
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

    // ---------------------------------------------------------------- the same in every plugin
    // undo / redo for knobs and the sequencer, the on-screen keyboard, and a sequencer with its own Play, so every
    // plugin makes sound on its own (with its example loaded) without a DAW
    juce::UndoManager undoManager { 30000, 60 };
    juce::MidiKeyboardState keyboardState;
    // lanes that move any parameter over a loop (right click on a control > Ver automatización)
    Automation automation { *this, &undoManager, 4 };

    // the sequence and the automation as a .mid file (notes + CC), for Racoon or any DAW
    bool exportMidi (const juce::File&) const;
    juce::File exportMidiForDrag() const;                    // a file in the temp folder, for drag and drop
    juce::String exportFileName() const;
    juce::MidiFile buildMidi (bool asPlayed) const;        // asPlayed: what Mole / Chipmunk really play
    // "A la maqueta": the sequence for the song (Racoon puts it on this plugin's channel)
    juce::MidiFile maquetaMidi() const;
    virtual juce::String maquetaKind() const { return "notes"; }   // Mole: "generator"
    virtual bool canPassToMaqueta() const { return true; }
    virtual void handedToSong() {}      // after "A la maqueta": Mole stops generating and plays the song's clip        // Hedgehog lives on the Master: no clip there
    void updateTrackProperties (const TrackProperties&) override;  // Racoon tells each plugin its channel name
    // double click on a clip in Racoon: the clip's notes come into the sequencer (up to 16 bars) and "A la maqueta"
    // sends them back to that clip. Mole overrides it (its lanes are its sequencer).
    virtual void loadFromSong (const maqueta::EditRequest&);
    maqueta::Binding songClip;
    juce::String trackName() const;
    // the notes of the export, for a loop of "beats" (the default: the sequence, repeated); Mole and Chipmunk
    // give what they really play. Returns the length of one pattern, in beats.
    virtual double exportNotes (juce::MidiMessageSequence&, double beats, double ticksPerBeat) const;
    // for MIDI generators: runs a fresh copy of the plugin with this state and keeps the notes it sends out
    void captureMidiOutput (RacoonProcessor& fresh, juce::MidiMessageSequence&, double beats, double ticksPerBeat,
                            std::function<void (RacoonProcessor&)> afterState = {}) const;

    std::vector<SeqNote> getPattern() const;                 // message thread
    void setPattern (std::vector<SeqNote>, bool undoable = true);
    int patternBars() const { return seqBars.load(); }
    void setPatternBars (int bars);                          // 1, 2, 4, 8 or 16
    double patternBpm() const { return seqBpm.load(); }
    void setPatternBpm (double);
    void setSeqPlaying (bool);
    bool isSeqPlaying() const { return seqPlay.load(); }
    double seqPositionBeats() const { return seqUiBeat.load(); }   // -1 when stopped
    bool hostDrivesTempo() const { return hostRunning.load(); }
    void restoreDemoPattern();

    // what each plugin brings: its example (notes, tempo, bars) and its first steps
    virtual std::vector<SeqNote> demoPattern() const;
    virtual double demoBpm() const { return 120.0; }
    virtual int demoBars() const { return 2; }
    virtual bool dockShowsRoll() const { return true; }      // Mole has its own drum grid on screen
    // how much taller than usual the piano roll at the bottom was pulled (pixels); kept while the plugin lives
    int dockExtra = 0;
    // effects: what plays into them when you press Play or touch the keyboard
    virtual bool hasDemoSource() const { return info.kind == PluginKind::effect; }
    virtual PreviewSound::Kind demoSourceKind() const { return PreviewSound::Kind::mix; }
    // the demo source plays the dock's notes too; Jerboa's notes switch patterns, so its demo keeps only the beat
    virtual bool demoPlaysNotes() const { return true; }
    // the role the dock's Aleatoria writes for (empty = the one the animal's name gives); Otter changes it with its exciter
    virtual juce::String aleatoriaRol() const { return {}; }
    std::atomic<bool> demoSourceOn { true };                // the editor can switch it off to hear your own input only
    // MIDI generators (Chipmunk, Mole) play the notes they write with their own sound
    virtual bool playsOwnMidi() const { return false; }
    virtual PreviewSound::Kind ownMidiKind() const { return PreviewSound::Kind::synth; }
    virtual bool ownSoundOn() const { return true; }

    // ---------------------------------------------------------------- presets
    juce::StringArray userPresetNames() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    juce::File presetFolder() const;
    void applyFactoryPreset (int index);
    juce::String currentPresetName;
    std::function<void()> onPresetLoaded;   // editor refresh

    // A/B compare: two complete parameter snapshots
    void selectAB (int slot);               // stores the current sound in the active slot and recalls the other
    void copyAToB();
    int activeAB = 0;

    // ---------------------------------------------------------------- AudioProcessor
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
   #ifdef JucePlugin_Name
    const juce::String getName() const override { return JucePlugin_Name; }   // "Racoon Ferret Guitar"
   #else
    const juce::String getName() const override { return "Racoon " + info.animal; }
   #endif
    bool acceptsMidi() const override;
    bool producesMidi() const override  { return info.kind == PluginKind::midiEffect; }
    bool isMidiEffect() const override  { return info.kind == PluginKind::midiEffect; }
    double getTailLengthSeconds() const override { return info.tailSeconds; }
    int getNumPrograms() override;
    int getCurrentProgram() override    { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    const LibraryInstrument& instrument() const { return ownInstrument; }    // the recorded instrument it plays, if any
protected:
    PreviewSound demoVoice, ownVoice;
    LibrarySampler ownKit;                  // un kit de Muestras Racoon en lugar de la batería sintetizada (Mole)
    LibraryInstrument ownInstrument;        // un instrumento de Muestras Racoon en lugar del sonido sintetizado (Chipmunk, Ferret)
    juce::AudioParameterBool* bypassParam = nullptr;
    bool wantsMidiAsEffect = false;     // effects that follow MIDI notes (Mole's key tracking)
    double sr = 44100.0;
    int maxBlockSize = 512;

private:
    juce::CriticalSection trackLock;
    juce::String hostTrackName;
    // written by the audio thread every block; the editor reads them too, so they are atomic
    std::atomic<double> hostBpm { 120.0 }, hostPpq { 0.0 };
    std::atomic<bool> hostPlaying { false };

    // the sequencer
    mutable juce::SpinLock seqLock;          // guards "pattern" (the editor's copy); the audio thread never takes it
    std::vector<SeqNote> pattern;
    juce::SpinLock handoffLock;              // guards the swap below, held for an instant by either side
    std::vector<SeqNote> pendingPattern;     // the newest pattern, waiting for the audio thread
    bool pendingReady = false;
    std::vector<SeqNote> audioPattern;       // what the audio thread plays; only it touches this
    void publishPattern (std::vector<SeqNote> copy);
    bool patternReady = false;
    std::atomic<int> seqBars { 2 };
    std::atomic<double> seqBpm { 120.0 }, seqUiBeat { -1.0 };
    std::atomic<bool> seqPlay { false }, hostRunning { false };
    double seqBeat = 0.0;
    bool seqWas = false;
    std::bitset<128> seqSounding[16];
    juce::MidiBuffer extraMidi, noMidi;
    void ensurePattern();
    void runSequencer (juce::MidiBuffer& out, int numSamples);
    void runDsp (juce::AudioBuffer<float>&, juce::MidiBuffer&);
    friend class PatternAction;
    int currentProgram = 0;

    juce::AudioBuffer<float> dry, dryDelay;
    int dryDelayPos = 0;
    float bypassGain = 0.0f;           // 0 processed, 1 bypassed
    bool sleeping = false, wasFullyBypassed = false, bypassChangedFlag = false;
    juce::int64 silentSamples = 0;
    juce::MemoryBlock abSlots[2];

    juce::ValueTree buildState() const;
    void restoreState (const juce::ValueTree&);
    void updateTransport();
    void delayDry (int numSamples, int channels);
    std::vector<std::pair<std::string, std::atomic<float>*>> index;   // sorted by id, built once
};

// on / off parameter that always holds exactly 0 or 1 (AudioParameterBool keeps whatever a host writes, e.g. 0.29,
// and then a saved project comes back different from what the host set)
class ToggleParam : public juce::AudioParameterFloat
{
public:
    ToggleParam (const juce::String& id, const juce::String& name, bool def)
        : juce::AudioParameterFloat (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 1.0f), def ? 1.0f : 0.0f,
                                     juce::AudioParameterFloatAttributes()
                                         .withStringFromValueFunction ([] (float v, int) { return v >= 0.5f ? juce::String::fromUTF8 ("Sí") : juce::String ("No"); })
                                         .withValueFromStringFunction ([] (const juce::String& t)
                                         {
                                             const auto x = t.trim().toLowerCase();
                                             return (x.startsWith ("s") || x == "1" || x == "on" || x.startsWith ("y")) ? 1.0f : 0.0f;
                                         })) {}
    bool isBoolean() const override { return true; }
};

// helpers to build parameter layouts with readable Spanish units
namespace P
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    juce::NormalisableRange<float> range (float lo, float hi, float centre = 0.0f, float step = 0.0f);
    void flt (Layout&, const juce::String& id, const juce::String& name, juce::NormalisableRange<float>, float def,
              const juce::String& unit = {}, int decimals = 1);
    void hz (Layout&, const juce::String& id, const juce::String& name, float lo, float hi, float def);
    void ms (Layout&, const juce::String& id, const juce::String& name, float lo, float hi, float def, float centre = 0.0f);
    void db (Layout&, const juce::String& id, const juce::String& name, float lo, float hi, float def);
    void pct (Layout&, const juce::String& id, const juce::String& name, float lo, float hi, float def);
    void choice (Layout&, const juce::String& id, const juce::String& name, const juce::StringArray&, int def);
    void toggle (Layout&, const juce::String& id, const juce::String& name, bool def);
    void integer (Layout&, const juce::String& id, const juce::String& name, int lo, int hi, int def);
    // the same four knobs on every instrument: Ataque, Caída, Sostenido, Relajación (ids adsr_a, adsr_d, adsr_s, adsr_r)
    // times in ms, sustain in %
    void adsr (Layout&, float attackMs, float decayMs, float sustainPct, float releaseMs);
}

// small DSP helpers shared by several plugins
namespace dsp
{
    // the amplitude envelope every instrument shares: a straight attack, then an exponential fall to the sustain level
    // and an exponential release (each time is what it takes to get within -60 dB). A new note starts from where the
    // level is (no click when a voice is reused). Runs per voice on the audio thread, never allocates.
    struct Adsr
    {
        enum Stage { idle, attack, decay, sustain, release };
        Stage stage = idle;
        float level = 0.0f, sus = 1.0f, aInc = 1.0f, dCoef = 0.0f, rCoef = 0.0f;
        double sr = 48000.0;
        void prepare (double sampleRate) { sr = sampleRate > 0.0 ? sampleRate : 48000.0; }
        // seconds, seconds, 0..1, seconds
        void set (float a, float d, float s, float r)
        {
            sus = juce::jlimit (0.0f, 1.0f, s);
            aInc = 1.0f / (float) std::max (1.0, (double) a * sr);
            dCoef = (float) std::exp (-6.9077553 / std::max (1.0, (double) d * sr));
            rCoef = (float) std::exp (-6.9077553 / std::max (1.0, (double) r * sr));
        }
        void start() { stage = attack; }
        void noteOff() { if (stage != idle) stage = release; }
        void kill() { stage = idle; level = 0.0f; }
        bool isActive() const { return stage != idle; }
        inline float next()
        {
            switch (stage)
            {
                case attack:  level += aInc; if (level >= 1.0f) { level = 1.0f; stage = decay; } break;
                case decay:   level = sus + (level - sus) * dCoef; if (std::abs (level - sus) < 1.0e-4f) { level = sus; stage = sustain; } break;
                case sustain: level = sus; if (sus <= 0.0f) { level = 0.0f; stage = idle; } break;
                case release: level *= rCoef; if (level < 1.0e-4f) { level = 0.0f; stage = idle; } break;
                case idle:    level = 0.0f; break;
            }
            return level;
        }
    };

    inline float dbToGain (float db) { return db <= -100.0f ? 0.0f : std::pow (10.0f, db * 0.05f); }
    inline float gainToDb (float g)  { return g <= 1.0e-5f ? -100.0f : 20.0f * std::log10 (g); }

    // one-pole smoother for per-sample parameter changes (no zipper noise)
    struct Smooth
    {
        float current = 0.0f, target = 0.0f, coeff = 0.0f;
        void prepare (double sampleRate, double ms = 20.0) { coeff = (float) std::exp (-1.0 / (sampleRate * ms * 0.001)); }
        void reset (float v) { current = target = v; }
        float next() { current = target + (current - target) * coeff; return current; }
    };

    // topology-preserving state variable filter (Zavalishin), stable under fast modulation
    struct SVF
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float lp = 0.0f, bp = 0.0f, hp = 0.0f;
        void reset() { ic1 = ic2 = 0.0f; }
        inline void process (float x, float g, float k)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
        static float gFor (float hz, double sampleRate)
        {
            const float f = juce::jlimit (5.0f, (float) (sampleRate * 0.49), hz);
            return std::tan (juce::MathConstants<float>::pi * f / (float) sampleRate);
        }
    };

    // fractional delay line with cubic (Hermite) interpolation
    struct DelayLine
    {
        std::vector<float> buf;
        int write = 0, mask = 0;
        void prepare (int maxSamples)
        {
            int n = 1; while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.0f); mask = n - 1; write = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        void push (float x) { buf[(size_t) write] = x; write = (write + 1) & mask; }
        float tap (float delaySamples) const
        {
            const float d = juce::jlimit (2.0f, (float) (mask - 3), delaySamples);
            const int di = (int) d; const float f = d - (float) di;
            auto at = [this] (int k) { return buf[(size_t) ((write - k) & mask)]; };
            const float xm1 = at (di - 1 + 0), x0 = at (di), x1 = at (di + 1), x2 = at (di + 2);
            // Hermite between x0 (delay di) and x1 (delay di+1)
            const float c0 = x0, c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2,
                        c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + c0;
        }
        float tapInt (int d) const { return buf[(size_t) ((write - juce::jlimit (1, mask, d)) & mask)]; }
    };

    // simple DC blocker
    struct DCBlock
    {
        float x1 = 0.0f, y1 = 0.0f, r = 0.995f;
        void prepare (double sampleRate) { r = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 10.0 / sampleRate); }
        void reset() { x1 = y1 = 0.0f; }
        float process (float x) { const float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
    };

    // envelope follower (attack / release in ms)
    struct Follower
    {
        float env = 0.0f, a = 0.0f, r = 0.0f;
        void set (double sampleRate, float attackMs, float releaseMs)
        {
            a = (float) std::exp (-1.0 / (sampleRate * juce::jmax (0.01f, attackMs) * 0.001));
            r = (float) std::exp (-1.0 / (sampleRate * juce::jmax (0.1f, releaseMs) * 0.001));
        }
        float process (float x) { const float c = x > env ? a : r; env = x + (env - x) * c; return env; }
    };

    // deterministic random for reproducible patterns (seeded)
    struct Rng
    {
        juce::uint32 s = 1;
        void seed (juce::uint32 v) { s = v == 0 ? 1u : v; }
        juce::uint32 nextInt() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        float next01() { return (float) (nextInt() & 0xffffff) / 16777216.0f; }
        float nextBipolar() { return next01() * 2.0f - 1.0f; }
    };
}
}
