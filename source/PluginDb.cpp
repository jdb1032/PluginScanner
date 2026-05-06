#include "PluginDb.h"

#include <algorithm>
#include <cctype>
#include <regex>

//==============================================================================
// Helpers
//==============================================================================

std::string PluginDb::normalise(const std::string& name)
{
    std::string n = name;

    // Lowercase
    std::transform(n.begin(), n.end(), n.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    // Trim leading/trailing whitespace
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    n.erase(n.begin(), std::find_if(n.begin(), n.end(), notSpace));
    n.erase(std::find_if(n.rbegin(), n.rend(), notSpace).base(), n.end());

    // Strip common channel/variant suffixes so "CLA-76 Mono" matches "CLA-76"
    static const char* kSuffixes[] = {
        " (stereo)", " (mono)", " stereo", " mono",
        " - stereo", " - mono",
        " st", " ms",
        nullptr
    };
    for (int i = 0; kSuffixes[i] != nullptr; ++i)
    {
        const std::string suf(kSuffixes[i]);
        if (n.size() > suf.size() &&
            n.compare(n.size() - suf.size(), suf.size(), suf) == 0)
        {
            n.erase(n.size() - suf.size());
            break;  // only strip one suffix
        }
    }

    return n;
}

void PluginDb::rebuildIndex()
{
    index_.clear();
    for (size_t i = 0; i < entries_.size(); ++i)
        index_[normalise(entries_[i].name)] = i;
}

bool PluginDb::mergeEntry(PluginDbEntry entry)
{
    if (entry.name.empty() || entry.vendor.empty())
        return false;

    const std::string key = normalise(entry.name);
    auto it = index_.find(key);

    if (it == index_.end())
    {
        index_[key] = entries_.size();
        entries_.push_back(std::move(entry));
        return true;
    }

    // Update if we can improve the existing record
    auto& existing = entries_[it->second];
    bool changed = false;

    if ((existing.vendor.empty() || existing.vendor == "(vendor unknown)")
        && !entry.vendor.empty() && entry.vendor != "(vendor unknown)")
    {
        existing.vendor = entry.vendor;
        changed = true;
    }
    if (existing.category.empty() && !entry.category.empty())
    {
        existing.category = entry.category;
        changed = true;
    }
    return changed;
}

//==============================================================================
// Public API
//==============================================================================

void PluginDb::load(const juce::File& dbFile)
{
    entries_.clear();
    index_.clear();
    vendorRules_.clear();

    // 1. Apply built-in vendor rules first (prefix / alias coverage that works
    //    even without vendors-db/ on disk).
    vendorRules_ = builtinVendorRules();

    // 2. Apply built-in plugin-name seed (baseline knowledge)
    for (auto& e : builtinSeed())
        mergeEntry(std::move(e));

    // 3. Try to import from vendors-db/ folder (waves & vendor list files).
    //    Look next to the exe and up to 4 parent levels (handles dev builds).
    {
        juce::File dir = juce::File::getSpecialLocation(
            juce::File::currentExecutableFile).getParentDirectory();

        for (int depth = 0; depth < 5; ++depth)
        {
            juce::File vdbDir = dir.getChildFile("vendors-db");
            if (vdbDir.isDirectory())
            {
                juce::File wf = vdbDir.getChildFile("waves-plugins.json");
                if (wf.existsAsFile())
                    for (auto& e : parseFromScanResult(wf))
                        mergeEntry(std::move(e));

                juce::File af = vdbDir.getChildFile("audio-vendors.json");
                if (af.existsAsFile())
                    for (auto& e : parseFromVendorList(af))
                        mergeEntry(std::move(e));

                break;
            }
            dir = dir.getParentDirectory();
        }
    }

    // 4. Overlay with the saved DB so scan-derived data survives restarts
    if (!dbFile.existsAsFile())
    {
        juce::Logger::writeToLog("[PluginDb] No saved DB found — using seed data ("
                                 + juce::String(entryCount()) + " entries)");
        return;
    }

    auto parsed = juce::JSON::parse(dbFile.loadFileAsString());
    auto* arr   = parsed.getArray();
    if (!arr)
    {
        juce::Logger::writeToLog("[PluginDb] Saved DB is malformed — ignoring.");
        return;
    }

    int loaded = 0;
    for (auto& v : *arr)
    {
        if (auto* obj = v.getDynamicObject())
        {
            PluginDbEntry e;
            e.name     = obj->getProperty("name").toString().toStdString();
            e.vendor   = obj->getProperty("vendor").toString().toStdString();
            e.category = obj->getProperty("category").toString().toStdString();
            if (mergeEntry(std::move(e)))
                ++loaded;
        }
    }

    juce::Logger::writeToLog("[PluginDb] Loaded: " + juce::String(entryCount())
                             + " entries (" + juce::String(loaded) + " new from saved DB)");
}

void PluginDb::save(const juce::File& dbFile) const
{
    juce::String json = "[\n";

    for (size_t i = 0; i < entries_.size(); ++i)
    {
        const auto& e = entries_[i];

        auto esc = [](const std::string& s) -> juce::String
        {
            return juce::String(s).replace("\\", "\\\\").replace("\"", "\\\"");
        };

        json += "  {\"name\": \""     + esc(e.name)     + "\", "
              + "\"vendor\": \""      + esc(e.vendor)    + "\", "
              + "\"category\": \""    + esc(e.category)  + "\"}";

        if (i + 1 < entries_.size()) json += ",";
        json += "\n";
    }

    json += "]\n";
    dbFile.replaceWithText(json);

    juce::Logger::writeToLog("[PluginDb] Saved " + juce::String(entryCount())
                             + " entries to: " + dbFile.getFullPathName());
}

std::optional<PluginDbEntry> PluginDb::lookup(const std::string& name) const
{
    // Fast path: exact (normalised) name match
    auto it = index_.find(normalise(name));
    if (it != index_.end())
        return entries_[it->second];

    // Fallback: infer vendor from prefix / pattern rules.
    // Useful for AAX plugins whose bundle name was never seen in a VST scan.
    const std::string inferred = resolveVendorByRules(name, "");
    if (!inferred.empty())
        return PluginDbEntry{ name, inferred, "" };

    return std::nullopt;
}

bool PluginDb::upsert(const PluginInfo& info)
{
    if (info.name.empty())
        return false;

    std::string vendor = info.vendor;
    if (vendor == "(vendor unknown)")
        vendor.clear();

    // Normalise vendor via alias rules (e.g. "Brainworx" → "Plugin Alliance").
    // Also infer vendor from prefix/pattern when the factory reported nothing.
    const std::string resolved = resolveVendorByRules(info.name, vendor);
    if (!resolved.empty())
        vendor = resolved;

    if (vendor.empty())
        return false;

    PluginDbEntry e;
    e.name     = info.name;
    e.vendor   = vendor;
    e.category = info.category;
    return mergeEntry(std::move(e));
}

//==============================================================================
// Vendor-file parsers
//==============================================================================

std::vector<PluginDbEntry> PluginDb::parseFromScanResult(const juce::File& f)
{
    // Format: [{name, vendor, format, path, version, uid, category, ...}, ...]
    std::vector<PluginDbEntry> out;
    auto parsed = juce::JSON::parse(f.loadFileAsString());
    auto* arr   = parsed.getArray();
    if (!arr) return out;

    for (auto& v : *arr)
    {
        if (auto* obj = v.getDynamicObject())
        {
            PluginDbEntry e;
            e.name     = obj->getProperty("name").toString().toStdString();
            e.vendor   = obj->getProperty("vendor").toString().toStdString();
            e.category = obj->getProperty("category").toString().toStdString();
            if (!e.name.empty() && !e.vendor.empty())
                out.push_back(std::move(e));
        }
    }

    juce::Logger::writeToLog("[PluginDb] Parsed " + juce::String((int)out.size())
                             + " entries from: " + f.getFileName());
    return out;
}

std::vector<PluginDbEntry> PluginDb::parseFromVendorList(const juce::File& f)
{
    // Format: [{vendor, plugins:[...], prefixes:[...], patterns:[...], aliases:[...]}, ...]
    // prefixes / patterns / aliases are optional — missing or empty arrays are fine.
    std::vector<PluginDbEntry> out;
    auto parsed = juce::JSON::parse(f.loadFileAsString());
    auto* arr   = parsed.getArray();
    if (!arr) return out;

    // Helper: read an optional string-array property into a std::vector<std::string>
    auto readStringArray = [](const juce::DynamicObject* obj,
                              const char* key,
                              std::vector<std::string>& dest)
    {
        if (!obj->hasProperty(key)) return;
        if (auto* a = obj->getProperty(key).getArray())
            for (auto& item : *a)
            {
                auto s = item.toString().toStdString();
                if (!s.empty()) dest.push_back(std::move(s));
            }
    };

    // Helper: append src into dst, skipping strings already present
    auto appendUnique = [](std::vector<std::string>& dst,
                           const std::vector<std::string>& src)
    {
        for (const auto& s : src)
            if (std::find(dst.begin(), dst.end(), s) == dst.end())
                dst.push_back(s);
    };

    for (auto& v : *arr)
    {
        auto* obj = v.getDynamicObject();
        if (!obj) continue;

        const std::string vendor = obj->getProperty("vendor").toString().toStdString();
        if (vendor.empty()) continue;

        // ── Plugin-name entries (existing behaviour, unchanged) ──────────────
        if (auto* plugins = obj->getProperty("plugins").getArray())
            for (auto& pv : *plugins)
            {
                auto pname = pv.toString().toStdString();
                if (!pname.empty())
                    out.push_back({ pname, vendor, "" });
            }

        // ── Optional matching rules ─────────────────────────────────────────
        VendorRule rule;
        rule.vendor = vendor;
        readStringArray(obj, "prefixes", rule.prefixes);
        readStringArray(obj, "patterns", rule.patterns);
        readStringArray(obj, "aliases",  rule.aliases);

        const bool hasRules = !rule.prefixes.empty()
                           || !rule.patterns.empty()
                           || !rule.aliases.empty();

        if (hasRules)
        {
            // Merge into an existing rule for this vendor (e.g. from builtins)
            // so neither source overwrites the other.
            bool merged = false;
            for (auto& existing : vendorRules_)
            {
                if (existing.vendor == vendor)
                {
                    appendUnique(existing.prefixes, rule.prefixes);
                    appendUnique(existing.patterns, rule.patterns);
                    appendUnique(existing.aliases,  rule.aliases);
                    merged = true;
                    break;
                }
            }
            if (!merged)
                vendorRules_.push_back(std::move(rule));
        }
    }

    juce::Logger::writeToLog("[PluginDb] Parsed " + juce::String((int)out.size())
                             + " plugin entries from: " + f.getFileName());
    return out;
}

//==============================================================================
// resolveVendorByRules
//==============================================================================
std::string PluginDb::resolveVendorByRules(const std::string& pluginName,
                                            const std::string& currentVendor) const
{
    // ── Case A: vendor string supplied — check aliases only ───────────────────
    // Normalises variant names ("Brainworx", "brainworx GmbH") to the canonical
    // vendor string stored in the rule ("Plugin Alliance").
    if (!currentVendor.empty())
    {
        std::string lv = currentVendor;
        std::transform(lv.begin(), lv.end(), lv.begin(),
                       [](unsigned char c){ return std::tolower(c); });

        for (const auto& rule : vendorRules_)
            for (const auto& alias : rule.aliases)
            {
                std::string la = alias;
                std::transform(la.begin(), la.end(), la.begin(),
                               [](unsigned char c){ return std::tolower(c); });
                if (lv == la)
                    return rule.vendor;   // canonical name found
            }

        return {};   // known vendor, no alias match — leave unchanged
    }

    // ── Case B: no vendor context — infer from plugin name ────────────────────
    // Checked in priority order: prefix first (fast), then regex pattern (slower).
    std::string lowerName = pluginName;
    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                   [](unsigned char c){ return std::tolower(c); });

    for (const auto& rule : vendorRules_)
    {
        // Prefix match (case-insensitive)
        for (const auto& prefix : rule.prefixes)
        {
            std::string lp = prefix;
            std::transform(lp.begin(), lp.end(), lp.begin(),
                           [](unsigned char c){ return std::tolower(c); });

            if (!lp.empty()
                && lowerName.size() >= lp.size()
                && lowerName.compare(0, lp.size(), lp) == 0)
            {
                return rule.vendor;
            }
        }

        // Pattern match (case-insensitive ECMAScript regex on original name)
        for (const auto& pattern : rule.patterns)
        {
            try
            {
                const std::regex re(pattern, std::regex_constants::icase);
                if (std::regex_search(pluginName, re))
                    return rule.vendor;
            }
            catch (const std::regex_error&)
            {
                // Silently skip malformed patterns — bad JSON shouldn't crash the app
            }
        }
    }

    return {};
}

//==============================================================================
// Built-in vendor rules
// Hard-coded prefix / alias coverage so the rules work even in deployed builds
// where vendors-db/ is absent.  The JSON files supplement (and deduplicate) these.
//==============================================================================
std::vector<PluginDb::VendorRule> PluginDb::builtinVendorRules()
{
    return {
        {
            "Plugin Alliance",
            { "bx_" },                    // bx_console, bx_digital, bx_saturator, …
            {},
            { "Brainworx", "brainworx GmbH", "Plugin Alliance GmbH" }
        },
        {
            "iZotope",
            {},
            { "^IZ[A-Za-z]" },            // IZNectar, IZInsight2, IZOzone, …
            { "iZotope, Inc.", "iZotope Inc", "iZotope Inc." }
        },
        {
            "Waves",
            {},
            {},
            { "Waves Audio", "Waves Audio Ltd", "Waves Audio Ltd." }
        },
        {
            "Antares",
            {},
            {},
            { "Antares Audio Technologies", "Antares Tech" }
        },
        {
            "Universal Audio",
            {},
            {},
            { "UAD", "Universal Audio Inc", "Universal Audio Inc." }
        },
    };
}

//==============================================================================
// Built-in seed
// ~300 entries covering the major AAX vendors. Scan results will supplement
// this automatically over time.
//==============================================================================
std::vector<PluginDbEntry> PluginDb::builtinSeed()
{
    return {
        // ── FabFilter ────────────────────────────────────────────────────────
        { "Pro-Q 4",         "FabFilter", "Fx|EQ" },
        { "Pro-Q 3",         "FabFilter", "Fx|EQ" },
        { "Pro-Q 2",         "FabFilter", "Fx|EQ" },
        { "Pro-C 2",         "FabFilter", "Fx|Dynamics" },
        { "Pro-L 2",         "FabFilter", "Fx|Dynamics" },
        { "Pro-MB",          "FabFilter", "Fx|Dynamics" },
        { "Pro-DS",          "FabFilter", "Fx|Dynamics" },
        { "Pro-G",           "FabFilter", "Fx|Dynamics" },
        { "Pro-R",           "FabFilter", "Fx|Reverb" },
        { "Pro-R 2",         "FabFilter", "Fx|Reverb" },
        { "Saturn 2",        "FabFilter", "Fx|Distortion" },
        { "Timeless 3",      "FabFilter", "Fx|Delay" },
        { "Volcano 3",       "FabFilter", "Fx|Filter" },
        { "Twin 3",          "FabFilter", "Instrument|Synth" },
        { "One",             "FabFilter", "Instrument|Synth" },
        { "Micro",           "FabFilter", "Fx|Utility" },
        { "Simplon",         "FabFilter", "Fx|Filter" },

        // ── iZotope ──────────────────────────────────────────────────────────
        { "Ozone 10",                      "iZotope", "Fx|Mastering" },
        { "Ozone 9",                       "iZotope", "Fx|Mastering" },
        { "Ozone 10 Equalizer",            "iZotope", "Fx|EQ" },
        { "Ozone 10 Imager",               "iZotope", "Fx|Stereo" },
        { "Ozone 10 Dynamics",             "iZotope", "Fx|Dynamics" },
        { "Ozone 10 Maximizer",            "iZotope", "Fx|Dynamics" },
        { "Ozone 10 Vintage EQ",           "iZotope", "Fx|EQ" },
        { "Ozone 10 Vintage Limiter",      "iZotope", "Fx|Dynamics" },
        { "Ozone 10 Vintage Tape",         "iZotope", "Fx|Tape" },
        { "Neutron 4",                     "iZotope", "Fx|Mixing" },
        { "Neutron 3",                     "iZotope", "Fx|Mixing" },
        { "Neutron Equalizer",             "iZotope", "Fx|EQ" },
        { "Neutron Compressor",            "iZotope", "Fx|Dynamics" },
        { "Neutron Transient Shaper",      "iZotope", "Fx|Dynamics" },
        { "Neutron Exciter",               "iZotope", "Fx|Enhancement" },
        { "Neutron Gate",                  "iZotope", "Fx|Dynamics" },
        { "RX 10",                         "iZotope", "Fx|Restoration" },
        { "RX 10 De-noise",                "iZotope", "Fx|Restoration" },
        { "RX 10 De-click",                "iZotope", "Fx|Restoration" },
        { "RX 10 De-clip",                 "iZotope", "Fx|Restoration" },
        { "RX 10 De-reverb",               "iZotope", "Fx|Restoration" },
        { "RX 10 Dialogue Isolate",        "iZotope", "Fx|Restoration" },
        { "RX 10 Spectral Repair",         "iZotope", "Fx|Restoration" },
        { "RX 10 Voice De-noise",          "iZotope", "Fx|Restoration" },
        { "RX 10 Music Rebalance",         "iZotope", "Fx|Restoration" },
        { "Nectar 4",                      "iZotope", "Fx|Vocal" },
        { "VocalSynth 2",                  "iZotope", "Fx|Vocal" },
        { "Insight 2",                     "iZotope", "Fx|Metering" },
        { "Tonal Balance Control 2",       "iZotope", "Fx|Analysis" },
        { "Stutter Edit 2",                "iZotope", "Fx|Creative" },
        { "Trash 2",                       "iZotope", "Fx|Distortion" },
        { "DDLY",                          "iZotope", "Fx|Delay" },
        { "Imager 2",                      "iZotope", "Fx|Stereo" },
        { "Relay",                         "iZotope", "Fx|Utility" },
        { "RX Loudness Control",           "iZotope", "Fx|Metering" },

        // ── Soundtoys ────────────────────────────────────────────────────────
        { "Decapitator",        "Soundtoys", "Fx|Distortion" },
        { "EchoBoy",            "Soundtoys", "Fx|Delay" },
        { "EchoBoy Jr",         "Soundtoys", "Fx|Delay" },
        { "Little AlterBoy",    "Soundtoys", "Fx|Vocal" },
        { "Crystallizer",       "Soundtoys", "Fx|Delay" },
        { "FilterFreak 1",      "Soundtoys", "Fx|Filter" },
        { "FilterFreak 2",      "Soundtoys", "Fx|Filter" },
        { "PhaseMistress",      "Soundtoys", "Fx|Modulation" },
        { "Tremolator",         "Soundtoys", "Fx|Modulation" },
        { "Radiator",           "Soundtoys", "Fx|Distortion" },
        { "Little Radiator",    "Soundtoys", "Fx|Distortion" },
        { "Devil-Loc",          "Soundtoys", "Fx|Dynamics" },
        { "Devil-Loc Deluxe",   "Soundtoys", "Fx|Dynamics" },
        { "PrimalTap",          "Soundtoys", "Fx|Delay" },
        { "Little PrimalTap",   "Soundtoys", "Fx|Delay" },
        { "SuperPlate",         "Soundtoys", "Fx|Reverb" },
        { "Little Plate",       "Soundtoys", "Fx|Reverb" },
        { "MicroShift",         "Soundtoys", "Fx|Modulation" },
        { "Little MicroShift",  "Soundtoys", "Fx|Modulation" },
        { "Sie-Q",              "Soundtoys", "Fx|EQ" },
        { "PanMan",             "Soundtoys", "Fx|Modulation" },
        { "Effect Rack",        "Soundtoys", "Fx|Modular" },

        // ── Valhalla DSP ─────────────────────────────────────────────────────
        { "Valhalla VintageVerb",    "Valhalla DSP", "Fx|Reverb" },
        { "Valhalla Room",           "Valhalla DSP", "Fx|Reverb" },
        { "Valhalla Plate",          "Valhalla DSP", "Fx|Reverb" },
        { "Valhalla Delay",          "Valhalla DSP", "Fx|Delay" },
        { "Valhalla Supermassive",   "Valhalla DSP", "Fx|Reverb" },
        { "Valhalla Shimmer",        "Valhalla DSP", "Fx|Reverb" },
        { "Valhalla SpaceModulator", "Valhalla DSP", "Fx|Modulation" },
        { "Valhalla uberMod",        "Valhalla DSP", "Fx|Modulation" },
        { "Valhalla FreqEcho",       "Valhalla DSP", "Fx|Delay" },

        // ── Slate Digital ─────────────────────────────────────────────────────
        // VMR is the modular host; modules below load only inside VMR.
        // They share the VMR AAX bundle — flattened here so AAX bundle-name
        // lookup matches the host and individual module names.
        { "Virtual Mix Rack",           "Slate Digital", "Fx|Modular" },
        { "FG-X2",                      "Slate Digital", "Fx|Mastering" },
        { "FG-X",                       "Slate Digital", "Fx|Mastering" },
        { "Fresh Air",                  "Slate Digital", "Fx|EQ" },
        { "Virtual Tape Machines",      "Slate Digital", "Fx|Tape" },
        { "Virtual Buss Compressors",   "Slate Digital", "Fx|Dynamics" },
        { "MetaTune",                   "Slate Digital", "Fx|Pitch" },
        { "VerbSuite Classics",         "Slate Digital", "Fx|Reverb" },
        { "AirEQ",                      "Slate Digital", "Fx|EQ" },
        { "Revival",                    "Slate Digital", "Fx|Enhancement" },
        { "Dragon Fire",                "Slate Digital", "Fx|Distortion" },
        // VMR modules (shown within VMR; some also have standalone AAX wrappers)
        { "FG-116",                     "Slate Digital", "Fx|Dynamics" },
        { "FG-401",                     "Slate Digital", "Fx|Dynamics" },
        { "FG-N",                       "Slate Digital", "Fx|EQ" },
        { "FG-S",                       "Slate Digital", "Fx|EQ" },
        { "FG-2A",                      "Slate Digital", "Fx|Dynamics" },
        { "FG-Stress",                  "Slate Digital", "Fx|Dynamics" },
        { "RC-Tube",                    "Slate Digital", "Fx|Dynamics" },
        { "Infinity EQ",                "Slate Digital", "Fx|EQ" },
        { "Grit",                       "Slate Digital", "Fx|Distortion" },
        { "Trigger 2",                  "Slate Digital", "Fx|Drums" },

        // ── Plugin Alliance / Brainworx ───────────────────────────────────────
        { "bx_console SSL 4000 G",           "Plugin Alliance", "Fx|Channel Strip" },
        { "bx_console SSL 4000 E",           "Plugin Alliance", "Fx|Channel Strip" },
        { "bx_console AMEK 9099",            "Plugin Alliance", "Fx|Channel Strip" },
        { "bx_console Focusrite SC",         "Plugin Alliance", "Fx|Channel Strip" },
        { "bx_console N",                    "Plugin Alliance", "Fx|Channel Strip" },
        { "bx_saturator V2",                 "Plugin Alliance", "Fx|Saturation" },
        { "bx_limiter True Peak",            "Plugin Alliance", "Fx|Dynamics" },
        { "bx_masterdesk",                   "Plugin Alliance", "Fx|Mastering" },
        { "bx_masterdesk Classic",           "Plugin Alliance", "Fx|Mastering" },
        { "bx_digital V3",                   "Plugin Alliance", "Fx|EQ" },
        { "bx_ozone 500",                    "Plugin Alliance", "Fx|EQ" },
        { "bx_opto",                         "Plugin Alliance", "Fx|Dynamics" },
        { "bx_tonebox",                      "Plugin Alliance", "Fx|Creative" },
        { "Elysia alpha compressor",         "Plugin Alliance", "Fx|Dynamics" },
        { "Elysia mpressor",                 "Plugin Alliance", "Fx|Dynamics" },
        { "Elysia niveau filter",            "Plugin Alliance", "Fx|EQ" },
        { "Elysia museq",                    "Plugin Alliance", "Fx|EQ" },
        { "Elysia MAGNUM-K",                 "Plugin Alliance", "Fx|Dynamics" },
        { "Maag EQ4",                        "Plugin Alliance", "Fx|EQ" },
        { "Maag EQ2",                        "Plugin Alliance", "Fx|EQ" },
        { "SPL Transient Designer Plus",     "Plugin Alliance", "Fx|Dynamics" },
        { "SPL Attacker Plus",               "Plugin Alliance", "Fx|Dynamics" },
        { "SPL Vitalizer MK2-T",             "Plugin Alliance", "Fx|Enhancement" },
        { "Shadow Hills Mastering Compressor","Plugin Alliance","Fx|Dynamics" },
        { "Vertigo VSC-2",                   "Plugin Alliance", "Fx|Dynamics" },
        { "Vertigo VSM-3",                   "Plugin Alliance", "Fx|Saturation" },
        { "Black Box HG-2",                  "Plugin Alliance", "Fx|Saturation" },
        { "Lindell Audio 80 Series",         "Plugin Alliance", "Fx|Channel Strip" },
        { "Lindell 50 Series",               "Plugin Alliance", "Fx|Channel Strip" },
        { "Lindell 7X-500",                  "Plugin Alliance", "Fx|Dynamics" },
        { "Noveltech Character",             "Plugin Alliance", "Fx|Enhancement" },
        { "ADPTR STREAMLINER",               "Plugin Alliance", "Fx|Utility" },
        { "Fiedler Audio Stage",             "Plugin Alliance", "Fx|Spatial" },

        // ── Softube ───────────────────────────────────────────────────────────
        { "Tape",                         "Softube", "Fx|Tape" },
        { "Saturation Knob",              "Softube", "Fx|Saturation" },
        { "Weiss Compressor/Limiter",     "Softube", "Fx|Dynamics" },
        { "Weiss EQ1",                    "Softube", "Fx|EQ" },
        { "Weiss DS1-MK3",                "Softube", "Fx|Dynamics" },
        { "Console 1 Channel",            "Softube", "Fx|Channel Strip" },
        { "Summit Audio TLA-100A",        "Softube", "Fx|Dynamics" },
        { "FET Compressor Mk II",         "Softube", "Fx|Dynamics" },
        { "Valley People Dyna-mite",      "Softube", "Fx|Dynamics" },
        { "Tube-Tech CL 1B Mk II",        "Softube", "Fx|Dynamics" },
        { "Tube-Tech ME 1B",              "Softube", "Fx|EQ" },
        { "Spring Reverb",                "Softube", "Fx|Reverb" },
        { "Harmonics",                    "Softube", "Fx|Saturation" },
        { "Trident A-Range",              "Softube", "Fx|EQ" },
        { "Chandler Limited Germanium",   "Softube", "Fx|Dynamics" },
        { "TSAR-1",                       "Softube", "Fx|Reverb" },
        { "TSAR-1R",                      "Softube", "Fx|Reverb" },

        // ── Antares ───────────────────────────────────────────────────────────
        { "Auto-Tune Pro",         "Antares", "Fx|Pitch" },
        { "Auto-Tune Pro X",       "Antares", "Fx|Pitch" },
        { "Auto-Tune EFX+",        "Antares", "Fx|Pitch" },
        { "Auto-Tune Access",      "Antares", "Fx|Pitch" },
        { "Auto-Tune Artist",      "Antares", "Fx|Pitch" },
        { "Auto-Tune Vocal Studio","Antares", "Fx|Pitch" },
        { "AVOX",                  "Antares", "Fx|Vocal" },
        { "Choir",                 "Antares", "Fx|Vocal" },
        { "Harmony Engine Evo",    "Antares", "Fx|Vocal" },
        { "Mutator Evo",           "Antares", "Fx|Vocal" },
        { "Aspire Evo",            "Antares", "Fx|Vocal" },
        { "Mic Mod EFX",           "Antares", "Fx|Modeling" },
        { "PUNCH",                 "Antares", "Fx|Dynamics" },

        // ── Celemony ─────────────────────────────────────────────────────────
        { "Melodyne 5 Essential",  "Celemony", "Fx|Pitch" },
        { "Melodyne 5 Assistant",  "Celemony", "Fx|Pitch" },
        { "Melodyne 5 Editor",     "Celemony", "Fx|Pitch" },
        { "Melodyne 5 Studio",     "Celemony", "Fx|Pitch" },
        { "Melodyne",              "Celemony", "Fx|Pitch" },

        // ── SoundRadix ────────────────────────────────────────────────────────
        { "Auto-Align 2",          "SoundRadix", "Fx|Utility" },
        { "Auto-Align Post",       "SoundRadix", "Fx|Utility" },
        { "Drum Leveler",          "SoundRadix", "Fx|Dynamics" },
        { "Pi",                    "SoundRadix", "Fx|Dynamics" },
        { "Powair",                "SoundRadix", "Fx|Dynamics" },
        { "SurferEQ 2",            "SoundRadix", "Fx|EQ" },

        // ── McDSP ─────────────────────────────────────────────────────────────
        { "ML4000",                "McDSP", "Fx|Dynamics" },
        { "6020 Ultimate EQ",      "McDSP", "Fx|EQ" },
        { "6030 Ultimate Compressor","McDSP","Fx|Dynamics" },
        { "6034 Ultimate Multi-Band","McDSP","Fx|Dynamics" },
        { "4020 Retro EQ",         "McDSP", "Fx|EQ" },
        { "4030 Retro Compressor", "McDSP", "Fx|Dynamics" },
        { "AE400 Active EQ",       "McDSP", "Fx|EQ" },
        { "SA-2 Dialog Processor", "McDSP", "Fx|Utility" },
        { "SA-3 Noise Reduction",  "McDSP", "Fx|Restoration" },
        { "DE555 De-Esser",        "McDSP", "Fx|Dynamics" },
        { "Revolver",              "McDSP", "Fx|Reverb" },
        { "Channel G",             "McDSP", "Fx|Channel Strip" },
        { "Futzbox",               "McDSP", "Fx|Creative" },
        { "FRG-4000 HD EQ",        "McDSP", "Fx|EQ" },
        { "EC-300 Echo Collection","McDSP", "Fx|Delay" },

        // ── Exponential Audio ─────────────────────────────────────────────────
        { "PhoenixVerb",   "Exponential Audio", "Fx|Reverb" },
        { "R2",            "Exponential Audio", "Fx|Reverb" },
        { "R4",            "Exponential Audio", "Fx|Reverb" },
        { "Stratus",       "Exponential Audio", "Fx|Reverb" },
        { "Symphony",      "Exponential Audio", "Fx|Reverb" },
        { "Nimbus",        "Exponential Audio", "Fx|Reverb" },
        { "Excalibur",     "Exponential Audio", "Fx|Modulation" },
        { "M-Reverb",      "Exponential Audio", "Fx|Reverb" },

        // ── Avid (Pro Tools built-in) ─────────────────────────────────────────
        { "EQ3 1-Band",           "Avid", "Fx|EQ" },
        { "EQ3 4-Band",           "Avid", "Fx|EQ" },
        { "EQ3 7-Band",           "Avid", "Fx|EQ" },
        { "Dynamics III",         "Avid", "Fx|Dynamics" },
        { "BF-3 Flanger",         "Avid", "Fx|Modulation" },
        { "BF-76 Compressor",     "Avid", "Fx|Dynamics" },
        { "ChannelStrip",         "Avid", "Fx|Channel Strip" },
        { "Dyn3 Compressor/Limiter","Avid","Fx|Dynamics" },
        { "Dyn3 De-Esser",        "Avid", "Fx|Dynamics" },
        { "Dyn3 Expander/Gate",   "Avid", "Fx|Dynamics" },
        { "ReVibe II",            "Avid", "Fx|Reverb" },
        { "D-Verb",               "Avid", "Fx|Reverb" },
        { "Lo-Fi",                "Avid", "Fx|Creative" },
        { "AIR Multi-Delay",      "Avid", "Fx|Delay" },
        { "AIR Reverb",           "Avid", "Fx|Reverb" },
        { "AIR Chorus",           "Avid", "Fx|Modulation" },
        { "AIR Flanger",          "Avid", "Fx|Modulation" },
        { "AIR Phaser",           "Avid", "Fx|Modulation" },
        { "AIR Frequency Shifter","Avid", "Fx|Modulation" },
        { "AIR Non-Linear Reverb","Avid", "Fx|Reverb" },
        { "AIR Dynamic Delay",    "Avid", "Fx|Delay" },
        { "AIR Talkbox",          "Avid", "Fx|Vocal" },
        { "AIR Vintage Filter",   "Avid", "Fx|Filter" },
        { "AIR Kill EQ",          "Avid", "Fx|EQ" },

        // ── SSL Native ────────────────────────────────────────────────────────
        { "SSL Native Bus Compressor 2",  "Solid State Logic", "Fx|Dynamics" },
        { "SSL Native Channel Strip 2",   "Solid State Logic", "Fx|Channel Strip" },
        { "SSL Native Vocalstrip 2",      "Solid State Logic", "Fx|Channel Strip" },
        { "SSL Native Drumstrip",         "Solid State Logic", "Fx|Channel Strip" },
        { "SSL Native X-EQ 2",            "Solid State Logic", "Fx|EQ" },
        { "SSL Native X-Comp",            "Solid State Logic", "Fx|Dynamics" },
        { "SSL Native X-Saturator",       "Solid State Logic", "Fx|Saturation" },
        { "SSL Native X-ValveComp",       "Solid State Logic", "Fx|Dynamics" },
        { "SSL Native 4K B Channel",      "Solid State Logic", "Fx|Channel Strip" },
        { "SSL Native 4K E Channel",      "Solid State Logic", "Fx|Channel Strip" },
        { "SSL Native 9000 J Channel",    "Solid State Logic", "Fx|Channel Strip" },
        { "SSL 360 Degrees",              "Solid State Logic", "Fx|Utility" },

        // ── Sonnox ────────────────────────────────────────────────────────────
        { "Oxford EQ",              "Sonnox", "Fx|EQ" },
        { "Oxford Dynamics",        "Sonnox", "Fx|Dynamics" },
        { "Oxford Reverb",          "Sonnox", "Fx|Reverb" },
        { "Oxford TransMod",        "Sonnox", "Fx|Dynamics" },
        { "Oxford Inflator",        "Sonnox", "Fx|Dynamics" },
        { "Oxford Limiter V2",      "Sonnox", "Fx|Dynamics" },
        { "Oxford SuprEsser",       "Sonnox", "Fx|Dynamics" },
        { "Oxford Envolution",      "Sonnox", "Fx|Dynamics" },
        { "Oxford Claro",           "Sonnox", "Fx|EQ" },

        // ── Eventide ─────────────────────────────────────────────────────────
        { "Blackhole",           "Eventide", "Fx|Reverb" },
        { "H3000 Factory",       "Eventide", "Fx|Creative" },
        { "H910 Harmonizer",     "Eventide", "Fx|Pitch" },
        { "H949 Harmonizer",     "Eventide", "Fx|Pitch" },
        { "UltraReverb",         "Eventide", "Fx|Reverb" },
        { "Physion",             "Eventide", "Fx|Creative" },
        { "SplitEQ",             "Eventide", "Fx|EQ" },
        { "Elevate Bundle",      "Eventide", "Fx|Mastering" },
        { "Quadravox",           "Eventide", "Fx|Pitch" },
        { "Omnipressor",         "Eventide", "Fx|Dynamics" },
        { "Tverb",               "Eventide", "Fx|Reverb" },
        { "2016 Stereo Room",    "Eventide", "Fx|Reverb" },
        { "EChannel",            "Eventide", "Fx|Channel Strip" },
        { "MangledVerb",         "Eventide", "Fx|Reverb" },
        { "Instant Phaser Mk II","Eventide", "Fx|Modulation" },
        { "Instant Flanger Mk II","Eventide","Fx|Modulation" },

        // ── Nugen Audio ───────────────────────────────────────────────────────
        { "Halo Downmix",        "Nugen Audio", "Fx|Utility" },
        { "Halo Upmix",          "Nugen Audio", "Fx|Utility" },
        { "SigMod",              "Nugen Audio", "Fx|Utility" },
        { "Monofilter",          "Nugen Audio", "Fx|Utility" },
        { "Stereoplacer",        "Nugen Audio", "Fx|Stereo" },
        { "ISL 2",               "Nugen Audio", "Fx|Dynamics" },
        { "VisLM-H 2",           "Nugen Audio", "Fx|Metering" },
        { "MasterCheck Pro",     "Nugen Audio", "Fx|Mastering" },
        { "Paragon ST",          "Nugen Audio", "Fx|Reverb" },
        { "Paragon",             "Nugen Audio", "Fx|Reverb" },
        { "SEQ-S",               "Nugen Audio", "Fx|EQ" },
        { "Stereoizer",          "Nugen Audio", "Fx|Stereo" },

        // ── Zynaptiq ─────────────────────────────────────────────────────────
        { "UNMIX::DRUMS",        "Zynaptiq", "Fx|Restoration" },
        { "PITCHMAP",            "Zynaptiq", "Fx|Pitch" },
        { "WORMHOLE",            "Zynaptiq", "Fx|Creative" },
        { "ADAPTIVERB",          "Zynaptiq", "Fx|Reverb" },
        { "UNFILTER",            "Zynaptiq", "Fx|Restoration" },
        { "MORPH",               "Zynaptiq", "Fx|Creative" },

        // ── Empirical Labs ────────────────────────────────────────────────────
        { "FATSO Jr",            "Empirical Labs", "Fx|Dynamics" },
        { "FATSO Sr",            "Empirical Labs", "Fx|Dynamics" },
        { "Distressor",          "Empirical Labs", "Fx|Dynamics" },
        { "EL-8 Distressor",     "Empirical Labs", "Fx|Dynamics" },
        { "EL7 FATSO",           "Empirical Labs", "Fx|Dynamics" },
        { "The Arouser",         "Empirical Labs", "Fx|Dynamics" },

        // ── McDSP (more) ──────────────────────────────────────────────────────
        { "Synthesizer One",     "McDSP", "Instrument|Synth" },

        // ── MeldaProduction ───────────────────────────────────────────────────
        { "MEqualizer",          "MeldaProduction", "Fx|EQ" },
        { "MCompressor",         "MeldaProduction", "Fx|Dynamics" },
        { "MLimiter",            "MeldaProduction", "Fx|Dynamics" },
        { "MStereoSpread",       "MeldaProduction", "Fx|Stereo" },
        { "MReverb",             "MeldaProduction", "Fx|Reverb" },
        { "MAutoPitch",          "MeldaProduction", "Fx|Pitch" },
        { "MSpectralDynamics",   "MeldaProduction", "Fx|Dynamics" },
        { "MXXX",                "MeldaProduction", "Fx|Modular" },
        { "MAutoEqualizer",      "MeldaProduction", "Fx|EQ" },

        // ── Massenburg DesignWorks ────────────────────────────────────────────
        { "MDW EQ5",                   "Massenburg DesignWorks", "Fx|EQ" },
        { "MDW EQ5 Hi-Resolution",     "Massenburg DesignWorks", "Fx|EQ" },
        { "MDW Hi-Resolution Parametric EQ","Massenburg DesignWorks","Fx|EQ" },

        // ── PSP Audioware ─────────────────────────────────────────────────────
        { "PSP Vintage Warmer 2",  "PSP Audioware", "Fx|Dynamics" },
        { "PSP InfiniStrip",       "PSP Audioware", "Fx|Channel Strip" },
        { "PSP 2445 EMT",          "PSP Audioware", "Fx|Reverb" },
        { "PSP auralControl",      "PSP Audioware", "Fx|Stereo" },
        { "PSP N2O",               "PSP Audioware", "Fx|Modulation" },
        { "PSP MasterQ2",          "PSP Audioware", "Fx|EQ" },
        { "PSP Xenon",             "PSP Audioware", "Fx|Dynamics" },
        { "PSP Busspressor",       "PSP Audioware", "Fx|Dynamics" },

        // ── UAD Native (UADx) ─────────────────────────────────────────────────
        { "UA 1176 Classic Limiter",        "Universal Audio", "Fx|Dynamics" },
        { "UA 1176 Rev A",                  "Universal Audio", "Fx|Dynamics" },
        { "UA LA-2A Classic",               "Universal Audio", "Fx|Dynamics" },
        { "UA LA-2",                        "Universal Audio", "Fx|Dynamics" },
        { "UA LA-3A",                       "Universal Audio", "Fx|Dynamics" },
        { "UA API 550A",                    "Universal Audio", "Fx|EQ" },
        { "UA API 550B",                    "Universal Audio", "Fx|EQ" },
        { "UA API 560",                     "Universal Audio", "Fx|EQ" },
        { "UA API 2500",                    "Universal Audio", "Fx|Dynamics" },
        { "UA Neve 1073",                   "Universal Audio", "Fx|EQ" },
        { "UA Neve 33609",                  "Universal Audio", "Fx|Dynamics" },
        { "UA Neve 88RS",                   "Universal Audio", "Fx|Channel Strip" },
        { "UA Pultec EQP-1A",               "Universal Audio", "Fx|EQ" },
        { "UA Pultec Pro Low Frequency EQ", "Universal Audio", "Fx|EQ" },
        { "UA EMT 140",                     "Universal Audio", "Fx|Reverb" },
        { "UA Capitol Chambers",            "Universal Audio", "Fx|Reverb" },
        { "UA Fairchild 670",               "Universal Audio", "Fx|Dynamics" },
        { "UA Fairchild 660",               "Universal Audio", "Fx|Dynamics" },
        { "UA Manley Massive Passive",      "Universal Audio", "Fx|EQ" },
        { "UA Manley Variable Mu",          "Universal Audio", "Fx|Dynamics" },
        { "UA Ampex ATR-102",               "Universal Audio", "Fx|Tape" },
        { "UA Studer A800",                 "Universal Audio", "Fx|Tape" },
        { "UA Ocean Way Studios",           "Universal Audio", "Fx|Reverb" },
        { "UA SSL 4000 E Channel Strip",    "Universal Audio", "Fx|Channel Strip" },
        { "UA SSL 4000 G Bus Compressor",   "Universal Audio", "Fx|Dynamics" },

        // ── IK Multimedia ─────────────────────────────────────────────────────
        { "T-RackS 5",               "IK Multimedia", "Fx|Mastering" },
        { "AmpliTube 5",             "IK Multimedia", "Instrument|Guitar" },
        { "MixBox",                  "IK Multimedia", "Fx|Channel Strip" },
        { "SampleTank 4",            "IK Multimedia", "Instrument|Sampler" },
        { "TONEX",                   "IK Multimedia", "Instrument|Guitar" },
        { "Lurssen Mastering Console","IK Multimedia","Fx|Mastering" },

        // ── Arturia ───────────────────────────────────────────────────────────
        { "Pigments 4",         "Arturia", "Instrument|Synth" },
        { "Analog Lab V",       "Arturia", "Instrument|Synth" },
        { "Mini V3",            "Arturia", "Instrument|Synth" },
        { "CS-80 V4",           "Arturia", "Instrument|Synth" },
        { "DX7 V",              "Arturia", "Instrument|Synth" },
        { "Jup-8 V4",           "Arturia", "Instrument|Synth" },
        { "Stage-73 V2",        "Arturia", "Instrument|Keys" },
        { "Rev PLATE-140",      "Arturia", "Fx|Reverb" },
        { "Tape MELLO-FI",      "Arturia", "Fx|Tape" },
        { "Bus FORCE",          "Arturia", "Fx|Dynamics" },
        { "Comp TUBE-STA",      "Arturia", "Fx|Dynamics" },
        { "Dist TUBE-CULTURE",  "Arturia", "Fx|Distortion" },
        { "Pre 1973",           "Arturia", "Fx|Preamp" },
        { "Pre TridA",          "Arturia", "Fx|Preamp" },
        { "EQ SITRAL-295",      "Arturia", "Fx|EQ" },
        { "Comp VCA-65",        "Arturia", "Fx|Dynamics" },

        // ── Native Instruments ────────────────────────────────────────────────
        { "Massive",             "Native Instruments", "Instrument|Synth" },
        { "Massive X",           "Native Instruments", "Instrument|Synth" },
        { "Kontakt 7",           "Native Instruments", "Instrument|Sampler" },
        { "Kontakt 6",           "Native Instruments", "Instrument|Sampler" },
        { "FM8",                 "Native Instruments", "Instrument|Synth" },
        { "Absynth 5",           "Native Instruments", "Instrument|Synth" },
        { "Guitar Rig 6 Pro",    "Native Instruments", "Instrument|Guitar" },
        { "RC 24",               "Native Instruments", "Fx|Reverb" },
        { "RC 48",               "Native Instruments", "Fx|Reverb" },
        { "Supercharger GT",     "Native Instruments", "Fx|Dynamics" },
        { "Solid Bus Comp",      "Native Instruments", "Fx|Dynamics" },
        { "Solid EQ",            "Native Instruments", "Fx|EQ" },
        { "Solid Dynamics",      "Native Instruments", "Fx|Dynamics" },
        { "Passive EQ",          "Native Instruments", "Fx|EQ" },
        { "Transient Master",    "Native Instruments", "Fx|Dynamics" },
        { "Driver",              "Native Instruments", "Fx|Distortion" },

        // ── Xfer Records ─────────────────────────────────────────────────────
        { "Serum",               "Xfer Records", "Instrument|Synth" },
        { "LFO Tool",            "Xfer Records", "Fx|Modulation" },
        { "Cthulhu",             "Xfer Records", "Instrument|MIDI" },
        { "OTT",                 "Xfer Records", "Fx|Dynamics" },
        { "Dimension Expander",  "Xfer Records", "Fx|Stereo" },

        // ── Waves (core list — supplemented by waves-plugins.json) ──────────
        { "L1 Ultramaximizer",                "Waves", "Fx|Dynamics" },
        { "L2 Ultramaximizer",                "Waves", "Fx|Dynamics" },
        { "L3 Multimaximizer",                "Waves", "Fx|Dynamics" },
        { "L3-16 Multimaximizer",             "Waves", "Fx|Dynamics" },
        { "C1 Compressor",                    "Waves", "Fx|Dynamics" },
        { "C4 Multiband",                     "Waves", "Fx|Dynamics" },
        { "C6 Multiband Compressor",          "Waves", "Fx|Dynamics" },
        { "Q10 Paragraphic EQ",               "Waves", "Fx|EQ" },
        { "SSL G-Master Bus Compressor",      "Waves", "Fx|Dynamics" },
        { "SSL E-Channel",                    "Waves", "Fx|Channel Strip" },
        { "SSL EV2 Channel",                  "Waves", "Fx|Channel Strip" },
        { "H-Delay Hybrid Delay",             "Waves", "Fx|Delay" },
        { "H-Reverb Long Reverb",             "Waves", "Fx|Reverb" },
        { "H-EQ Hybrid Equalizer",            "Waves", "Fx|EQ" },
        { "H-Comp Hybrid Compressor",         "Waves", "Fx|Dynamics" },
        { "F6 Floating-Band Dynamic EQ",      "Waves", "Fx|EQ" },
        { "Renaissance Compressor",           "Waves", "Fx|Dynamics" },
        { "Renaissance EQ",                   "Waves", "Fx|EQ" },
        { "Renaissance Vox",                  "Waves", "Fx|Vocal" },
        { "Vocal Rider",                      "Waves", "Fx|Vocal" },
        { "Bass Rider",                       "Waves", "Fx|Dynamics" },
        { "Waves Tune Real-Time",             "Waves", "Fx|Pitch" },
        { "OVox Vocal ReSynthesis",           "Waves", "Fx|Vocal" },
        { "CLA-2A Compressor/Limiter",        "Waves", "Fx|Dynamics" },
        { "CLA-3A Compressor/Limiter",        "Waves", "Fx|Dynamics" },
        { "CLA-76 Compressor/Limiter",        "Waves", "Fx|Dynamics" },
        { "CLA-4A Compressor/Limiter",        "Waves", "Fx|Dynamics" },
        { "CLA Vocals",                       "Waves", "Fx|Vocal" },
        { "API-550A",                         "Waves", "Fx|EQ" },
        { "API-550B",                         "Waves", "Fx|EQ" },
        { "API-560",                          "Waves", "Fx|EQ" },
        { "API-2500",                         "Waves", "Fx|Dynamics" },
        { "Neve 33609",                       "Waves", "Fx|Dynamics" },
        { "Neve 1073",                        "Waves", "Fx|EQ" },
        { "Neve 1081",                        "Waves", "Fx|EQ" },
        { "Neve 88RS Channel Strip",          "Waves", "Fx|Channel Strip" },
        { "Abbey Road Saturator",             "Waves", "Fx|Saturation" },
        { "Abbey Road Chambers",              "Waves", "Fx|Reverb" },
        { "Abbey Road Reverb Plates",         "Waves", "Fx|Reverb" },
        { "Abbey Road TG Mastering Chain",    "Waves", "Fx|Mastering" },
        { "Kramer Master Tape",               "Waves", "Fx|Tape" },
        { "J37 Tape",                         "Waves", "Fx|Tape" },
        { "MaxxBass",                         "Waves", "Fx|Bass" },
        { "S1 Stereo Imager",                 "Waves", "Fx|Stereo" },
        { "NS1 Noise Suppressor",             "Waves", "Fx|Restoration" },
        { "Nx Virtual Mix Room",              "Waves", "Fx|Spatial" },
        { "Vitamin Sonic Enhancer",           "Waves", "Fx|Enhancement" },
        { "Trans-X Multi",                    "Waves", "Fx|Dynamics" },
        { "IR-L Convolution Reverb",          "Waves", "Fx|Reverb" },
        { "DeBreath",                         "Waves", "Fx|Vocal" },
        { "WNS Noise Suppressor",             "Waves", "Fx|Restoration" },
        { "eMo D5 Dynamics",                  "Waves", "Fx|Dynamics" },
        { "eMo Q4 Equalizer",                 "Waves", "Fx|EQ" },
        { "F2 Filter",                        "Waves", "Fx|Filter" },
        { "Doppler",                          "Waves", "Fx|Creative" },
        { "UltraPitch",                       "Waves", "Fx|Pitch" },
        { "Doubler 4",                        "Waves", "Fx|Modulation" },
        { "Center",                           "Waves", "Fx|Stereo" },
        { "R-Channel",                        "Waves", "Fx|Channel Strip" },
        { "LoAir",                            "Waves", "Fx|Bass" },
    };
}
