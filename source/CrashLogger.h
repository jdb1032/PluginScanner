#pragma once

#include <JuceHeader.h>

//==============================================================================
/**
 * CrashLogger
 *
 * Writes a timestamped entry to crash_log.txt whenever the app terminates
 * abnormally.  On Windows we install a structured-exception handler that calls
 * writeEntry() before the process dies.
 *
 * Normal shutdown calls markCleanExit() which suppresses the crash entry.
 *
 * Usage:
 *   CrashLogger::install();          // call once at app start
 *   CrashLogger::setLastPath(path);  // update on every file scanned
 *   CrashLogger::markCleanExit();    // call in JUCEApplication::shutdown()
 */
class CrashLogger
{
public:
    // Install the unhandled-exception / signal handler.
    static void install();

    // Called by the scan thread before each file load.
    static void setLastPath(const juce::String& path);

    // Call in shutdown() — prevents a spurious crash entry on clean exit.
    static void markCleanExit();

    // Write one entry to the log file explicitly (e.g. from the SEH handler).
    static void writeEntry(const juce::String& reason);

    CrashLogger() = delete;
};
