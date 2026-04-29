#include "Scanner.h"
#include "JsonWriter.h"

#include <JuceHeader.h>
#include <iostream>
#include <fstream>
#include <string>
#include <atomic>

#if JUCE_WINDOWS
#include <windows.h>
#endif

//==============================================================================
struct JuceGuard
{
    JuceGuard() { juce::initialiseJuce_GUI(); }
    ~JuceGuard() { juce::shutdownJuce_GUI(); }
};

class StderrLogger : public juce::Logger
{
public:
    explicit StderrLogger(bool enabled) : enabled_(enabled) {}
protected:
    void logMessage(const juce::String& message) override
    {
        if (enabled_)
            std::cerr << message.toStdString() << "\n";
    }
private:
    bool enabled_;
};

//==============================================================================
// Incremental JSON file writer
// Opens the file immediately, writes "[", then appends one plugin at a time.
// On destruction (or crash via the global handler) writes "]" and flushes.
//==============================================================================
class IncrementalJsonWriter
{
public:
    explicit IncrementalJsonWriter(const std::string& path)
        : path_(path), file_(path, std::ios::out | std::ios::trunc)
    {
        if (file_.is_open())
        {
            file_ << "[\n";
            file_.flush();
        }
        else
        {
            std::cerr << "ERROR: Cannot open output file: " << path << "\n";
        }
    }

    ~IncrementalJsonWriter() { close(); }

    void writePlugin(const PluginInfo& info)
    {
        if (!file_.is_open()) return;

        if (count_ > 0)
        {
            // Patch a comma onto the previous entry
            // (We kept a seekable stream for exactly this reason)
            file_.seekp(-1, std::ios::end); // back over the '\n'
            file_ << ",\n";
        }

        file_ << JsonWriter::writeSinglePlugin(info, true, 1);
        file_ << "\n";
        file_.flush();   // flush after every plugin — survives crashes
        ++count_;
    }

    void close()
    {
        if (!file_.is_open() || closed_) return;
        closed_ = true;
        file_ << "]\n";
        file_.flush();
        file_.close();
    }

    bool isOpen()  const { return file_.is_open(); }
    int  count()   const { return count_; }

private:
    std::string   path_;
    std::ofstream file_;
    int           count_ = 0;
    bool          closed_ = false;
};

// Global pointer so the crash handler can reach it
static IncrementalJsonWriter* g_writer = nullptr;

//==============================================================================
#if JUCE_WINDOWS
static LONG WINAPI crashHandler(EXCEPTION_POINTERS*)
{
    std::cerr << "\n[PluginScanner] Fatal crash intercepted — closing JSON output.\n";
    if (g_writer)
        g_writer->close();   // write the closing ']' before the process dies
    return EXCEPTION_CONTINUE_SEARCH;  // let the OS handle the rest
}
#endif

//==============================================================================
static void printUsage(const char* argv0)
{
    std::cerr
        << "Usage: " << argv0 << " [options] <dir1> [dir2] ...\n"
        << "\n"
        << "Options:\n"
        << "  --output <file>   Write JSON to this file (incremental — crash-safe)\n"
        << "  --compact         Compact JSON output\n"
        << "  --verbose         Write progress info to stderr\n"
        << "  --no-recurse      Do not recurse into sub-directories\n";
}

//==============================================================================
int main(int argc, char* argv[])
{
    if (argc < 2) { printUsage(argv[0]); return 1; }

    bool        prettyJson = true;
    bool        verbose = false;
    bool        recurse = true;
    std::string outputPath;
    juce::StringArray directories;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg(argv[i]);

        if (arg == "--compact")         prettyJson = false;
        else if (arg == "--verbose")    verbose = true;
        else if (arg == "--no-recurse") recurse = false;
        else if (arg == "--output")
        {
            if (i + 1 < argc) outputPath = argv[++i];
            else { std::cerr << "--output requires a file path\n"; return 1; }
        }
        else if (arg.startsWith("--")) { std::cerr << "Unknown option: " << arg << "\n"; return 1; }
        else directories.add(arg);
    }

    if (directories.isEmpty()) { printUsage(argv[0]); return 1; }

    // ── JUCE init ─────────────────────────────────────────────────────────────
    JuceGuard      juceGuard;
    StderrLogger   logger(verbose);
    juce::Logger::setCurrentLogger(&logger);

    // ── Output file setup ─────────────────────────────────────────────────────
    std::unique_ptr<IncrementalJsonWriter> writer;

    if (!outputPath.empty())
    {
        writer = std::make_unique<IncrementalJsonWriter>(outputPath);
        g_writer = writer.get();

#if JUCE_WINDOWS
        SetUnhandledExceptionFilter(crashHandler);
#endif
        std::cerr << "[PluginScanner] Writing incrementally to: " << outputPath << "\n";
    }

    // ── Scan ──────────────────────────────────────────────────────────────────
    ScanOptions opts;
    opts.recursive = recurse;

    Scanner scanner;

    std::function<void(const juce::String&)> progressCb = nullptr;
    if (verbose)
        progressCb = [](const juce::String& f) { std::cerr << "  Scanning: " << f << "\n"; };

    // Per-plugin callback: write to file the moment each plugin is found
    std::function<void(const PluginInfo&)> pluginFoundCb = nullptr;
    if (writer)
        pluginFoundCb = [&](const PluginInfo& info) { writer->writePlugin(info); };

    const auto plugins = scanner.scanDirectories(directories, opts, progressCb, pluginFoundCb);

    // ── Output ────────────────────────────────────────────────────────────────
    if (writer)
    {
        writer->close();
        std::cerr << "\nDone. " << writer->count() << " plugins written to: " << outputPath << "\n";
    }
    else
    {
        // No --output: fall back to printing everything to stdout at the end
        std::cout << JsonWriter::writePluginList(plugins, prettyJson);
        std::cout.flush();
    }

    if (verbose)
    {
        std::cerr << "Files checked: " << scanner.lastFileCount() << "\n";
        std::cerr << "Plugins found: " << scanner.lastPluginCount() << "\n";
        std::cerr << "Load errors:   " << scanner.lastErrorCount() << "\n";
    }

    juce::Logger::setCurrentLogger(nullptr);
    return 0;
}