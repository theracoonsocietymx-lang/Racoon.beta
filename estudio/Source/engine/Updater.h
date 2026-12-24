#pragma once
#include <juce_core/juce_core.h>
#include <functional>

// Racoon se actualiza solo: al abrir pregunta a GitHub cuál es la última versión publicada (Releases, la marcada
// como "latest"); si es más nueva que esta, avisa. Con un clic baja el .dmg (Mac) o el instalador (Windows) y deja
// listo un guion que espera a que Racoon se cierre, pone la versión nueva en el lugar de esta y la vuelve a abrir.
// Los plugins, las muestras y los efectos viajan dentro de la app y ella misma los instala al arrancar.
namespace racoon::updater
{
struct Release
{
    juce::String version;     // "1.2.0"
    juce::String assetUrl;    // the .dmg or the .exe of this computer
    juce::String assetName;
    juce::int64 size = 0;
};

juce::String currentVersion();
// "1.10.0" > "1.9.3"
bool isNewer (const juce::String& candidate, const juce::String& current);
// reads a GitHub "releases/latest" answer; an empty version when it has no file for this computer
Release parseLatest (const juce::String& json);

// in the background: calls back on the message thread only when there is a newer version
void checkInBackground (std::function<void (Release)> onNewer);

// downloads the file (progress 0..1 on the message thread), writes the script that swaps the app once Racoon
// closes, starts it, and calls done (true) so the caller can ask Racoon to close; done (false, why) on any error
void downloadAndPrepare (const Release&, std::function<void (float)> progress, std::function<void (bool, juce::String)> done);
// true once the swap script is running and waiting for Racoon to end
bool swapPending();
}
