#include "GroupedPluginModel.h"
#include <algorithm>

//==============================================================================
// Colours — plain constants
//==============================================================================
static const juce::Colour gkBg        (0xFF1A1A1A);
static const juce::Colour gkSurface   (0xFF242424);
static const juce::Colour gkElevated  (0xFF2C2C2C);
static const juce::Colour gkBorder    (0xFF383838);
static const juce::Colour gkAccent    (0xFF4A9EFF);
static const juce::Colour gkAccentDim (0xFF2A5E99);
static const juce::Colour gkTextMain  (0xFFDDDDDD);
static const juce::Colour gkTextDim   (0xFF808080);
static const juce::Colour gkHeaderBg  (0xFF1E2A38);
static const juce::Colour gkHeaderFg  (0xFF7BBFFF);
static const juce::Colour gkBadgeVST2 (0xFF2D6A4F);
static const juce::Colour gkBadgeVST3 (0xFF1D4E89);
static const juce::Colour gkBadgeAAX  (0xFF6B2737);
static const juce::Colour gkBadgeOther(0xFF4A4A4A);
static const juce::Colour gkLinkFg    (0xFF5AAAFF);

//==============================================================================
GroupedPluginModel::GroupedPluginModel()
{
    allPlugins_.reserve(512);
    pending_.reserve(64);
}

//==============================================================================
void GroupedPluginModel::addPlugin(const PluginInfo& info)
{
    juce::ScopedLock sl(pendingLock_);
    pending_.push_back(info);
}

//==============================================================================
bool GroupedPluginModel::drainAndRebuild()
{
    std::vector<PluginInfo> tmp;
    {
        juce::ScopedLock sl(pendingLock_);
        if (pending_.empty()) return false;
        tmp.swap(pending_);
    }

    for (auto& p : tmp)
    {
        if (pathSet_.count(p.path) == 0)
        {
            pathSet_.insert(p.path);
            allPlugins_.push_back(std::move(p));
        }
    }

    rebuildRows();
    return true;
}

//==============================================================================
void GroupedPluginModel::loadFrom(const std::vector<PluginInfo>& plugins)
{
    {
        juce::ScopedLock sl(pendingLock_);
        pending_.clear();
    }
    allPlugins_ = plugins;
    pathSet_.clear();
    for (auto& p : allPlugins_)
        pathSet_.insert(p.path);
    rebuildRows();
}

//==============================================================================
void GroupedPluginModel::clear()
{
    {
        juce::ScopedLock sl(pendingLock_);
        pending_.clear();
    }
    allPlugins_.clear();
    filteredPlugins_.clear();
    pathSet_.clear();
    rows_.clear();
    filteredPluginCount_ = 0;
}

//==============================================================================
void GroupedPluginModel::setFilter(const juce::String& text)
{
    filterText_ = text.toLowerCase();
    rebuildRows();
}

//==============================================================================
bool GroupedPluginModel::containsPath(const std::string& path) const
{
    return pathSet_.count(path) > 0;
}

//==============================================================================
void GroupedPluginModel::rebuildRows()
{
    // 1. Filter
    filteredPlugins_.clear();
    for (auto& p : allPlugins_)
    {
        if (filterText_.isEmpty())
        {
            filteredPlugins_.push_back(p);
        }
        else
        {
            if (juce::String(p.name).toLowerCase().contains(filterText_)
             || juce::String(p.vendor).toLowerCase().contains(filterText_)
             || juce::String(p.format).toLowerCase().contains(filterText_)
             || juce::String(p.category).toLowerCase().contains(filterText_)
             || juce::String(p.path).toLowerCase().contains(filterText_))
            {
                filteredPlugins_.push_back(p);
            }
        }
    }

    filteredPluginCount_ = (int)filteredPlugins_.size();

    // 2. Sort by vendor then name
    std::sort(filteredPlugins_.begin(), filteredPlugins_.end(),
        [](const PluginInfo& a, const PluginInfo& b)
        {
            juce::String va(a.vendor), vb(b.vendor);
            if (va != vb) return va < vb;
            return juce::String(a.name) < juce::String(b.name);
        });

    // 3. Build rows with vendor header interleaving
    rows_.clear();
    rows_.reserve(filteredPlugins_.size() + 32);

    juce::String lastVendor;
    for (int i = 0; i < (int)filteredPlugins_.size(); ++i)
    {
        juce::String v(filteredPlugins_[(size_t)i].vendor);
        if (v != lastVendor)
        {
            Row hdr;
            hdr.isHeader   = true;
            hdr.vendorName = v;
            rows_.push_back(hdr);
            lastVendor = v;
        }

        Row pr;
        pr.isHeader    = false;
        pr.pluginIndex = i;
        rows_.push_back(pr);
    }
}

//==============================================================================
const PluginInfo* GroupedPluginModel::getPluginForRow(int row) const
{
    if (row < 0 || row >= (int)rows_.size()) return nullptr;
    const auto& r = rows_[(size_t)row];
    if (r.isHeader) return nullptr;
    return &filteredPlugins_[(size_t)r.pluginIndex];
}

bool GroupedPluginModel::isHeaderRow(int row) const
{
    if (row < 0 || row >= (int)rows_.size()) return false;
    return rows_[(size_t)row].isHeader;
}

//==============================================================================
int GroupedPluginModel::getNumRows() { return (int)rows_.size(); }

//==============================================================================
void GroupedPluginModel::paintListBoxItem(int rowNum, juce::Graphics& g,
                                          int width, int height, bool selected)
{
    if (rowNum < 0 || rowNum >= (int)rows_.size()) return;
    const auto& row = rows_[(size_t)rowNum];

    if (row.isHeader)
        paintHeaderRow(g, row.vendorName, width, height);
    else
        paintPluginRow(g, filteredPlugins_[(size_t)row.pluginIndex],
                       width, height, selected);
}

//==============================================================================
void GroupedPluginModel::paintHeaderRow(juce::Graphics& g,
                                         const juce::String& vendor,
                                         int width, int height)
{
    g.fillAll(gkHeaderBg);

    // Left accent bar
    g.setColour(gkAccent);
    g.fillRect(0, 0, 3, height);

    g.setColour(gkHeaderFg);
    g.setFont(juce::Font(12.5f, juce::Font::bold));
    g.drawText(vendor, 12, 0, width - 12, height,
               juce::Justification::centredLeft, true);

    // Bottom separator
    g.setColour(gkBorder.withAlpha(0.8f));
    g.drawLine(0, (float)(height - 1), (float)width, (float)(height - 1), 1.f);
}

//==============================================================================
void GroupedPluginModel::paintPluginRow(juce::Graphics& g,
                                         const PluginInfo& p,
                                         int width, int height, bool selected)
{
    g.fillAll(selected ? gkAccentDim.withAlpha(0.55f) : gkSurface);

    const int pad = 10;
    int x = pad;
    const int cy = height / 2;

    // Name
    g.setColour(gkTextMain);
    g.setFont(juce::Font(13.f));
    g.drawText(juce::String(p.name), x, 0, kColNameW - pad, height,
               juce::Justification::centredLeft, true);
    x += kColNameW;

    // Format badge
    {
        juce::Colour badgeCol = gkBadgeOther;
        if (p.format == "VST2") badgeCol = gkBadgeVST2;
        else if (p.format == "VST3") badgeCol = gkBadgeVST3;
        else if (p.format == "AAX")  badgeCol = gkBadgeAAX;

        juce::Rectangle<int> badge(x + 4, cy - 9, kColFormatW - 8, 18);
        g.setColour(badgeCol);
        g.fillRoundedRectangle(badge.toFloat(), 3.f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(10.f, juce::Font::bold));
        g.drawText(juce::String(p.format), badge,
                   juce::Justification::centred, false);
    }
    x += kColFormatW;

    // Version
    g.setColour(gkTextDim);
    g.setFont(juce::Font(12.f));
    g.drawText(juce::String(p.version), x, 0, kColVersionW, height,
               juce::Justification::centredLeft, true);
    x += kColVersionW;

    // Category
    g.drawText(juce::String(p.category), x, 0, kColCatW, height,
               juce::Justification::centredLeft, true);
    x += kColCatW;

    // Location (rest of row) — styled as a clickable link
    juce::String loc(p.path);
    g.setColour(selected ? gkAccent : gkLinkFg);
    g.setFont(juce::Font(11.5f));
    g.drawText(loc, x, 0, width - x - pad, height,
               juce::Justification::centredLeft, true);

    // Bottom separator
    g.setColour(gkBorder.withAlpha(0.5f));
    g.drawLine(0, (float)(height - 1), (float)width, (float)(height - 1), 1.f);
}

//==============================================================================
void GroupedPluginModel::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    const auto* p = getPluginForRow(row);
    if (p == nullptr) return;

    // Determine if click is in the Location column
    const int locX = kColNameW + kColFormatW + kColVersionW + kColCatW;
    if (e.x >= locX)
    {
        juce::File f(p->path);
        if (f.exists())
            f.getParentDirectory().startAsProcess();
        else if (juce::File dir(p->path); dir.isDirectory())
            dir.startAsProcess();
    }
}

//==============================================================================
juce::String GroupedPluginModel::getTooltipForRow(int row)
{
    const auto* p = getPluginForRow(row);
    if (!p) return {};
    return "Click location to open in Explorer: " + juce::String(p->path);
}

//==============================================================================
void GroupedPluginModel::paintColumnHeaders(juce::Graphics& g, int width, int height)
{
    g.fillAll(juce::Colour(0xFF2C2C2C));

    const struct { const char* name; int w; } cols[] = {
        { "Name",     kColNameW   },
        { "Format",   kColFormatW },
        { "Version",  kColVersionW},
        { "Category", kColCatW    },
        { "Location", 0           },   // 0 = fills remainder
    };

    int x = 0;
    for (int i = 0; i < 5; ++i)
    {
        int colW = (cols[i].w > 0) ? cols[i].w : (width - x);
        g.setColour(juce::Colour(0xFFDDDDDD));
        g.setFont(juce::Font(12.f, juce::Font::bold));
        g.drawText(cols[i].name, x + 8, 0, colW - 8, height,
                   juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xFF383838));
        g.drawLine((float)(x + colW - 1), 4.f,
                   (float)(x + colW - 1), (float)(height - 4), 1.f);
        x += colW;
    }

    g.setColour(juce::Colour(0xFF383838));
    g.drawLine(0, (float)(height - 1), (float)width, (float)(height - 1), 1.f);
}
