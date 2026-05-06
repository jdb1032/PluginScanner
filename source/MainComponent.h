#pragma once

#include "Scanner.h"
#include "JsonWriter.h"
#include "AppState.h"
#include "CrashLogger.h"
#include "GroupedPluginModel.h"
#include "FailedPluginLogger.h"

#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include <set>
#include <string>

//==============================================================================
class MainComponent : public juce::Component,
                      public juce::AsyncUpdater,
                      public juce::Timer,
                      private juce::Thread
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    // ── Directory panel ───────────────────────────────────────────────────────
    juce::Label      dirLabel_;
    juce::ListBox    dirList_;
    juce::TextButton addDirBtn_, removeDirBtn_;

    // ── Column header strip ───────────────────────────────────────────────────
    class ColumnHeaderStrip : public juce::Component
    {
    public:
        void paint(juce::Graphics& g) override
        {
            GroupedPluginModel::paintColumnHeaders(g, getWidth(), getHeight());
        }
    } columnHeaders_;

    // ── Control bar ───────────────────────────────────────────────────────────
    juce::TextButton  scanBtn_, exportBtn_, importBtn_;
    juce::Label       filterLabel_;
    juce::TextEditor  filterBox_;

    // ── Plugin list ───────────────────────────────────────────────────────────
    juce::ListBox pluginList_;

    // ── Status bar ────────────────────────────────────────────────────────────
    juce::Label statusLabel_, countLabel_;

    // ── Data ─────────────────────────────────────────────────────────────────
    juce::StringArray    directories_;
    GroupedPluginModel   pluginModel_;
    Scanner              scanner_;

    std::atomic<bool>    scanning_       { false };
    std::atomic<bool>    scanDone_       { false };
    std::atomic<int>     newPluginsFound_{ 0 };
    bool                 scanNewOnly_ = false;
    std::set<std::string> existingPaths_;

    juce::CriticalSection              statusLock_;
    juce::String                       currentFile_;
    std::unique_ptr<juce::FileChooser>           fileChooser_;  // kept alive until callAsync cleanup
    std::unique_ptr<AppState::IncrementalWriter>   incWriter_;

    // ── Directory list model ──────────────────────────────────────────────────
    struct DirListModel : public juce::ListBoxModel
    {
        juce::StringArray& dirs;
        explicit DirListModel(juce::StringArray& d) : dirs(d) {}
        int  getNumRows() override { return dirs.size(); }
        void paintListBoxItem(int row, juce::Graphics& g,
                              int w, int h, bool sel) override;
    } dirListModel_;

    void setupPluginList();
    void updateButtons();
    void updateCount();
    void setStatus(const juce::String& msg);

    void onAddDirectory();
    void onRemoveDirectory();
    void onScan();
    void beginScan(bool newOnly);
    void onExport();
    void onImport();
    void onFilterChanged();
    bool importFromFile(const juce::File& file, juce::String& errorOut);

    void run() override;
    void handleAsyncUpdate() override;
    void timerCallback() override;

    int spinnerFrame_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
