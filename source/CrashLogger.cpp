#include "CrashLogger.h"
#include "AppState.h"

#if JUCE_WINDOWS
  #include <windows.h>
#else
  #include <csignal>
#endif

//==============================================================================
// Shared state — written from any thread, read only in the crash handler
//==============================================================================
static juce::String  g_lastPath;
static juce::CriticalSection g_pathLock;
static std::atomic<bool>     g_cleanExit { false };

//==============================================================================
static void doWrite(const juce::String& reason)
{
    if (g_cleanExit.load())
        return;

    auto logFile = AppState::getCrashLogFile();

    juce::String lastPath;
    {
        juce::ScopedLock sl(g_pathLock);
        lastPath = g_lastPath;
    }

    juce::String timestamp =
        juce::Time::getCurrentTime().toString(true, true, true, true);

    juce::String entry =
        "=== CRASH " + timestamp + " ===\n"
        "Reason:    " + reason + "\n"
        "Last path: " + (lastPath.isEmpty() ? "(none)" : lastPath) + "\n"
        "\n";

    // Append — keep a rolling log across sessions
    juce::FileOutputStream out(logFile);
    if (!out.failedToOpen())
    {
        out.setPosition(out.getFile().getSize());
        out.writeText(entry, false, false, nullptr);
        out.flush();
    }
}

//==============================================================================
#if JUCE_WINDOWS
static LONG WINAPI sehHandler(EXCEPTION_POINTERS*)
{
    doWrite("Unhandled structured exception (access violation or similar)");
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
static void signalHandler(int sig)
{
    doWrite("Signal " + juce::String(sig));
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
#endif

//==============================================================================
void CrashLogger::install()
{
#if JUCE_WINDOWS
    SetUnhandledExceptionFilter(sehHandler);
#else
    std::signal(SIGSEGV, signalHandler);
    std::signal(SIGABRT, signalHandler);
    std::signal(SIGFPE,  signalHandler);
#endif
}

void CrashLogger::setLastPath(const juce::String& path)
{
    juce::ScopedLock sl(g_pathLock);
    g_lastPath = path;
}

void CrashLogger::markCleanExit()
{
    g_cleanExit.store(true);
}

void CrashLogger::writeEntry(const juce::String& reason)
{
    doWrite(reason);
}
