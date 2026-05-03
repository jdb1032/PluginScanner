#pragma once

#include "PluginExtractor.h"
#include <JuceHeader.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>

//==============================================================================
/**
 * PluginDbEntry
 *
 * One record in the plugin knowledge base.
 */
struct PluginDbEntry
{
    std::string name;
    std::string vendor;
    std::string category;
};

//==============================================================================
/**
 * PluginDb
 *
 * A persistent knowledge base that maps plugin names to vendor and category.
 * Used to enrich AAX entries whose VERSIONINFO is absent or incomplete, and
 * to accumulate metadata from VST2/VST3 scans for future AAX lookups.
 *
 * ── Storage ──────────────────────────────────────────────────────────────────
 *   plugin_db.json  in %APPDATA%\PluginScanner\
 *   Format: JSON array of {name, vendor, category} objects.
 *
 * ── Seeding ──────────────────────────────────────────────────────────────────
 *   On first run (no saved file):
 *     1. Built-in table of ~300 well-known plugins across major AAX vendors.
 *     2. Optional import from vendors-db/ folder (waves-plugins.json scan
 *        results and audio-vendors.json vendor lists) if found next to the exe.
 *
 * ── Lookup ───────────────────────────────────────────────────────────────────
 *   Names are normalised (lowercased, " Mono"/" Stereo" suffixes stripped)
 *   before comparison, so "CLA-76 Mono" matches a DB entry for "CLA-76".
 *   When no entry exists, VendorRules are tried: prefix and pattern rules can
 *   synthesise a vendor for plugins not yet seen (e.g. any "bx_*" plugin →
 *   "Plugin Alliance").
 *
 * ── Vendor rules (prefixes / patterns / aliases) ─────────────────────────────
 *   Loaded from audio-vendors.json optional fields and from builtinVendorRules().
 *   • aliases  — normalise variant vendor strings ("Brainworx" → "Plugin Alliance")
 *                applied during upsert so scan data is stored canonically.
 *   • prefixes — infer vendor from plugin-name prefix ("bx_*")
 *                applied during lookup when no DB entry exists.
 *   • patterns — infer vendor via ECMAScript regex ("^IZ[A-Za-z]" → "iZotope")
 *                applied during lookup when no DB entry exists.
 *
 * ── Updates ──────────────────────────────────────────────────────────────────
 *   Every VST2/VST3 plugin found during a scan is upserted: new entries are
 *   added; existing entries get vendor/category filled in if still empty.
 *   Vendor aliases are applied during upsert so variant names are normalised
 *   before storage.  The DB is saved after every scanDirectories() call.
 */
class PluginDb
{
public:
    PluginDb() = default;

    //--------------------------------------------------------------------------
    // Load from file. Seeds from builtins + optional vendor-db directory when
    // the file does not yet exist. Always call load() before using the db.
    void load(const juce::File& dbFile);

    // Persist current entries to the JSON file.
    void save(const juce::File& dbFile) const;

    //--------------------------------------------------------------------------
    // Look up a plugin by name (case-insensitive, Mono/Stereo suffix stripped).
    // Returns nullopt if no match found.
    std::optional<PluginDbEntry> lookup(const std::string& name) const;

    //--------------------------------------------------------------------------
    // Add or update an entry from a scanned PluginInfo.
    // Only updates if the incoming info has a non-empty, non-placeholder vendor.
    // Returns true if the DB was modified.
    bool upsert(const PluginInfo& info);

    //--------------------------------------------------------------------------
    int entryCount() const noexcept { return static_cast<int>(entries_.size()); }

private:
    //--------------------------------------------------------------------------
    /**
     * VendorRule
     *
     * Per-vendor matching rules loaded from audio-vendors.json (optional fields).
     * Used to:
     *   - normalise vendor names from scan results  (aliases)
     *   - infer a vendor from a plugin name alone   (prefixes, patterns)
     *
     * All fields are optional — a vendor entry with none of these is still valid
     * and contributes its plugin-name list as before.
     */
    struct VendorRule
    {
        std::string              vendor;    // canonical vendor name
        std::vector<std::string> prefixes;  // e.g. "bx_" → Plugin Alliance
        std::vector<std::string> patterns;  // ECMAScript regex, e.g. "^IZ[A-Za-z]"
        std::vector<std::string> aliases;   // alt vendor strings, e.g. "Brainworx"
    };

    //--------------------------------------------------------------------------
    std::vector<PluginDbEntry>              entries_;
    std::unordered_map<std::string, size_t> index_;       // normalised name → index
    std::vector<VendorRule>                 vendorRules_;  // prefix / pattern / alias rules

    static std::string normalise(const std::string& name);
    void               rebuildIndex();

    // Merge a raw entry (skips if vendor/name empty).
    bool mergeEntry(PluginDbEntry entry);

    //--------------------------------------------------------------------------
    // Resolve / normalise a vendor using loaded rules.
    //
    //   currentVendor non-empty → alias lookup only (name normalisation).
    //   currentVendor empty     → prefix + pattern lookup on plugin name.
    //
    // Returns the canonical vendor string, or empty if no rule matched.
    std::string resolveVendorByRules(const std::string& pluginName,
                                     const std::string& currentVendor) const;

    //--------------------------------------------------------------------------
    // Built-in seed table — covers major AAX vendors out of the box.
    static std::vector<PluginDbEntry> builtinSeed();

    // Built-in vendor rules — prefix/alias coverage that works even when
    // vendors-db/ is absent (deployed builds, CI environments, etc.).
    static std::vector<VendorRule> builtinVendorRules();

    // Parse a scan-result JSON file (waves-plugins.json format).
    static std::vector<PluginDbEntry> parseFromScanResult(const juce::File& f);

    // Parse a vendor-list JSON file (audio-vendors.json format).
    // Non-static: also populates vendorRules_ from optional prefixes/patterns/aliases.
    std::vector<PluginDbEntry> parseFromVendorList(const juce::File& f);
};
