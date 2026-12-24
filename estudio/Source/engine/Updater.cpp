#include "Updater.h"
#include <atomic>
#include <juce_events/juce_events.h>
#if JUCE_MAC || JUCE_LINUX
 #include <unistd.h>
#elif JUCE_WINDOWS
 #include <windows.h>
#endif

using namespace juce;

namespace racoon::updater
{
namespace
{
const char* latestUrl = "https://api.github.com/repos/theracoonsocietymx-lang/Racoon.beta/releases/latest";
std::atomic<bool> swapWaiting { false };

std::unique_ptr<InputStream> open (const String& address, int timeoutMs)
{
    return URL (address).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                .withExtraHeaders ("User-Agent: Racoon\r\nAccept: application/vnd.github+json")
                                                .withConnectionTimeoutMs (timeoutMs)
                                                .withNumRedirectsToFollow (6));
}

int processId()
{
   #if JUCE_WINDOWS
    return (int) GetCurrentProcessId();
   #else
    return (int) getpid();
   #endif
}

// the thing that gets replaced: the .app bundle on the Mac, the .exe on Windows
File installedApp()
{
   #if JUCE_MAC
    return File::getSpecialLocation (File::currentApplicationFile);
   #else
    return File::getSpecialLocation (File::currentExecutableFile);
   #endif
}

// a copy running from the .dmg itself (or from a build folder) is not replaced
bool canReplaceThisCopy()
{
   #if JUCE_MAC
    const auto path = installedApp().getFullPathName();
    return path.endsWith (".app") && ! path.startsWith ("/Volumes/");
   #elif JUCE_WINDOWS
    return true;
   #else
    return false;
   #endif
}

File workFolder()
{
    auto d = File::getSpecialLocation (File::tempDirectory).getChildFile ("Racoon-actualizacion");
    d.createDirectory();
    return d;
}

bool startSwapScript (const File& download, String& why)
{
    const auto app = installedApp();
   #if JUCE_MAC
    auto script = workFolder().getChildFile ("actualizar.sh");
    // waits for Racoon to close, swaps the .app (the old one comes back if anything fails), opens the new one
    const String body =
        "#!/bin/bash\n"
        "PID=\"$1\"; DMG=\"$2\"; APP=\"$3\"\n"
        "while kill -0 \"$PID\" 2>/dev/null; do sleep 0.5; done\n"
        "MNT=\"$(mktemp -d /tmp/racoon-dmg.XXXXXX)\"\n"
        "if hdiutil attach -nobrowse -quiet -mountpoint \"$MNT\" \"$DMG\" && [ -d \"$MNT/Racoon.app\" ]; then\n"
        "  rm -rf \"$APP.anterior\"\n"
        "  if mv \"$APP\" \"$APP.anterior\" && ditto \"$MNT/Racoon.app\" \"$APP\"; then\n"
        "    rm -rf \"$APP.anterior\"\n"
        "  else\n"
        "    rm -rf \"$APP\"; mv \"$APP.anterior\" \"$APP\"\n"
        "  fi\n"
        "  hdiutil detach -quiet \"$MNT\"\n"
        "fi\n"
        "xattr -dr com.apple.quarantine \"$APP\" 2>/dev/null\n"
        "rm -f \"$DMG\"\n"
        "open \"$APP\"\n";
    if (! script.replaceWithText (body)) { why = "no se pudo escribir el guion de actualización"; return false; }
    script.setExecutePermission (true);
    const String cmd = "nohup /bin/bash " + script.getFullPathName().quoted ('\'') + " " + String (processId()) + " "
                     + download.getFullPathName().quoted ('\'') + " " + app.getFullPathName().quoted ('\'')
                     + " >/dev/null 2>&1 &";
    ChildProcess cp;
    if (! cp.start (StringArray { "/bin/bash", "-c", cmd }, 0)) { why = "no se pudo arrancar la actualización"; return false; }
    cp.waitForProcessToFinish (5000);
    swapWaiting = true;
    return true;
   #elif JUCE_WINDOWS
    auto script = workFolder().getChildFile ("actualizar.cmd");
    // waits for Racoon to close, runs the installer without windows (it asks Windows for permission once), opens Racoon
    const String body =
        "@echo off\r\n"
        ":espera\r\n"
        "tasklist /FI \"PID eq %1\" 2>nul | find \"%1\" >nul\r\n"
        "if not errorlevel 1 (timeout /t 1 /nobreak >nul & goto espera)\r\n"
        "\"%~2\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-\r\n"
        "start \"\" \"%~3\"\r\n";
    if (! script.replaceWithText (body)) { why = "no se pudo escribir el guion de actualización"; return false; }
    const String cmd = "cmd /c start \"\" /min \"" + script.getFullPathName() + "\" " + String (processId()) + " \""
                     + download.getFullPathName() + "\" \"" + app.getFullPathName() + "\"";
    ChildProcess cp;
    if (! cp.start (cmd, 0)) { why = "no se pudo arrancar la actualización"; return false; }
    return true;
   #else
    ignoreUnused (download, app);
    why = "esta computadora no se actualiza sola";
    return false;
   #endif
}
}

bool swapPending() { return swapWaiting.load(); }

String currentVersion()
{
   #ifdef RACOON_VERSION_STRING
    return RACOON_VERSION_STRING;
   #else
    return "1.0.0";
   #endif
}

bool isNewer (const String& candidate, const String& current)
{
    auto a = StringArray::fromTokens (candidate.trimCharactersAtStart ("vV"), ".", "");
    auto b = StringArray::fromTokens (current.trimCharactersAtStart ("vV"), ".", "");
    for (int i = 0; i < jmax (a.size(), b.size()); ++i)
    {
        const int x = i < a.size() ? a[i].getIntValue() : 0, y = i < b.size() ? b[i].getIntValue() : 0;
        if (x != y) return x > y;
    }
    return false;
}

Release parseLatest (const String& json)
{
    Release r;
    const auto v = JSON::parse (json);
    if (! v.isObject() || (bool) v.getProperty ("draft", false) || (bool) v.getProperty ("prerelease", false)) return r;
    if (auto* assets = v.getProperty ("assets", var()).getArray())
        for (auto& a : *assets)
        {
            const String name = a.getProperty ("name", "").toString();
           #if JUCE_WINDOWS
            const bool mine = name.endsWithIgnoreCase (".exe") && name.containsIgnoreCase ("windows");
           #else
            const bool mine = name.endsWithIgnoreCase (".dmg");
           #endif
            if (! mine) continue;
            r.assetName = name;
            r.assetUrl = a.getProperty ("browser_download_url", "").toString();
            r.size = (int64) a.getProperty ("size", 0);
            break;
        }
    if (r.assetUrl.isNotEmpty()) r.version = v.getProperty ("tag_name", "").toString().trimCharactersAtStart ("vV");
    return r;
}

void checkInBackground (std::function<void (Release)> onNewer)
{
    if (! canReplaceThisCopy()) return;
    Thread::launch ([onNewer]
    {
        auto in = open (latestUrl, 8000);
        if (in == nullptr) return;
        const auto r = parseLatest (in->readEntireStreamAsString());
        if (r.version.isEmpty() || ! isNewer (r.version, currentVersion())) return;
        MessageManager::callAsync ([onNewer, r] { onNewer (r); });
    });
}

void downloadAndPrepare (const Release& r, std::function<void (float)> progress, std::function<void (bool, String)> done)
{
    Thread::launch ([r, progress, done]
    {
        auto finish = [done] (bool ok, String why) { MessageManager::callAsync ([done, ok, why] { done (ok, why); }); };
        auto file = workFolder().getChildFile (r.assetName.isNotEmpty() ? r.assetName : String ("Racoon-nuevo"));
        file.deleteFile();
        auto in = open (r.assetUrl, 15000);
        if (in == nullptr) { finish (false, "no se pudo conectar con GitHub"); return; }
        int64 total = in->getTotalLength() > 0 ? in->getTotalLength() : r.size, got = 0;
        {
            FileOutputStream out (file);
            if (! out.openedOk()) { finish (false, "no se pudo guardar la descarga"); return; }
            HeapBlock<char> buf (1 << 16);
            uint32 lastReport = 0;
            for (;;)
            {
                const int n = in->read (buf, 1 << 16);
                if (n <= 0) break;
                if (! out.write (buf, (size_t) n)) { finish (false, "no hay espacio para la descarga"); return; }
                got += n;
                const auto now = Time::getMillisecondCounter();
                if (total > 0 && progress && now - lastReport > 250)
                {
                    lastReport = now;
                    const float f = (float) jlimit (0.0, 1.0, (double) got / (double) total);
                    MessageManager::callAsync ([progress, f] { progress (f); });
                }
            }
            out.flush();
        }
        if (got < 1024 * 1024 || (total > 0 && got < total)) { file.deleteFile(); finish (false, "la descarga quedó incompleta"); return; }
        String why;
        if (! startSwapScript (file, why)) { finish (false, why); return; }
        finish (true, {});
    });
}
}
