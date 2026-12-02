#include "SessionPartes.h"

namespace racoon
{
using namespace juce;
using namespace sesion_partes;

// Modo DJ, a whole track built to mix with a song that was measured.

Session::ResultadoDJ Session::buildDjTool (const dj::Analisis& a, int totalBars)
{
    if (busy > 0) return {};
    const ScopedValueSetter<int> making (busy, busy + 1);
    ResultadoDJ r;
    if (! a.ok || a.bpm <= 0.0) { r.texto = a.error; return r; }
    const Genre& base = dj::generoPara (a);
    Genre g = base;
    g.bpm = a.bpm;
    g.key = a.key;
    g.major = a.major;
    if (g.major) g.harmonic = false;
    buildBlockTemplate (g);

    // the whole block is the loop the song is made from: each channel brings all it plays in its 16 bars (the block
    // gives the second channels of a job their own phrase), and the DJ shape decides where each one sounds
    Array<te::AudioTrack*> tracks;
    for (auto* t : te::getAudioTracks (*edit))
    {
        bool any = false;
        for (auto* c : t->getClips()) if (dynamic_cast<te::MidiClip*> (c) != nullptr) { any = true; break; }
        if (any) tracks.add (t);
    }

    arranger::Options o;
    o.forma = arranger::Forma::dj;
    o.totalBars = jlimit (arranger::minBars (arranger::Forma::dj), arranger::maxBars (arranger::Forma::dj), totalBars);
    o.soloBateriaEnBordes = true;
    const auto res = arranger::build (*this, tracks, 0.0, 64.0, o);
    if (! res.ok) { r.texto = res.message; return r; }
    int bars = 0, intro = 0, outro = 0;
    for (auto& sec : res.sections)
    {
        bars = jmax (bars, sec.startBar + sec.bars);
        if (sec.part == arranger::Part::intro) intro = sec.bars;
        if (sec.part == arranger::Part::outro) outro = sec.bars;
    }
    r.intro = intro;
    r.outro = outro;
    r.compases = bars;
    r.genero = String::fromUTF8 (base.name);
    r.ok = true;
    getTransport().looping = false;
    String t;
    t << i18n::tr ("Para mezclar con") << " \"" << a.titulo << "\": " << String::fromUTF8 (base.name) << ", " << String (a.bpm, 2) << " BPM, "
      << a.camelot() << " (" << i18n::tr (keyName (a.key, a.major)) << "), " << String (bars) << " " << i18n::tr ("compases") << ". "
      << i18n::tr (String::fromUTF8 ("Entra con ") + String (intro) + String::fromUTF8 (" compases y sale con ") + String (outro)
                   + String::fromUTF8 (" de bombo y percusión, para mezclarla."));
    r.texto = t;
    edit->state.setProperty ("racoonDj", t, nullptr);
    structureChanged();
    return r;
}
}
