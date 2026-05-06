#include "PluginExtractor.h"

#include <sstream>
#include <iomanip>

//==============================================================================
PluginInfo PluginExtractor::fromDescription(const juce::PluginDescription& desc)
{
    PluginInfo info;

    // ── Required fields ──────────────────────────────────────────────────────

    // name: prefer descriptiveName if it adds substance, otherwise fall back to name
    const auto rawName        = desc.name.trim();
    const auto rawDescriptive = desc.descriptiveName.trim();

    info.name   = rawName.isNotEmpty()
                    ? rawName.toStdString()
                    : "(unknown)";

    // Keep descriptiveName separate — the JSON writer will include it only when
    // it differs from name (avoids redundant output)
    if (rawDescriptive.isNotEmpty() && rawDescriptive != rawName)
        info.descriptiveName = rawDescriptive.toStdString();

    info.vendor = desc.manufacturerName.trim().isNotEmpty()
                    ? desc.manufacturerName.trim().toStdString()
                    : "(unknown vendor)";

    info.format = normaliseFormatName(desc.pluginFormatName);

    info.path   = desc.fileOrIdentifier.toStdString();

    // ── Optional fields ──────────────────────────────────────────────────────

    if (desc.version.trim().isNotEmpty())
        info.version = desc.version.trim().toStdString();

    // uniqueId is the Steinberg four-char code (VST2) or the hash of the VST3
    // class UID; zero means not set.
    info.uid = uniqueIdToHex(desc.uniqueId);

    if (desc.category.trim().isNotEmpty())
        info.category = desc.category.trim().toStdString();

    return info;
}

//==============================================================================
std::string PluginExtractor::normaliseFormatName(const juce::String& juceFormatName)
{
    const auto upper = juceFormatName.trim().toUpperCase();

    // JUCE reports VST2 as "VST"
    if (upper == "VST")    return "VST2";
    if (upper == "VST3")   return "VST3";
    if (upper == "AAX")    return "AAX";
    if (upper == "AU")     return "AU";   // Audio Unit (macOS)
    if (upper == "LV2")    return "LV2";

    // Unknown format — pass through as-is so the output is still useful
    return juceFormatName.trim().toStdString();
}

//==============================================================================
std::string PluginExtractor::uniqueIdToHex(int id)
{
    if (id == 0)
        return {};

    std::ostringstream oss;
    // VST2 FourCC codes are meaningful as 4 printable chars; output as 8-digit hex
    oss << std::uppercase << std::hex << std::setfill('0') << std::setw(8) << id;
    return oss.str();
}
