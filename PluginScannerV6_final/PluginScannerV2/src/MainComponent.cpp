#include "MainComponent.h"

//==============================================================================
// Palette
//==============================================================================
static const juce::Colour kBg       (0xFF1A1A1A);
static const juce::Colour kSurface  (0xFF242424);
static const juce::Colour kElevated (0xFF2C2C2C);
static const juce::Colour kBorder   (0xFF383838);
static const juce::Colour kAccent   (0xFF4A9EFF);
static const juce::Colour kAccentDim(0xFF2A5E99);
static const juce::Colour kTextMain (0xFFDDDDDD);
static const juce::Colour kTextDim  (0xFF707070);

//==============================================================================
// Look-and-Feel
//==============================================================================
class PluginScannerLAF : public juce::LookAndFeel_V4
{
public:
    PluginScannerLAF()
    {
        setColour(juce::ResizableWindow::backgroundColourId,       kBg);
        setColour(juce::TextButton::buttonColourId,                kElevated);
        setColour(juce::TextButton::buttonOnColourId,              kAccentDim);
        setColour(juce::TextButton::textColourOffId,               kTextMain);
        setColour(juce::TextButton::textColourOnId,                kTextMain);
        setColour(juce::Label::textColourId,                       kTextMain);
        setColour(juce::Label::backgroundColourId,                 juce::Colours::transparentBlack);
        setColour(juce::TextEditor::backgroundColourId,            kSurface);
        setColour(juce::TextEditor::textColourId,                  kTextMain);
        setColour(juce::TextEditor::outlineColourId,               kBorder);
        setColour(juce::TextEditor::focusedOutlineColourId,        kAccent);
        setColour(juce::TextEditor::highlightColourId,             kAccentDim);
        setColour(juce::ListBox::backgroundColourId,               kSurface);
        setColour(juce::ListBox::outlineColourId,                  kBorder);
        setColour(juce::ListBox::textColourId,                     kTextMain);
        setColour(juce::ScrollBar::thumbColourId,                  kBorder);
        setColour(juce::ScrollBar::trackColourId,                  kSurface);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& btn,
                              const juce::Colour&, bool hi, bool down) override
    {
        auto b = btn.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(down ? kAccentDim : (hi ? kElevated.brighter(0.1f) : kElevated));
        g.fillRoundedRectangle(b, 4.f);
        g.setColour(kBorder);
        g.drawRoundedRectangle(b, 4.f, 1.f);
    }
};

static PluginScannerLAF g_laf;

//==============================================================================
// DirListModel
//==============================================================================
void MainComponent::DirListModel::paintListBoxItem(
    int row, juce::Graphics& g, int w, int h, bool sel)
{
    g.fillAll(sel ? kAccentDim.withAlpha(0.5f)
                  : (row % 2 == 0 ? kSurface : kElevated));
    if (row < dirs.size())
    {
        g.setColour(kTextMain);
        g.setFont(juce::Font(12.5f));
        g.drawText(dirs[row], 10, 0, w - 10, h,
                   juce::Justification::centredLeft, true);
    }
}

//==============================================================================
// Constructor
//==============================================================================
MainComponent::MainComponent()
    : juce::Thread("ScanThread"),
      addDirBtn_   ("Add Folder"),
      removeDirBtn_("Remove"),
      scanBtn_     ("  Scan Plugins"),
      exportBtn_   ("  Export JSON"),
      importBtn_   ("  Import JSON"),
      dirListModel_(directories_)
{
    juce::LookAndFeel::setDefaultLookAndFeel(&g_laf);

    // ── Restore persisted state ───────────────────────────────────────────────
    directories_ = AppState::loadDirectories();   // always non-empty (has defaults)

    auto saved = AppState::loadScanResults();
    if (!saved.empty())
        pluginModel_.loadFrom(saved);

    // ── Directory panel ───────────────────────────────────────────────────────
    dirLabel_.setText("Plugin Directories", juce::dontSendNotification);
    dirLabel_.setFont(juce::Font(12.f, juce::Font::bold));
    dirLabel_.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(dirLabel_);

    dirList_.setModel(&dirListModel_);
    dirList_.setOutlineThickness(1);
    dirList_.setRowHeight(26);
    addAndMakeVisible(dirList_);

    addDirBtn_.onClick    = [this] { onAddDirectory(); };
    removeDirBtn_.onClick = [this] { onRemoveDirectory(); };
    addAndMakeVisible(addDirBtn_);
    addAndMakeVisible(removeDirBtn_);

    // ── Control bar ───────────────────────────────────────────────────────────
    scanBtn_.onClick   = [this] { onScan(); };
    exportBtn_.onClick = [this] { onExport(); };
    importBtn_.onClick = [this] { onImport(); };
    addAndMakeVisible(scanBtn_);
    addAndMakeVisible(exportBtn_);
    addAndMakeVisible(importBtn_);

    filterLabel_.setText("Filter:", juce::dontSendNotification);
    filterLabel_.setFont(juce::Font(13.f));
    addAndMakeVisible(filterLabel_);

    filterBox_.setTextToShowWhenEmpty("Search by name, vendor, format, path...", kTextDim);
    filterBox_.onTextChange = [this] { onFilterChanged(); };
    addAndMakeVisible(filterBox_);

    // ── Plugin list ───────────────────────────────────────────────────────────
    addAndMakeVisible(columnHeaders_);
    setupPluginList();
    addAndMakeVisible(pluginList_);

    // ── Status bar ────────────────────────────────────────────────────────────
    statusLabel_.setFont(juce::Font(11.5f));
    statusLabel_.setColour(juce::Label::textColourId, kTextDim);
    addAndMakeVisible(statusLabel_);

    countLabel_.setFont(juce::Font(11.5f, juce::Font::bold));
    countLabel_.setColour(juce::Label::textColourId, kTextDim);
    countLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(countLabel_);

    updateButtons();
    updateCount();

    if (!saved.empty())
        setStatus("Loaded " + juce::String((int)saved.size()) +
                  " plugins from previous scan.");

    setSize(1180, 740);
}

//==============================================================================
MainComponent::~MainComponent()
{
    stopThread(8000);
    if (incWriter_) incWriter_->close();
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

//==============================================================================
void MainComponent::setupPluginList()
{
    pluginList_.setModel(&pluginModel_);
    pluginList_.setOutlineThickness(1);
    pluginList_.setRowHeight(26);
    pluginList_.setMultipleSelectionEnabled(false);
}

//==============================================================================
void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(kBg);
    g.setColour(kBorder);
    g.fillRect(0, statusLabel_.getY() - 1, getWidth(), 1);
}

//==============================================================================
void MainComponent::resized()
{
    constexpr int M   = 12;
    constexpr int G   = 8;
    constexpr int LH  = 18;
    constexpr int BH  = 30;
    constexpr int SH  = 24;
    constexpr int DLH = 120;
    constexpr int BW  = 94;
    constexpr int HDR = 28;   // column header strip height

    const int W  = getWidth();
    const int H  = getHeight();
    const int CW = W - M * 2;
    int y = M;

    // ── Directory section ──────────────────────────────────────────────────
    dirLabel_.setBounds(M, y, CW, LH);
    y += LH + 4;

    const int listW = CW - BW - G;
    dirList_.setBounds(M, y, listW, DLH);
    addDirBtn_.setBounds   (M + listW + G, y,          BW, BH);
    removeDirBtn_.setBounds(M + listW + G, y + BH + 4, BW, BH);
    y += DLH + G;

    // ── Control bar ────────────────────────────────────────────────────────
    constexpr int ScanW = 120;
    constexpr int ExpW  = 120;
    constexpr int ImpW  = 120;
    constexpr int FLW   = 46;
    constexpr int FBH   = 26;

    scanBtn_.setBounds(M, y, ScanW, BH);

    const int rightX = W - M;
    importBtn_.setBounds(rightX - ImpW,           y, ImpW, BH);
    exportBtn_.setBounds(rightX - ImpW - G - ExpW, y, ExpW, BH);

    const int filterStart = M + ScanW + G;
    const int filterEnd   = rightX - ImpW - G - ExpW - G;
    const int filterW     = juce::jmax(60, filterEnd - filterStart - FLW - 4);

    filterLabel_.setBounds(filterStart, y, FLW, BH);
    filterBox_.setBounds(filterStart + FLW + 4,
                         y + (BH - FBH) / 2, filterW, FBH);
    y += BH + G;

    // ── Column header + plugin list ────────────────────────────────────────
    const int listAreaH = H - y - SH - G - M;
    columnHeaders_.setBounds(M, y, CW, HDR);
    y += HDR;
    pluginList_.setBounds(M, y, CW, juce::jmax(listAreaH - HDR, 60));
    y += juce::jmax(listAreaH - HDR, 60) + G;

    // ── Status bar ─────────────────────────────────────────────────────────
    statusLabel_.setBounds(M,            y, CW * 3 / 4 - G, SH);
    countLabel_.setBounds (M + CW * 3/4, y, CW / 4,         SH);
}

//==============================================================================
void MainComponent::updateButtons()
{
    const bool busy = scanning_.load();
    scanBtn_.setButtonText(busy ? "  Scanning..." : "  Scan Plugins");
    scanBtn_.setEnabled(!busy);
    exportBtn_.setEnabled(!busy && pluginModel_.getTotalCount() > 0);
    importBtn_.setEnabled(!busy);
    addDirBtn_.setEnabled(!busy);
    removeDirBtn_.setEnabled(!busy);
}

void MainComponent::updateCount()
{
    const int total    = pluginModel_.getTotalCount();
    const int filtered = pluginModel_.getFilteredCount();
    if (filterBox_.getText().isEmpty())
        countLabel_.setText(juce::String(total) + " plugin" + (total != 1 ? "s" : ""),
                            juce::dontSendNotification);
    else
        countLabel_.setText(juce::String(filtered) + " of " + juce::String(total),
                            juce::dontSendNotification);
}

void MainComponent::setStatus(const juce::String& msg)
{
    statusLabel_.setText(msg, juce::dontSendNotification);
}

//==============================================================================
// Add/Remove directory — CRASH FIX:
// The fileChooser_ lambda captures a Component::SafePointer so that if
// MainComponent is destroyed while the dialog is open, the callback is a no-op.
// directories_ is only modified on the message thread, never inside the
// async callback of a previous operation.
//==============================================================================
void MainComponent::onAddDirectory()
{
    if (scanning_.load()) return;
    if (fileChooser_ != nullptr) return;  // dialog already open

    // Rule: keep the FileChooser alive as a member for the entire duration
    // of the dialog.  NEVER delete it from inside the callback — JUCE's
    // native dialog machinery runs code after the callback returns, and
    // freeing the FileChooser mid-flight causes the CrtIsValidHeapPointer
    // crash.  Instead, schedule the reset on the next message-loop tick
    // via callAsync, so the callback stack has fully unwound first.
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select a plugin directory",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));

    juce::Component::SafePointer<MainComponent> safe(this);

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectDirectories,
        [safe](const juce::FileChooser& fc)
        {
            if (safe != nullptr)
            {
                auto result = fc.getResult();
                if (result.isDirectory())
                {
                    juce::String p = result.getFullPathName();
                    if (!safe->directories_.contains(p))
                    {
                        safe->directories_.add(p);
                        AppState::saveDirectories(safe->directories_);
                        safe->dirList_.updateContent();
                        safe->dirList_.repaint();
                    }
                }
            }

            // Reset AFTER this callback fully returns
            juce::MessageManager::callAsync([safe]()
            {
                if (safe != nullptr)
                    safe->fileChooser_.reset();
            });
        });
}

//==============================================================================
void MainComponent::onRemoveDirectory()
{
    if (scanning_.load()) return;

    const int sel = dirList_.getSelectedRow();
    if (sel < 0 || sel >= directories_.size()) return;

    directories_.remove(sel);
    AppState::saveDirectories(directories_);
    dirList_.updateContent();
    dirList_.repaint();
}

//==============================================================================
// Scan dialog — Full Scan vs Scan New Only
//==============================================================================
void MainComponent::onScan()
{
    if (scanning_.load() || isThreadRunning()) return;

    if (directories_.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::WarningIcon,
            "No Directories",
            "Please add at least one plugin directory first.");
        return;
    }

    const bool hasExisting = pluginModel_.getTotalCount() > 0;

    if (hasExisting)
    {
        // Two-option dialog: Full Scan / Scan New Only / Cancel
        auto* dlg = new juce::AlertWindow(
            "Scan Plugins",
            "Choose scan mode:",
            juce::MessageBoxIconType::QuestionIcon);

        dlg->addButton("Full Scan",     1);
        dlg->addButton("Scan New Only", 2);
        dlg->addButton("Cancel",        0);

        juce::Component::SafePointer<MainComponent> safe(this);

        dlg->enterModalState(true,
            juce::ModalCallbackFunction::create([safe](int result)
            {
                if (safe == nullptr) return;
                if (result == 1) safe->beginScan(false);  // full
                if (result == 2) safe->beginScan(true);   // new only
            }),
            true);   // deleteWhenDismissed = true
    }
    else
    {
        beginScan(false);
    }
}

//==============================================================================
void MainComponent::beginScan(bool newOnly)
{
    scanNewOnly_ = newOnly;

    // Build a set of FILE paths already covered by existing results.
    // We skip at the FILE level so DLLs/bundles are never loaded for
    // plugins we already have — this is what makes the skip actually fast.
    existingPaths_.clear();
    if (newOnly)
    {
        for (auto& p : pluginModel_.getAllPlugins())
            existingPaths_.insert(p.path);  // p.path == the file path
    }

    if (!newOnly)
    {
        pluginModel_.clear();
        pluginList_.updateContent();
    }

    newPluginsFound_.store(0);
    filterBox_.setText("", juce::dontSendNotification);
    setStatus(newOnly ? "Scanning for new plugins..." : "Starting full scan...");
    updateCount();

    incWriter_ = std::make_unique<AppState::IncrementalWriter>(
        AppState::getScanResultsFile());

    scanning_.store(true);
    scanDone_.store(false);
    updateButtons();
    startTimerHz(4);   // 4 Hz spinner — keeps UI alive during long WaveShell loads
    startThread(juce::Thread::Priority::normal);
}

//==============================================================================
//==============================================================================
// Timer — fires 4x/sec to keep the status bar animated during WaveShell loads
//==============================================================================
void MainComponent::timerCallback()
{
    if (!scanning_.load())
    {
        stopTimer();
        return;
    }

    static const char* kFrames[] = { "|", "/", "-", "\\" };
    spinnerFrame_ = (spinnerFrame_ + 1) % 4;

    juce::String file;
    {
        juce::ScopedLock sl(statusLock_);
        file = currentFile_;
    }

    if (file.isNotEmpty())
        statusLabel_.setText(
            juce::String(kFrames[spinnerFrame_]) + "  Scanning: " + file,
            juce::dontSendNotification);
}

// Scan thread
//==============================================================================
void MainComponent::run()
{
    ScanOptions opts;
    opts.recursive          = true;
    opts.skipAlreadyScanned = false;

    // Pass the file-path skip set directly into the scanner so it skips
    // loading DLLs/bundles before calling findAllTypesForFile().
    opts.skipFilePaths = existingPaths_;

    auto progressCb = [this](const juce::String& file)
    {
        if (threadShouldExit()) return;
        CrashLogger::setLastPath(file);
        juce::ScopedLock sl(statusLock_);
        currentFile_ = file.fromLastOccurrenceOf("\\", false, false)
                           .fromLastOccurrenceOf("/",  false, false);
        triggerAsyncUpdate();
    };

    auto pluginFoundCb = [this](const PluginInfo& info)
    {
        if (threadShouldExit()) return;

        pluginModel_.addPlugin(info);
        newPluginsFound_.fetch_add(1);

        if (incWriter_ && incWriter_->isOpen())
            incWriter_->append(info);

        triggerAsyncUpdate();
    };

    scanner_.scanDirectories(directories_, opts, progressCb, pluginFoundCb);

    scanning_.store(false);
    scanDone_.store(true);
    triggerAsyncUpdate();
}

//==============================================================================
// Message thread update
//==============================================================================
void MainComponent::handleAsyncUpdate()
{
    bool hadNew = pluginModel_.drainAndRebuild();
    if (hadNew)
        pluginList_.updateContent();

    {
        juce::ScopedLock sl(statusLock_);
        if (scanning_.load() && currentFile_.isNotEmpty())
            setStatus("Scanning: " + currentFile_);
    }

    updateCount();

    if (scanDone_.load())
    {
        scanDone_.store(false);

        if (incWriter_)
        {
            incWriter_->close();
            incWriter_.reset();
        }

        // Always write a clean final copy
        AppState::saveScanResults(pluginModel_.getAllPlugins());

        const int total    = pluginModel_.getTotalCount();
        const int newFound = newPluginsFound_.load();
        const int errors   = scanner_.lastErrorCount();

        juce::String msg;
        if (scanNewOnly_)
        {
            if (newFound == 0)
                msg = "Scan New Only complete — no new plugins found";
            else
                msg = "Scan New Only complete — " + juce::String(newFound) +
                      " new plugin" + (newFound != 1 ? "s" : "") + " found"
                      " (" + juce::String(total) + " total)";
        }
        else
        {
            msg = "Full scan complete — " + juce::String(total) +
                  " plugin" + (total != 1 ? "s" : "") + " found";
        }

        if (errors > 0)
            msg += " · " + juce::String(errors) + " file" +
                   (errors != 1 ? "s" : "") + " failed (see failed_plugins.txt)";

        stopTimer();
        setStatus(msg);
        updateButtons();
    }
}

//==============================================================================
void MainComponent::onFilterChanged()
{
    pluginModel_.setFilter(filterBox_.getText());
    pluginList_.updateContent();
    pluginList_.repaint();
    updateCount();
}

//==============================================================================
void MainComponent::onExport()
{
    if (pluginModel_.getTotalCount() == 0) return;

    if (fileChooser_ != nullptr) return;

    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Save Plugin List",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
            .getChildFile("plugins.json"),
        "*.json");

    juce::Component::SafePointer<MainComponent> safe(this);

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::saveMode |
        juce::FileBrowserComponent::canSelectFiles |
        juce::FileBrowserComponent::warnAboutOverwriting,
        [safe](const juce::FileChooser& fc)
        {
            if (safe != nullptr)
            {
                auto dest = fc.getResult();
                if (dest != juce::File{})
                {
                    auto src = AppState::getScanResultsFile();
                    if (src.existsAsFile())
                        src.copyFileTo(dest);
                    else
                        dest.replaceWithText(juce::String(
                            JsonWriter::writePluginList(
                                safe->pluginModel_.getAllPlugins(), true)));
                    safe->setStatus("Exported to: " + dest.getFileName());
                }
            }
            juce::MessageManager::callAsync([safe]()
            {
                if (safe != nullptr) safe->fileChooser_.reset();
            });
        });
}

//==============================================================================
void MainComponent::onImport()
{
    if (fileChooser_ != nullptr) return;

    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Import Plugin JSON",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
        "*.json");

    juce::Component::SafePointer<MainComponent> safe(this);

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& fc)
        {
            if (safe != nullptr)
            {
                auto f = fc.getResult();
                if (f != juce::File{})
                {
                    juce::String err;
                    if (!safe->importFromFile(f, err))
                    {
                        juce::AlertWindow::showMessageBoxAsync(
                            juce::MessageBoxIconType::WarningIcon,
                            "Import Failed", err);
                    }
                    else
                    {
                        safe->pluginList_.updateContent();
                        safe->updateCount();
                        safe->updateButtons();
                        safe->setStatus("Imported " +
                            juce::String(safe->pluginModel_.getTotalCount()) +
                            " plugins from: " + f.getFileName());
                    }
                }
            }
            juce::MessageManager::callAsync([safe]()
            {
                if (safe != nullptr) safe->fileChooser_.reset();
            });
        });
}

//==============================================================================
bool MainComponent::importFromFile(const juce::File& file, juce::String& errorOut)
{
    if (!file.existsAsFile())
    {
        errorOut = "File not found.";
        return false;
    }

    auto parsed = juce::JSON::parse(file.loadFileAsString());
    auto* arr   = parsed.getArray();

    if (!arr)      { errorOut = "File does not contain a JSON array."; return false; }
    if (arr->isEmpty()) { errorOut = "JSON array is empty."; return false; }

    for (auto& v : *arr)
    {
        auto* obj = v.getDynamicObject();
        if (!obj ||
            obj->getProperty("name").toString().isEmpty()   ||
            obj->getProperty("path").toString().isEmpty()   ||
            obj->getProperty("format").toString().isEmpty())
        {
            errorOut = "One or more entries are missing required fields "
                       "(name, path, format).";
            return false;
        }
    }

    std::vector<PluginInfo> imported;
    imported.reserve((size_t)arr->size());
    for (auto& v : *arr)
    {
        if (auto* obj = v.getDynamicObject())
        {
            PluginInfo p;
            p.name            = obj->getProperty("name").toString().toStdString();
            p.vendor          = obj->getProperty("vendor").toString().toStdString();
            p.format          = obj->getProperty("format").toString().toStdString();
            p.path            = obj->getProperty("path").toString().toStdString();
            p.version         = obj->getProperty("version").toString().toStdString();
            p.uid             = obj->getProperty("uid").toString().toStdString();
            p.category        = obj->getProperty("category").toString().toStdString();
            p.descriptiveName = obj->getProperty("descriptiveName").toString().toStdString();
            imported.push_back(std::move(p));
        }
    }

    pluginModel_.clear();
    pluginModel_.loadFrom(imported);
    AppState::saveScanResults(imported);
    return true;
}
