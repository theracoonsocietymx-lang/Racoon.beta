// Control remoto de Racoon por archivos.
//
// Racoon mira la carpeta Música/Racoon/Control unas cuatro veces por segundo. Cada archivo "orden-<id>.json" es una
// orden; Racoon la cumple, borra el archivo y deja "respuesta-<id>.json" con lo que pasó. No abre ningún puerto de
// red: solo puede mandar quien ya puede escribir en esa carpeta de esta computadora.
//
// Órdenes ("orden": ...):
//   estado            lo que hay: género, tempo, si suena, y cada pista con su papel, sus clips y su secuencia
//   generos           los géneros del catálogo de secuencias
//   secuencias        {pista, genero?}            las secuencias con nombre para el papel de esa pista
//   nuevo_bloque      {genero, forzar?}           un bloque nuevo de ese género (como elegirlo en la pantalla inicial)
//   poner_secuencia   {pista, nombre|indice, genero?}   escribe esa secuencia en los clips de la pista
//   notas             {pista, notas:[{inicio, duracion, nota, vel}], repetir_cada?}   escribe esas notas tal cual
//   tempo             {bpm}
//   play / stop
// "pista" es su número (desde 1) o parte de su nombre. Los tiempos van en tiempos de negra desde el inicio del clip.
#include "MainComponent.h"
#include "GenrePicker.h"
#include "Aleatorio.h"
#include "engine/Genres.h"
#include "engine/Updater.h"
#include <optional>

namespace racoon::ui
{
using namespace juce;

namespace
{
var fail (const String& why)
{
    auto* o = new DynamicObject();
    o->setProperty ("ok", false);
    o->setProperty ("error", why);
    return var (o);
}

DynamicObject* good()
{
    auto* o = new DynamicObject();
    o->setProperty ("ok", true);
    return o;
}

te::AudioTrack* findTrack (te::Edit& edit, const var& which)
{
    auto tracks = te::getAudioTracks (edit);
    if (which.isInt() || which.isInt64() || which.isDouble())
    {
        const int i = (int) which - 1;
        return isPositiveAndBelow (i, tracks.size()) ? tracks[i] : nullptr;
    }
    const auto text = which.toString().trim();
    if (text.isEmpty()) return nullptr;
    // the name first: a channel called "808" is asked for by its name, not as channel number 808
    for (auto* t : tracks) if (t->getName().equalsIgnoreCase (text)) return t;
    if (text.containsOnly ("0123456789"))
    {
        const int i = text.getIntValue() - 1;
        return isPositiveAndBelow (i, tracks.size()) ? tracks[i] : nullptr;
    }
    for (auto* t : tracks) if (t->getName().containsIgnoreCase (text)) return t;
    return nullptr;
}

Array<te::MidiClip*> midiClips (te::AudioTrack& t)
{
    Array<te::MidiClip*> out;
    for (auto* c : t.getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c)) out.add (mc);
    return out;
}

const secuencias::Libro* bookFor (const String& id)
{
    if (auto* b = secuencias::libro (id.toRawUTF8())) return b;
    for (auto& b : secuencias::todos())
        if (String::fromUTF8 (b.nombre).equalsIgnoreCase (id)) return &b;
    return nullptr;
}
}

File MainComponent::controlFolderOverride;

File MainComponent::controlFolder()
{
    if (controlFolderOverride != File()) return controlFolderOverride;
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Racoon").getChildFile ("Control");
}

void MainComponent::controlTick()
{
    const auto now = Time::getMillisecondCounter();
    if (now < controlNext && controlNext - now < 10000) return;
    controlNext = now + 250;
    // never in the middle of something: an order being done (a block shows a progress window that keeps the timers
    // going), a block on its way, a render or an export, a dialog on screen, or the mouse held down on a note
    if (controlRunning || blockPending || session.isBusy()
        || ModalComponentManager::getInstance()->getNumModalComponents() > 0
        || Component::isMouseButtonDownAnywhere()) return;
    const auto dir = controlFolder();
    if (! dir.isDirectory()) return;          // nobody asked for remote control on this computer: nothing to do
    auto orders = dir.findChildFiles (File::findFiles, false, "orden-*.json");
    if (orders.isEmpty()) return;
    // one order per look, the oldest first: a block takes seconds and the next order waits for it
    File file = orders.getFirst();
    for (auto& f : orders)
        if (f.getLastModificationTime() < file.getLastModificationTime()) file = f;
    const auto id = file.getFileNameWithoutExtension().fromFirstOccurrenceOf ("orden-", false, false);
    if (file.getSize() > 1024 * 1024) { file.deleteFile(); return; }
    const auto text = file.loadFileAsString();
    var order;
    const bool parsed = JSON::parse (text, order).wasOk() && order.isObject();
    // a file that does not read as an order yet may still be on its way: it gets two seconds before it is refused
    if (! parsed && Time::getCurrentTime() - file.getLastModificationTime() < RelativeTime::seconds (2.0)) return;
    if (! file.deleteFile()) return;          // an order that cannot be taken away would be done again and again
    var answer;
    {
        const ScopedValueSetter<bool> guard (controlRunning, true);
        answer = parsed ? controlRun (order) : fail (String::fromUTF8 ("la orden no es un objeto JSON"));
    }
    // written under another name first and renamed, so whoever waits never reads half an answer
    auto tmp = dir.getChildFile ("escribiendo-" + id + ".tmp");
    if (tmp.replaceWithText (JSON::toString (answer, false)))
        tmp.moveFileTo (dir.getChildFile ("respuesta-" + id + ".json"));
    // answers nobody picked up in ten minutes go away
    for (auto& old : dir.findChildFiles (File::findFiles, false, "respuesta-*.json"))
        if (Time::getCurrentTime() - old.getLastModificationTime() > RelativeTime::minutes (10)) old.deleteFile();
}

var MainComponent::controlRun (const var& orden)
{
    const auto what = orden["orden"].toString().trim().toLowerCase();
    auto& edit = session.getEdit();
    const auto songGenre = edit.state.getProperty ("racoonGenre").toString();

    // the role of a track is the one ALEATORIA would use for its first clip
    auto roleOf = [this] (te::AudioTrack& t) -> std::optional<aleatorio::Rol>
    {
        auto clips = midiClips (t);
        if (clips.isEmpty()) return std::nullopt;
        // the Piano is only moved when it shows another clip, and it goes back to the one it had
        auto* before = pianoRoll.getClip();
        if (before == clips.getFirst()) return pianoRoll.defaultRole();
        pianoRoll.setClip (clips.getFirst());
        const auto r = pianoRoll.defaultRole();
        pianoRoll.setClip (before);
        return r;
    };

    if (what == "estado")
    {
        auto* o = good();
        o->setProperty ("version", racoon::updater::currentVersion());
        o->setProperty ("genero", songGenre);
        o->setProperty ("bpm", session.getBpm());
        o->setProperty ("compas", session.getTimeSigNumerator());
        o->setProperty ("sonando", edit.getTransport().isPlaying());
        o->setProperty ("ocupado", session.isBusy() || blockPending);
        Array<var> tracks;
        int n = 0;
        for (auto* t : te::getAudioTracks (edit))
        {
            auto* to = new DynamicObject();
            to->setProperty ("pista", ++n);
            to->setProperty ("nombre", t->getName());
            auto clips = midiClips (*t);
            to->setProperty ("clips", clips.size());
            if (auto r = roleOf (*t))
            {
                to->setProperty ("papel", aleatorio::nombreRol (*r));
                auto* first = clips.getFirst();
                int notes = 0;
                for (auto* c : clips) notes += c->getSequence().getNumNotes();
                to->setProperty ("notas", notes);
                {
                    const auto pos = first->getPosition();
                    to->setProperty ("tiempos_del_primer_clip", first->getContentBeatAtTime (pos.getEnd()).inBeats() - first->getContentBeatAtTime (pos.getStart()).inBeats());
                }
                if (first->state.hasProperty ("racoonSecIdx"))
                    if (auto* b = bookFor (first->state.getProperty ("racoonSecGen").toString()))
                        if (auto* list = aleatorio::detail::listaDe (*b, *r))
                        {
                            const int i = (int) first->state.getProperty ("racoonSecIdx");
                            if (isPositiveAndBelow (i, (int) list->size()))
                                to->setProperty ("secuencia", String::fromUTF8 (b->nombre) + ": " + String::fromUTF8 ((*list)[(size_t) i].nombre));
                        }
                if (*r == aleatorio::Rol::bateria || *r == aleatorio::Rol::percusion)
                {
                    // which note plays which sound of this kit, for whoever writes drum notes by hand
                    auto* before = pianoRoll.getClip();
                    if (before != first) pianoRoll.setClip (first);
                    const auto d = pianoRoll.drumMap();
                    if (before != first) pianoRoll.setClip (before);
                    auto* k = new DynamicObject();
                    k->setProperty ("bombo", d.kick); k->setProperty ("caja", d.snare); k->setProperty ("palmas", d.clap);
                    k->setProperty ("charles_cerrado", d.closedHat); k->setProperty ("charles_abierto", d.openHat);
                    k->setProperty ("aro", d.rim); k->setProperty ("tom", d.tom); k->setProperty ("shaker", d.shaker);
                    k->setProperty ("crash", d.crash); k->setProperty ("ride", d.ride);
                    to->setProperty ("notas_del_kit", var (k));
                }
            }
            tracks.add (var (to));
        }
        o->setProperty ("pistas", tracks);
        return var (o);
    }

    if (what == "generos")
    {
        auto* o = good();
        Array<var> list;
        for (auto& b : secuencias::todos())
        {
            auto* g = new DynamicObject();
            g->setProperty ("id", String::fromUTF8 (b.genero));
            g->setProperty ("nombre", String::fromUTF8 (b.nombre));
            list.add (var (g));
        }
        o->setProperty ("generos", list);
        return var (o);
    }

    if (what == "play" || what == "stop")
    {
        const bool playing = edit.getTransport().isPlaying();
        if (what == "play" && ! playing) session.togglePlay();
        if (what == "stop" && playing) session.stop();
        auto* o = good();
        o->setProperty ("sonando", edit.getTransport().isPlaying());
        return var (o);
    }

    if (what == "tempo")
    {
        const double bpm = (double) orden["bpm"];
        if (bpm < 40.0 || bpm > 240.0) return fail (String::fromUTF8 ("el tempo va de 40 a 240 BPM"));
        session.setBpm (bpm);
        auto* o = good();
        o->setProperty ("bpm", session.getBpm());
        return var (o);
    }

    if (what == "nuevo_bloque")
    {
        const auto id = orden["genero"].toString().trim();
        const auto* g = findGenre (id.toLowerCase());
        if (g == nullptr) return fail (String::fromUTF8 ("no conozco el género ") + id);
        if (blockPending || session.isBusy()) return fail (String::fromUTF8 ("Racoon está ocupado, intenta en unos segundos"));
        // a saved song with changes on top is not thrown away from outside unless the order says so
        if (! session.isUntitled() && session.hasUnsavedChanges() && ! (bool) orden["forzar"])
            return fail (String::fromUTF8 ("hay una rola guardada con cambios sin guardar; guarda primero o manda forzar: true"));
        genrePicker.reset();
        session.newProject (true, false, g);
        for (auto* t : te::getAudioTracks (session.getEdit()))
        {
            auto clips = midiClips (*t);
            if (! clips.isEmpty()) { pianoRoll.setClip (clips.getFirst()); showBottom (Bottom::editor); break; }
        }
        arrangement.zoomToFit();
        vs.showHint (String::fromUTF8 ("Control remoto: bloque de ") + String::fromUTF8 (g->name));
        auto o = controlRun (JSON::parse ("{\"orden\":\"estado\"}"));
        return o;
    }

    if (what == "secuencias" || what == "poner_secuencia" || what == "notas")
    {
        auto* t = findTrack (edit, orden["pista"]);
        if (t == nullptr) return fail (String::fromUTF8 ("no encuentro esa pista"));
        auto clips = midiClips (*t);
        if (clips.isEmpty()) return fail (String::fromUTF8 ("esa pista no tiene clips de notas"));
        const auto role = roleOf (*t);
        if (! role) return fail (String::fromUTF8 ("esa pista no tiene papel"));

        if (what == "notas")
        {
            const auto* list = orden["notas"].getArray();
            if (list == nullptr || list->isEmpty()) return fail (String::fromUTF8 ("faltan las notas"));
            if (list->size() > 4000) return fail (String::fromUTF8 ("son demasiadas notas (máximo 4000)"));
            const double every = (double) orden["repetir_cada"];
            if (every > 0.0 && every < 0.25) return fail (String::fromUTF8 ("repetir_cada va de 0.25 en adelante"));
            auto& um = edit.getUndoManager();
            um.beginNewTransaction();
            int written = 0;
            for (auto* c : clips)
            {
                if (PianoRoll::isHeld (*c)) continue;
                auto& seq = c->getSequence();
                // the part of the clip that sounds: where its content starts and how long it is (a clip trimmed on the
                // left starts later than 0), which is where the Piano writes too
                const auto pos = c->getPosition();
                const double r0 = c->getContentBeatAtTime (pos.getStart()).inBeats();
                const double len = c->getContentBeatAtTime (pos.getEnd()).inBeats() - r0;
                if (len <= 0.0) continue;
                const int reps = every > 0.0 ? jlimit (1, 256, (int) std::ceil (len / every)) : 1;
                if ((int64) reps * list->size() > 20000) return fail (String::fromUTF8 ("son demasiadas notas con esa repetición"));
                Array<te::MidiNote*> gone;
                for (auto* n : seq.getNotes())
                    if (n->getStartBeat().inBeats() >= r0 - 1.0e-6 && n->getStartBeat().inBeats() < r0 + len - 1.0e-6) gone.add (n);
                for (auto* n : gone) seq.removeNote (*n, &um);
                for (int r = 0; r < reps; ++r)
                    for (auto& n : *list)
                    {
                        if (! n.isObject() || ! (n["nota"].isInt() || n["nota"].isInt64() || n["nota"].isDouble())) continue;
                        const double start = (double) n["inicio"] + r * every;
                        const double dur = jlimit (0.03, 64.0, n["duracion"].isVoid() ? 0.25 : (double) n["duracion"]);
                        const int pitch = (int) n["nota"];
                        const int vel = n["vel"].isVoid() ? 100 : jlimit (1, 127, (int) n["vel"]);
                        if (start < 0.0 || start >= len || pitch < 0 || pitch > 127) continue;
                        seq.addNote (pitch, te::BeatPosition::fromBeats (r0 + start), te::BeatDuration::fromBeats (jmin (dur, len - start)), vel, 0, &um);
                        ++written;
                    }
                c->state.removeProperty ("racoonSecGen", nullptr);
                c->state.removeProperty ("racoonSecIdx", nullptr);
            }
            vs.sendChangeMessage();
            vs.showHint (String::fromUTF8 ("Control remoto: ") + String (written) + String::fromUTF8 (" notas en ") + t->getName() + String::fromUTF8 (". Cmd+Z las quita."));
            auto* o = good();
            o->setProperty ("pista", t->getName());
            o->setProperty ("notas_escritas", written);
            return var (o);
        }

        const auto genreId = orden["genero"].toString().trim().isNotEmpty() ? orden["genero"].toString().trim() : songGenre;
        const auto* book = bookFor (genreId);
        if (book == nullptr) return fail (String::fromUTF8 ("no hay secuencias para el género ") + genreId);
        const auto* list = aleatorio::detail::listaDe (*book, *role);
        if (list == nullptr || list->empty())
            return fail (String::fromUTF8 ("el papel ") + aleatorio::nombreRol (*role) + String::fromUTF8 (" no tiene secuencias con nombre en ") + String::fromUTF8 (book->nombre));

        if (what == "secuencias")
        {
            auto* o = good();
            o->setProperty ("pista", t->getName());
            o->setProperty ("papel", aleatorio::nombreRol (*role));
            o->setProperty ("genero", String::fromUTF8 (book->genero));
            Array<var> names;
            for (auto& q : *list) names.add (String::fromUTF8 (q.nombre));
            o->setProperty ("secuencias", names);
            return var (o);
        }

        int index = -1;
        if (! orden["indice"].isVoid()) index = (int) orden["indice"] - 1;
        else
        {
            const auto name = orden["nombre"].toString().trim();
            for (int i = 0; i < (int) list->size() && index < 0; ++i)
                if (String::fromUTF8 ((*list)[(size_t) i].nombre).equalsIgnoreCase (name)) index = i;
            for (int i = 0; i < (int) list->size() && index < 0 && name.isNotEmpty(); ++i)
                if (String::fromUTF8 ((*list)[(size_t) i].nombre).containsIgnoreCase (name)) index = i;
        }
        if (! isPositiveAndBelow (index, (int) list->size())) return fail (String::fromUTF8 ("no encuentro esa secuencia; pide \"secuencias\" para ver las que hay"));

        auto* before = pianoRoll.getClip();
        edit.getUndoManager().beginNewTransaction();
        const auto seed = (int64) Time::getHighResolutionTicks();
        int changed = 0, held = 0, notes = 0;
        for (int i = 0; i < clips.size(); ++i)
        {
            if (PianoRoll::isHeld (*clips[i])) { ++held; continue; }
            pianoRoll.setClip (clips[i]);
            pianoRoll.pickGenero = String::fromUTF8 (book->genero);
            pianoRoll.pickSec = index;
            if (pianoRoll.generateRandom (std::nullopt, seed + i * 7919, true, false, false)) { ++changed; notes += clips[i]->getSequence().getNumNotes(); }
        }
        pianoRoll.pickSec = -1; pianoRoll.pickGenero = {};
        pianoRoll.setClip (before);
        if (changed == 0) return fail (String::fromUTF8 ("los clips de esa pista están fijados: quita FIJAR para cambiarlos"));
        vs.showHint (String::fromUTF8 ("Control remoto: ") + String::fromUTF8 ((*list)[(size_t) index].nombre) + String::fromUTF8 (" en ") + t->getName() + String::fromUTF8 (". Cmd+Z lo regresa."));
        auto* o = good();
        o->setProperty ("pista", t->getName());
        o->setProperty ("secuencia", String::fromUTF8 (book->nombre) + ": " + String::fromUTF8 ((*list)[(size_t) index].nombre));
        o->setProperty ("clips_cambiados", changed);
        o->setProperty ("clips_fijados", held);
        o->setProperty ("notas", notes);
        return var (o);
    }

    return fail (String::fromUTF8 ("no conozco la orden \"") + what + String::fromUTF8 ("\". Hay: estado, generos, secuencias, nuevo_bloque, poner_secuencia, notas, tempo, play, stop"));
}
}
