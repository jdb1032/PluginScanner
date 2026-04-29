#pragma once

#include <JuceHeader.h>
#include <string>
#include <vector>

//==============================================================================
/**
 * Canonical representation of a single discovered plugin.
 *
 * All fields are plain strings so the struct is trivially serialisable to JSON
 * without pulling in any JUCE types at the serialisation layer.
 */
struct PluginInfo
{
    std::string name;       // required — human-readable plugin name
    std::string vendor;     // required — manufacturer / company name
    std::string format;     // required — "VST2", "VST3", "AAX"
    std::string path;       // required — absolute path to the plugin file / bundle

    std::string version;    // optional — version string (e.g. "14.0.0")
    std::string uid;        // optional — unique identifier (hex string)
    std::string category;   // optional — instrument / effect / …
    std::string descriptiveName; // optional — longer descriptive name if available

    // For deduplication: two entries are the same if all required fields match.
    bool operator==(const PluginInfo& o) const noexcept
    {
        return name == o.name && vendor == o.vendor
            && format == o.format && path == o.path;
    }
};

//==============================================================================
/**
 * PluginExtractor
 *
 * Converts a juce::PluginDescription (produced by JUCE's format-specific
 * scanners) into our canonical PluginInfo struct.
 *
 * This is the ONLY place where JUCE plugin metadata is touched.  All other
 * code works with PluginInfo so that the JUCE dependency stays isolated.
 */
class PluginExtractor
{
public:
    PluginExtractor() = default;
    ~PluginExtractor() = default;

    //--------------------------------------------------------------------------
    /**
     * Convert a juce::PluginDescription into a PluginInfo.
     *
     * The description is produced by JUCE after a successful format-level scan,
     * so every field it reports came from the plugin itself (factory, IPluginFactory
     * for VST3, shell enumeration for WaveShell, etc.) — never from filename heuristics.
     */
    static PluginInfo fromDescription(const juce::PluginDescription& desc);

    //--------------------------------------------------------------------------
    /**
     * Normalise the JUCE format name to the canonical token we use in JSON.
     *
     * JUCE reports:
     *   "VST"   → we emit "VST2"
     *   "VST3"  → we emit "VST3"
     *   "AAX"   → we emit "AAX"
     *   others  → passed through unchanged
     */
    static std::string normaliseFormatName(const juce::String& juceFormatName);

    //--------------------------------------------------------------------------
    /**
     * Convert a JUCE uniqueId (int32) to a zero-padded 8-char hex string.
     * Returns an empty string if the id is zero (i.e., not set).
     */
    static std::string uniqueIdToHex(int id);

private:
    JUCE_DECLARE_NON_COPYABLE(PluginExtractor)
};
