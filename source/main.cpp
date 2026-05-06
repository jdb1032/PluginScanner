#include "MainWindow.h"
#include "CrashLogger.h"
#include <JuceHeader.h>

class PluginScannerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName()    override { return "Plugin Scanner"; }
    const juce::String getApplicationVersion() override { return "2.0.0"; }
    bool moreThanOneInstanceAllowed()           override { return true; }

    void initialise(const juce::String&) override
    {
        CrashLogger::install();
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override
    {
        CrashLogger::markCleanExit();
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const juce::String&) override {}

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(PluginScannerApp)
