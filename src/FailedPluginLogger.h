#pragma once

#include "AppState.h"
#include <JuceHeader.h>
#include <string>

//==============================================================================
/**
 * FailedPluginLogger
 *
 * Appends one line per failed plugin to failed_plugins.txt in the state dir.
 * Thread-safe — can be called from the scan thread.
 */
class FailedPluginLogger
{
public:
    static juce::File getLogFile()
    {
        return AppState::getStateDir().getChildFile("failed_plugins.txt");
    }

    // Call when a plugin fails to load / is skipped due to error.
    static void log(const std::string& path,
                    const std::string& format,
                    const std::string& reason)
    {
        juce::ScopedLock sl(lock_());

        juce::FileOutputStream out(getLogFile());
        if (out.failedToOpen()) return;

        out.setPosition(out.getFile().getSize()); // append

        juce::String timestamp =
            juce::Time::getCurrentTime().toString(true, true, false, true);

        out.writeText(
            "[" + timestamp + "] "
            "path=" + juce::String(path) + "  "
            "format=" + juce::String(format) + "  "
            "reason=" + juce::String(reason) + "\n",
            false, false, nullptr);

        out.flush();
    }

private:
    static juce::CriticalSection& lock_()
    {
        static juce::CriticalSection cs;
        return cs;
    }

    FailedPluginLogger() = delete;
};
