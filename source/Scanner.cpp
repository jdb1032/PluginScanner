#include "Scanner.h"
#include "PluginExtractor.h"
#include "FailedPluginLogger.h"
#include "AaxMetadataReader.h"
#include "AppState.h"

#include <algorithm>
#include <stdexcept>

#if JUCE_WINDOWS
#include <windows.h>
#endif

//==============================================================================
// COM apartment initialiser for the scan thread.
//
// VST3 plugins — in particular Waves WaveShell — make COM calls that require
// a thread-local apartment.  JUCE initialises COM (via OleInitialize) on the
// message thread only.  When the scan runs on a background juce::Thread, the
// thread has NO apartment, so COM marshaling for cross-apartment calls works
// for the first few plugins (Windows can pump messages on behalf of the STA)
// but then silently fails.  Initialising MTA on the scan thread gives each
// VST3 DLL a proper COM context for the duration of the scan.
#if JUCE_WINDOWS
namespace {
    struct ComScanInit
    {
        bool initialized = false;
        ComScanInit()
        {
            const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            initialized = (hr == S_OK || hr == S_FALSE);
        }
        ~ComScanInit() { if (initialized) ::CoUninitialize(); }
    };
}
#endif

//==============================================================================
static bool tryFindAllTypes(juce::AudioPluginFormat& format,
    const juce::String& filePath,
    juce::OwnedArray<juce::PluginDescription>& out) noexcept
{
#if JUCE_WINDOWS
    __try
    {
        format.findAllTypesForFile(out, filePath);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
#else
    try
    {
        format.findAllTypesForFile(out, filePath);
        return true;
    }
    catch (...)
    {
        return false;
    }
#endif
}

//==============================================================================
Scanner::Scanner()
{
    registerFormats();

    const juce::File dbFile = AppState::getPluginDbFile();
    const bool firstRun = !dbFile.existsAsFile();

    pluginDb_.load(dbFile);

    if (firstRun)
    {
        // No saved DB yet — persist the seed data immediately so the user can
        // inspect or edit plugin_db.json even before running a scan.
        pluginDb_.save(dbFile);
        juce::Logger::writeToLog("[Scanner] PluginDb seeded and saved: "
            + juce::String(pluginDb_.entryCount()) + " entries");
    }
    else
    {
        juce::Logger::writeToLog("[Scanner] PluginDb loaded: "
            + juce::String(pluginDb_.entryCount()) + " entries");
    }
}

//==============================================================================
void Scanner::registerFormats()
{
#if JUCE_PLUGINHOST_VST && JUCE_WINDOWS
    formatManager_.addFormat(new juce::VSTPluginFormat());
    juce::Logger::writeToLog("[Scanner] Registered format: VST2");
#endif

#if JUCE_PLUGINHOST_VST3
    formatManager_.addFormat(new juce::VST3PluginFormat());
    juce::Logger::writeToLog("[Scanner] Registered format: VST3");
#endif

    if (formatManager_.getNumFormats() == 0)
        juce::Logger::writeToLog("[Scanner] WARNING: No plugin formats registered.");
}

//==============================================================================
std::vector<PluginInfo> Scanner::scanDirectories(
    const juce::StringArray& directories,
    const ScanOptions& opts,
    std::function<void(const juce::String&)> progressCb,
    std::function<void(const PluginInfo&)> pluginFoundCb)
{
    // Initialise a COM MTA apartment for this thread so VST3 plugins (including
    // WaveShell bundles) have a valid COM context regardless of which thread
    // calls us.  Harmless if COM is already initialised on this thread.
#if JUCE_WINDOWS
    ComScanInit comInit;
#endif

    lastFileCount_ = 0;
    lastPluginCount_ = 0;
    lastErrorCount_ = 0;

    juce::FileSearchPath searchPath;

    for (const auto& dir : directories)
    {
        const juce::File f(dir);
        if (!f.isDirectory())
        {
            juce::Logger::writeToLog("[Scanner] Skipping non-directory: " + dir);
            continue;
        }
        searchPath.add(f);
        juce::Logger::writeToLog("[Scanner] Adding search path: " + f.getFullPathName());
    }

    if (searchPath.getNumPaths() == 0)
    {
        juce::Logger::writeToLog("[Scanner] No valid directories provided.");
        return {};
    }

    std::vector<PluginInfo> results;

    for (int i = 0; i < formatManager_.getNumFormats(); ++i)
    {
        auto* fmt = formatManager_.getFormat(i);
        if (fmt == nullptr)
            continue;

        juce::Logger::writeToLog("[Scanner] Scanning format: " + fmt->getName());
        scanFormat(*fmt, searchPath, opts, progressCb, pluginFoundCb, results);
    }

#if !JUCE_PLUGINHOST_AAX
    juce::Logger::writeToLog("[Scanner] Running AAX fallback (no SDK — bundle detection only)");

    for (int pi = 0; pi < searchPath.getNumPaths(); ++pi)
    {
        auto aaxFiles = searchPath[pi].findChildFiles(
            juce::File::findDirectories,
            opts.recursive,
            "*.aaxplugin");

        for (const auto& f : aaxFiles)
        {
            // File-level skip for Scan New Only
            if (!opts.skipFilePaths.empty()
                && opts.skipFilePaths.count(f.getFullPathName().toStdString()) > 0)
                continue;

            ++lastFileCount_;

            if (opts.skipAlreadyScanned
                && scannedPaths_.count(f.getFullPathName().toStdString()) > 0)
                continue;

            scannedPaths_.insert(f.getFullPathName().toStdString());

            if (progressCb)
                progressCb(f.getFullPathName());

            handleAaxFallback(f, pluginFoundCb, results);

            if (opts.maxResults > 0 && results.size() >= opts.maxResults)
                break;
        }
    }
#endif

    deduplicate(results);
    sortPlugins(results);

    lastPluginCount_ = static_cast<int>(results.size());

    juce::Logger::writeToLog("[Scanner] Scan complete. "
        "Files: " + juce::String(lastFileCount_) + "  "
        "Plugins: " + juce::String(lastPluginCount_) + "  "
        "Errors: " + juce::String(lastErrorCount_));

    pluginDb_.save(AppState::getPluginDbFile());
    juce::Logger::writeToLog("[Scanner] PluginDb saved: "
        + juce::String(pluginDb_.entryCount()) + " entries");

    return results;
}

//==============================================================================
void Scanner::scanFormat(juce::AudioPluginFormat& format,
    const juce::FileSearchPath& searchPath,
    const ScanOptions& opts,
    std::function<void(const juce::String&)>& progressCb,
    std::function<void(const PluginInfo&)>& pluginFoundCb,
    std::vector<PluginInfo>& out)
{
    const juce::StringArray candidates =
        format.searchPathsForPlugins(searchPath, opts.recursive, false);

    juce::Logger::writeToLog("[Scanner] " + format.getName()
        + ": " + juce::String(candidates.size()) + " candidate files");

    for (const auto& path : candidates)
    {
        // AAX guard: skip any file that lives inside an .aaxplugin bundle.
        // The VST/VST3 scanner recurses into plugin directories and finds
        // AAX algorithm DLLs (e.g. 304CAlgMono.dll inside 304C.aaxplugin/
        // Contents/Resources/).  These are NOT VST plugins — trying to load
        // them produces "Bad Image" errors.  The AAX fallback block below
        // handles .aaxplugin detection correctly via directory search.
        if (path.containsIgnoreCase(".aaxplugin"))
        {
            juce::Logger::writeToLog("[Scanner] Skipping AAX internal file: " + path);
            continue;
        }

        // File-level skip for "Scan New Only" mode.
        // This check happens BEFORE findAllTypesForFile() so the DLL/bundle
        // is never loaded — making incremental scans genuinely fast.
        if (!opts.skipFilePaths.empty()
            && opts.skipFilePaths.count(path.toStdString()) > 0)
        {
            juce::Logger::writeToLog("[Scanner] Skipping (already scanned): " + path);
            continue;
        }

        if (opts.skipAlreadyScanned
            && scannedPaths_.count(path.toStdString()) > 0)
            continue;

        scannedPaths_.insert(path.toStdString());
        ++lastFileCount_;

        if (progressCb)
            progressCb(path);

        const int found = extractFromFile(format, path, pluginFoundCb, out);

        if (found == 0)
            ++lastErrorCount_;

        if (opts.maxResults > 0 && out.size() >= opts.maxResults)
            break;
    }
}

//==============================================================================
int Scanner::extractFromFile(juce::AudioPluginFormat& format,
    const juce::String& filePath,
    std::function<void(const PluginInfo&)>& pluginFoundCb,
    std::vector<PluginInfo>& out)
{
    juce::OwnedArray<juce::PluginDescription> types;

    const bool ok = tryFindAllTypes(format, filePath, types);

    if (!ok)
    {
        juce::Logger::writeToLog("[Scanner] CRASH loading: " + filePath
            + " (format: " + format.getName() + ") skipping.");
        FailedPluginLogger::log(filePath.toStdString(),
            format.getName().toStdString(), "crash during load (access violation)");
        return 0;
    }

    if (types.isEmpty())
    {
        // WaveShell VST3 bundles return an empty factory when the Waves shared
        // library has exhausted its per-process initialisation capacity.  Log
        // these explicitly so the user knows which shells were skipped and why,
        // rather than silently discarding them as generic "no plugins" files.
        const bool isWaveShell = filePath.containsIgnoreCase("WaveShell");
        if (isWaveShell)
        {
            juce::Logger::writeToLog(
                "[Scanner] WaveShell returned 0 plugins (shared-state limit?): " + filePath);
            FailedPluginLogger::log(filePath.toStdString(),
                format.getName().toStdString(),
                "WaveShell returned 0 plugins — shared-state exhaustion or licence server unavailable");
        }
        else
        {
            juce::Logger::writeToLog(
                "[Scanner] No plugins in (32-bit or incompatible?): " + filePath);
        }
        return 0;
    }

    int found = 0;

    for (auto* desc : types)
    {
        if (desc == nullptr)
            continue;

        if (desc->name.trim().isEmpty())
        {
            juce::Logger::writeToLog("[Scanner] Empty name in: " + filePath + " skipping.");
            continue;
        }

        PluginInfo info = PluginExtractor::fromDescription(*desc);

        if (info.path.empty())
            info.path = filePath.toStdString();

        pluginDb_.upsert(info);

        out.push_back(info);

        if (pluginFoundCb)
            pluginFoundCb(out.back());

        ++found;
    }

    if (found > 1)
        juce::Logger::writeToLog("[Scanner] Expanded " + filePath
            + " into " + juce::String(found) + " plugins.");

    return found;
}

//==============================================================================
void Scanner::handleAaxFallback(const juce::File& file,
    std::function<void(const PluginInfo&)>& pluginFoundCb,
    std::vector<PluginInfo>& out)
{
    // Extract real metadata via Windows VERSIONINFO on the bundle DLL.
    // No Pro Tools or AAX SDK required.  Falls back to the bundle folder
    // name when VERSIONINFO is absent.
    AaxMetadata meta = AaxMetadataReader::read(file);

    PluginInfo info;
    info.format  = "AAX";
    info.path    = file.getFullPathName().toStdString();
    info.name    = meta.name;
    info.vendor  = meta.vendor;
    info.version = meta.version;

    // If VERSIONINFO didn't give us a vendor, consult the plugin knowledge base.
    if (info.vendor == "(vendor unknown)" || info.vendor.empty())
    {
        if (auto entry = pluginDb_.lookup(info.name))
        {
            if (!entry->vendor.empty())
            {
                info.vendor = entry->vendor;
                if (info.category.empty() && !entry->category.empty())
                    info.category = entry->category;
            }
        }
    }

    juce::Logger::writeToLog(
        "[Scanner] AAX: " + juce::String(info.name)
        + " | " + juce::String(info.vendor)
        + (meta.fromVersionInfo ? " (VERSIONINFO)" : " (DB lookup)")
        + " | " + file.getFullPathName());

    out.push_back(info);

    if (pluginFoundCb)
        pluginFoundCb(out.back());
}

//==============================================================================
void Scanner::deduplicate(std::vector<PluginInfo>& plugins)
{
    std::vector<PluginInfo> unique;
    unique.reserve(plugins.size());

    for (auto& p : plugins)
    {
        const bool alreadyPresent = std::any_of(unique.begin(), unique.end(),
            [&](const PluginInfo& u) { return u == p; });

        if (!alreadyPresent)
            unique.push_back(std::move(p));
    }

    const int removed = static_cast<int>(plugins.size()) - static_cast<int>(unique.size());

    if (removed > 0)
        juce::Logger::writeToLog("[Scanner] Removed " + juce::String(removed) + " duplicates.");

    plugins = std::move(unique);
}

//==============================================================================
void Scanner::sortPlugins(std::vector<PluginInfo>& plugins)
{
    std::sort(plugins.begin(), plugins.end(),
        [](const PluginInfo& a, const PluginInfo& b)
        {
            if (a.vendor != b.vendor) return a.vendor < b.vendor;
            if (a.name != b.name)   return a.name < b.name;
            return a.format < b.format;
        });
}
