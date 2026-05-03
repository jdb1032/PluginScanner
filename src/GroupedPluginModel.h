#pragma once

#include "PluginExtractor.h"
#include <JuceHeader.h>
#include <vector>
#include <set>
#include <string>

//==============================================================================
/**
 * GroupedPluginModel
 *
 * A ListBoxModel that renders plugins grouped by vendor.
 * Rows come in two types:
 *   VENDOR_HEADER  — bold vendor name spanning full width
 *   PLUGIN_ROW     — Name | Format | Version | Category | Location (clickable)
 *
 * Threading: addPlugin() is safe from any thread.
 *            All other methods must be called from the message thread.
 */
class GroupedPluginModel : public juce::ListBoxModel
{
public:
    //--------------------------------------------------------------------------
    GroupedPluginModel();

    // ── Thread-safe ingestion ───────────────────────────────────────────────
    void addPlugin(const PluginInfo& info);   // scan thread
    bool drainAndRebuild();                   // message thread; true if changed
    void loadFrom(const std::vector<PluginInfo>& plugins); // message thread

    void clear();
    void setFilter(const juce::String& text);

    int  getTotalCount()    const noexcept { return (int)allPlugins_.size(); }
    int  getFilteredCount() const noexcept { return filteredPluginCount_; }

    // Returns nullptr for header rows
    const PluginInfo* getPluginForRow(int row) const;

    // Returns true if the row is a vendor header
    bool isHeaderRow(int row) const;

    const std::vector<PluginInfo>& getAllPlugins() const noexcept { return allPlugins_; }

    bool containsPath(const std::string& path) const;

    // Column layout (pixels) — callers read this to render cells consistently
    static constexpr int kColNameW     = 230;
    static constexpr int kColFormatW   = 64;
    static constexpr int kColVersionW  = 90;
    static constexpr int kColCatW      = 120;
    // Location takes the rest

    //--------------------------------------------------------------------------
    // ListBoxModel
    int  getNumRows() override;
    void paintListBoxItem(int rowNum, juce::Graphics&,
                          int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow(int row) override;

    // Column header paint helper (call from the owning component)
    static void paintColumnHeaders(juce::Graphics& g, int width, int height);

private:
    //--------------------------------------------------------------------------
    struct Row
    {
        bool isHeader = false;
        juce::String vendorName;   // valid when isHeader
        int pluginIndex = -1;      // index into filteredPlugins_; valid when !isHeader
    };

    juce::CriticalSection   pendingLock_;
    std::vector<PluginInfo> pending_;

    std::vector<PluginInfo> allPlugins_;      // all accepted (dedup'd by path)
    std::set<std::string>   pathSet_;         // for O(1) containsPath

    std::vector<PluginInfo> filteredPlugins_; // filtered subset
    std::vector<Row>        rows_;            // flattened display rows
    int                     filteredPluginCount_ = 0;

    juce::String filterText_;

    void rebuildRows();

    static void paintPluginRow(juce::Graphics& g, const PluginInfo& p,
                               int width, int height, bool selected);
    static void paintHeaderRow(juce::Graphics& g, const juce::String& vendor,
                               int width, int height);
};
