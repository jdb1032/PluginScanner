#pragma once

#include "PluginExtractor.h"
#include "PluginDb.h"

#include <JuceHeader.h>
#include <string>
#include <vector>
#include <functional>
#include <set>

//==============================================================================
/**
 * ScanOptions
 *
 * Configures a single scan run. All fields have safe defaults.
 */
struct ScanOptions
{
    /** Recurse into sub-directories. */
    bool recursive = true;

    /**
     * When true, skip files that have already been seen in a previous scan
     * within the same Scanner instance.  Useful for re-scanning incrementally.
     */
    bool skipAlreadyScanned = false;

    /** If non-zero, stop after collecting this many plugins (0 = unlimited). */
    size_t maxResults = 0;

    /**
     * File-level skip set for "Scan New Only" mode.
     * Any candidate file whose path appears here will be skipped entirely
     * BEFORE findAllTypesForFile() is called — so the DLL/bundle is never
     * loaded.  This is what makes Scan New Only actually fast.
     */
    std::set<std::string> skipFilePaths;
};

//==============================================================================
/**
 * Scanner
 *
 * Drives JUCE's plugin discovery pipeline to produce a deduplicated list of
 * PluginInfo structs from one or more root directories.
 *
 * ── Architecture overview ──────────────────────────────────────────────────
 *
 *  AudioPluginFormatManager
 *      ├─ VSTPluginFormat   (VST2)   — dll / so
 *      ├─ VST3PluginFormat  (VST3)   — vst3 bundle
 *      └─ (AAX fallback)            — minimal aaxplugin detection
 *
 *  For each format, JUCE's searchPathsForPlugins() locates candidate files;
 *  findAllTypesForFile() loads the plugin factory and enumerates every
 *  internal sub-plugin — this is how WaveShell shells and multi-component VST3
 *  bundles are expanded into individual entries without any filename guessing.
 *
 * ── WaveShell behaviour ───────────────────────────────────────────────────
 *
 *  WaveShell*.dll is a VST2 "shell" plugin: its VST factory returns multiple
 *  plugins when queried.  JUCE's VSTPluginFormat::findAllTypesForFile() drives
 *  this enumeration natively, so each Waves plugin (CLA-2A, SSL G-Comp, …)
 *  appears as a separate PluginInfo entry without any special-casing.
 *
 * ── Crash isolation ───────────────────────────────────────────────────────
 *
 *  Plugin crashes during in-process scanning are caught via structured
 *  exception handling (Windows) and std::exception so that one bad plugin
 *  cannot terminate the scanner.
 */
class Scanner
{
public:
    Scanner();
    ~Scanner() = default;

    //--------------------------------------------------------------------------
    /**
     * Scan one or more directories and return all discovered plugins.
     *
     * @param directories   Absolute paths to scan (duplicates are deduplicated).
     * @param opts          Scan configuration (optional).
     * @param progressCb    Called after each file is processed; receives the
     *                      file path being scanned (optional — pass nullptr).
     * @return Deduplicated, alphabetically sorted list of PluginInfo.
     */
    std::vector<PluginInfo> scanDirectories(
        const juce::StringArray& directories,
        const ScanOptions& opts = {},
        std::function<void(const juce::String& currentFile)> progressCb = nullptr,
        std::function<void(const PluginInfo&)> pluginFoundCb = nullptr);

    //--------------------------------------------------------------------------
    /** Total number of files inspected in the last scan. */
    int lastFileCount() const noexcept { return lastFileCount_; }

    /** Number of plugins successfully extracted in the last scan. */
    int lastPluginCount() const noexcept { return lastPluginCount_; }

    /** Number of files that failed to load in the last scan. */
    int lastErrorCount() const noexcept { return lastErrorCount_; }

private:
    //--------------------------------------------------------------------------
    // Initialise the format manager and register all available formats.
    void registerFormats();

    //--------------------------------------------------------------------------
    // Scan a single format across all provided search paths.
    void scanFormat(juce::AudioPluginFormat& format,
                    const juce::FileSearchPath& searchPath,
                    const ScanOptions& opts,
                    std::function<void(const juce::String&)>& progressCb,
                    std::function<void(const PluginInfo&)>& pluginFoundCb,
                    std::vector<PluginInfo>& out);

    //--------------------------------------------------------------------------
    // Attempt to extract plugins from a single file using the given format.
    // Returns the number of plugins found (0 on failure).
    int extractFromFile(juce::AudioPluginFormat& format,
                        const juce::String& filePath,
                        std::function<void(const PluginInfo&)>& pluginFoundCb,
                        std::vector<PluginInfo>& out);

    //--------------------------------------------------------------------------
    // AAX fallback: produce a minimal PluginInfo for an .aaxplugin bundle
    // without needing the Avid AAX SDK.
    void handleAaxFallback(const juce::File& file,
                           std::function<void(const PluginInfo&)>& pluginFoundCb,
                           std::vector<PluginInfo>& out);

    //--------------------------------------------------------------------------
    // Deduplicate entries that refer to the same plugin (identical
    // name + vendor + format + path).
    static void deduplicate(std::vector<PluginInfo>& plugins);

    //--------------------------------------------------------------------------
    // Sort plugins alphabetically by (vendor, name) for deterministic output.
    static void sortPlugins(std::vector<PluginInfo>& plugins);

    //--------------------------------------------------------------------------
    juce::AudioPluginFormatManager formatManager_;

    // Plugin knowledge base — seeded on construction, updated after each scan.
    PluginDb pluginDb_;

    // Paths already scanned in this Scanner instance's lifetime.
    std::set<std::string> scannedPaths_;

    // Counters reset at the start of each scanDirectories() call.
    int lastFileCount_   = 0;
    int lastPluginCount_ = 0;
    int lastErrorCount_  = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Scanner)
};
