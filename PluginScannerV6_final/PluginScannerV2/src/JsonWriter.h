#pragma once

#include "PluginExtractor.h"
#include <string>
#include <vector>

//==============================================================================
/**
 * JsonWriter
 *
 * Produces a UTF-8 JSON string from a list of PluginInfo structs.
 *
 * The output is a JSON array where each element matches the schema:
 *
 *   {
 *     "name":            string,   // required
 *     "vendor":          string,   // required
 *     "format":          string,   // required  "VST2" | "VST3" | "AAX"
 *     "path":            string,   // required
 *     "version":         string,   // optional — omitted when empty
 *     "uid":             string,   // optional — omitted when empty
 *     "category":        string,   // optional — omitted when empty
 *     "descriptiveName": string    // optional — omitted when same as name or empty
 *   }
 *
 * Implementation deliberately avoids any external JSON library so the binary
 * stays self-contained.  The only dependency is the C++ standard library.
 */
class JsonWriter
{
public:
    //--------------------------------------------------------------------------
    /**
     * Serialise the entire plugin list to a JSON array string.
     * @param plugins   Deduplicated, sorted list of discovered plugins.
     * @param pretty    When true, output is indented for readability.
     *                  When false, output is compact (default for piped stdout).
     */
    static std::string writePluginList(const std::vector<PluginInfo>& plugins,
                                       bool pretty = true);

    // Used by IncrementalJsonWriter to write one entry at a time
    static std::string writeSinglePlugin(const PluginInfo& info, bool pretty, int indentLevel);

private:
    //--------------------------------------------------------------------------
    /** Produce a single JSON object string for one plugin. */
    static std::string writePlugin(const PluginInfo& info, bool pretty);

    //--------------------------------------------------------------------------
    /**
     * Escape a raw string value for embedding inside a JSON string literal.
     * Handles: backslash, double-quote, and control characters (U+0000–U+001F).
     */
    static std::string jsonEscape(const std::string& s);

    //--------------------------------------------------------------------------
    /** Emit  "key": "value"  (or skip if value is empty). */
    static std::string jsonField(const std::string& key,
                                 const std::string& value,
                                 bool   pretty,
                                 int    indent,
                                 bool   trailingComma);

    JsonWriter() = delete;
};
