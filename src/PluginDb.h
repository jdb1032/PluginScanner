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
 *
 * ── Updates ──────────────────────────────────────────────────────────────────
 *   Every VST2/VST3 plugin found during a scan is upserted: new entries are
 *   added; existing entries get vendor/category filled in if still empty.
 *   The DB is saved after every scanDirectories() call.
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
    std::vector<PluginDbEntry>              entries_;
    std::unordered_map<std::string, size_t> index_;    // normalised name → index

    static std::string normalise(const std::string& name);
    void               rebuildIndex();

    // Merge a raw entry (skips if vendor/name empty).
    bool mergeEntry(PluginDbEntry entry);

    //--------------------------------------------------------------------------
    // Built-in seed table — covers major AAX vendors out of the box.
    static std::vector<PluginDbEntry> builtinSeed();

    // Parse a scan-result JSON file (waves-plugins.json format).
    static std::vector<PluginDbEntry> parseFromScanResult(const juce::File& f);

    // Parse a vendor-list JSON file (audio-vendors.json format).
    static std::vector<PluginDbEntry> parseFromVendorList(const juce::File& f);
};
