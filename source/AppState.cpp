#include "AppState.h"
#include "JsonWriter.h"

//==============================================================================
juce::File AppState::getStateDir()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("PluginScanner");
    dir.createDirectory();
    return dir;
}

juce::File AppState::getAppStateFile()   { return getStateDir().getChildFile("app_state.json"); }
juce::File AppState::getScanResultsFile(){ return getStateDir().getChildFile("scan_results.json"); }
juce::File AppState::getCrashLogFile()   { return getStateDir().getChildFile("crash_log.txt"); }
juce::File AppState::getPluginDbFile()   { return getStateDir().getChildFile("plugin_db.json"); }

//==============================================================================
juce::StringArray AppState::defaultDirectories()
{
    juce::StringArray dirs;
    auto addIfExists = [&](const juce::String& path)
    {
        if (juce::File(path).isDirectory())
            dirs.add(path);
    };

    addIfExists("C:\\Program Files\\Common Files\\VST3");
    addIfExists("C:\\Program Files\\VSTPlugins");
    addIfExists("C:\\Program Files\\Steinberg\\VSTPlugins");
    addIfExists("C:\\Program Files\\Common Files\\Avid\\Audio\\Plug-Ins");

    return dirs;
}

//==============================================================================
juce::StringArray AppState::loadDirectories()
{
    auto f = getAppStateFile();
    if (!f.existsAsFile())
        return defaultDirectories();

    auto parsed = juce::JSON::parse(f.loadFileAsString());
    if (auto* obj = parsed.getDynamicObject())
    {
        if (auto* arr = obj->getProperty("directories").getArray())
        {
            juce::StringArray dirs;
            for (auto& v : *arr)
                dirs.add(v.toString());
            return dirs.isEmpty() ? defaultDirectories() : dirs;
        }
    }

    return defaultDirectories();
}

//==============================================================================
void AppState::saveDirectories(const juce::StringArray& dirs)
{
    // Build JSON manually — avoids juce::var(DynamicObject*) ref-count
    // lifecycle entirely.  That pattern requires heap allocation and was
    // the source of the CrtIsValidHeapPointer crash when a stack object
    // was passed.  Manual building is simpler and crash-free.
    juce::String json = "{\n  \"directories\": [\n";

    for (int i = 0; i < dirs.size(); ++i)
    {
        juce::String escaped = dirs[i]
            .replace("\\", "\\\\")
            .replace("\"",  "\\\"");
        json += "    \"" + escaped + "\"";
        if (i < dirs.size() - 1)
            json += ",";
        json += "\n";
    }

    json += "  ]\n}\n";

    auto file = getAppStateFile();
    if (file != juce::File{})
        file.replaceWithText(json);
}

//==============================================================================
std::vector<PluginInfo> AppState::loadScanResults()
{
    auto f = getScanResultsFile();
    if (!f.existsAsFile())
        return {};

    auto parsed = juce::JSON::parse(f.loadFileAsString());
    auto* arr = parsed.getArray();
    if (arr == nullptr)
        return {};

    std::vector<PluginInfo> results;
    results.reserve(static_cast<size_t>(arr->size()));

    for (auto& v : *arr)
    {
        if (auto* obj = v.getDynamicObject())
        {
            PluginInfo p;
            p.name   = obj->getProperty("name").toString().toStdString();
            p.vendor = obj->getProperty("vendor").toString().toStdString();
            p.format = obj->getProperty("format").toString().toStdString();
            p.path   = obj->getProperty("path").toString().toStdString();

            p.version         = obj->getProperty("version").toString().toStdString();
            p.uid             = obj->getProperty("uid").toString().toStdString();
            p.category        = obj->getProperty("category").toString().toStdString();
            p.descriptiveName = obj->getProperty("descriptiveName").toString().toStdString();

            if (!p.name.empty() && !p.path.empty())
                results.push_back(std::move(p));
        }
    }

    return results;
}

//==============================================================================
void AppState::saveScanResults(const std::vector<PluginInfo>& plugins)
{
    getScanResultsFile().replaceWithText(
        juce::String(JsonWriter::writePluginList(plugins, true)));
}

//==============================================================================
// IncrementalWriter
//==============================================================================
AppState::IncrementalWriter::IncrementalWriter(const juce::File& file)
{
    file.deleteFile();
    stream_ = std::make_unique<juce::FileOutputStream>(file);

    if (stream_->failedToOpen())
    {
        stream_.reset();
        return;
    }

    stream_->writeText("[\n", false, false, nullptr);
    stream_->flush();
}

AppState::IncrementalWriter::~IncrementalWriter()
{
    close();
}

void AppState::IncrementalWriter::append(const PluginInfo& info)
{
    if (!stream_ || closed_)
        return;

    // Patch a comma onto the previous entry
    if (count_ > 0)
    {
        // Seek back over the last '\n' and add comma
        auto pos = stream_->getPosition();
        stream_->setPosition(pos - 1);
        stream_->writeText(",\n", false, false, nullptr);
    }

    stream_->writeText(
        juce::String(JsonWriter::writeSinglePlugin(info, true, 1)) + "\n",
        false, false, nullptr);
    stream_->flush();
    ++count_;
}

void AppState::IncrementalWriter::close()
{
    if (!stream_ || closed_)
        return;
    closed_ = true;
    stream_->writeText("]\n", false, false, nullptr);
    stream_->flush();
    stream_.reset();
}
