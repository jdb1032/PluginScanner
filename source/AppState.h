#pragma once

#include "PluginExtractor.h"
#include <JuceHeader.h>
#include <vector>
#include <string>

//==============================================================================
/**
 * AppState
 *
 * Manages two separate JSON files:
 *   app_state.json     — UI settings: saved plugin directories
 *   scan_results.json  — all scanned PluginInfo records
 *
 * Both files live in the user's app-data folder so they survive across runs.
 * scan_results.json is written incrementally during scanning (crash-safe).
 */
class AppState
{
public:
    //--------------------------------------------------------------------------
    // Returns the folder where both state files are stored.
    // Windows: %APPDATA%\PluginScanner\

    static juce::File getStateDir();

    static juce::File getAppStateFile();
    static juce::File getScanResultsFile();
    static juce::File getCrashLogFile();
    static juce::File getPluginDbFile();

    //--------------------------------------------------------------------------
    // Directories list
    static juce::StringArray loadDirectories();
    static void              saveDirectories(const juce::StringArray& dirs);

    // Default directories to pre-populate on first launch
    static juce::StringArray defaultDirectories();

    //--------------------------------------------------------------------------
    // Scan results — full list load/save
    static std::vector<PluginInfo> loadScanResults();
    static void                    saveScanResults(const std::vector<PluginInfo>& plugins);

    //--------------------------------------------------------------------------
    // Incremental scan-results writer
    // Open once at scan start, call append() per plugin, call close() at end.
    class IncrementalWriter
    {
    public:
        explicit IncrementalWriter(const juce::File& file);
        ~IncrementalWriter();

        void append(const PluginInfo& info);
        void close();

        int  count() const noexcept { return count_; }
        bool isOpen() const noexcept { return stream_ != nullptr; }

    private:
        std::unique_ptr<juce::FileOutputStream> stream_;
        int  count_  = 0;
        bool closed_ = false;
    };

private:
    //--------------------------------------------------------------------------
    // JSON helpers — hand-rolled to avoid any external dependency
    static juce::String  escapeJson(const juce::String& s);
    static juce::String  pluginToJson(const PluginInfo& p, bool trailingComma);
    static PluginInfo    pluginFromJson(const juce::var& obj);

    AppState() = delete;
};
