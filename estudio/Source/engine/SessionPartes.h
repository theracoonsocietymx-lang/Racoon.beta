#pragma once
// Internal to Session: what its translation units share (Session.cpp, SessionVariedad.cpp, SessionMezcla.cpp,
// SessionCertificado.cpp, SessionTarareo.cpp and SessionDj.cpp). Nothing outside Session includes this.
#include "Session.h"
#include "AudioTools.h"
#include <set>
#include "CrashLog.h"
#include <map>
#include "Muestras.h"
#include "Behaviour.h"
#include "fx/NativeFx.h"
#include "Devices.h"
#include "SoundLibrary.h"
#include "I18n.h"
#include "Genres.h"
#include "Tarareo.h"
#include "DJ.h"
#include "Gusto.h"
#include "Arranger.h"
#include "ui/Recetario.h"
#include "ui/Aleatorio.h"

namespace racoon
{
namespace variedad
{
enum class Grupo { house, afro, disco, techno, breaks, trap, latino, hiphop, chill };
Grupo grupoDe (const juce::String& genreId, double bpm);     // defined in SessionVariedad.cpp
}

// small helpers over a hosted plugin, used by several parts
namespace sesion_partes
{
inline juce::AudioPluginInstance* instanceOf (te::Plugin* p)
{
    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p)) return ext->getAudioPluginInstance();
    return nullptr;
}

inline bool setChoiceByText (juce::AudioProcessorParameter* prm, const juce::String& label)
{
    const int n = juce::jmax (2, prm->getNumSteps());
    for (int i = 0; i < n; ++i)
    {
        const float v = (float) i / (float) (n - 1);
        if (prm->getText (v, 64) == label) { prm->setValueNotifyingHost (v); return true; }
    }
    return false;
}

inline juce::AudioProcessorParameter* paramNamed (juce::AudioPluginInstance& pi, const juce::String& name)
{
    for (auto* prm : pi.getParameters()) if (prm->getName (64) == name) return prm;
    return nullptr;
}

inline bool setParamText (juce::AudioPluginInstance& pi, const juce::String& name, const juce::String& text)
{
    if (auto* prm = paramNamed (pi, name)) return setChoiceByText (prm, text);
    return false;
}

inline RacoonProcessor* nativeOf (te::Plugin* p)
{
    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p)) return dynamic_cast<RacoonProcessor*> (ext->getAudioPluginInstance());
    return nullptr;
}
}
}
