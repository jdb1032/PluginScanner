#pragma once

/**
 * AaxMetadataReader
 *
 * Extracts plugin metadata from a .aaxplugin bundle directory on Windows
 * without loading the DLL or requiring Pro Tools.
 *
 * Strategy:
 *   1. Locate the main plugin DLL inside the bundle:
 *          BundleName.aaxplugin\Contents\Win64\BundleName.aaxplugin
 *   2. Read Windows VERSIONINFO resources from that DLL using
 *      GetFileVersionInfo / VerQueryValue.
 *   3. Extract: ProductName    → name
 *               CompanyName    → vendor
 *               ProductVersion → version
 *   4. Fall back to the bundle folder name if VERSIONINFO is absent.
 *
 * Why not use the AAX SDK?
 *   The AAX SDK is for plugin developers, not hosts.  Loading AAX DLLs
 *   and calling AAXGetPlugIn() outside a Pro Tools context is undefined
 *   behaviour and often crashes.  VERSIONINFO is always present, safe to
 *   read, and gives us the metadata we need.
 *
 * Implementation is in AaxMetadataReader.cpp so Windows API headers
 * (windows.h, winver.h) are isolated from the rest of the build.
 */

#include <JuceHeader.h>
#include <string>

struct AaxMetadata
{
    std::string name;
    std::string vendor;
    std::string version;
    bool        fromVersionInfo = false;   // false = derived from filename only
};

class AaxMetadataReader
{
public:
    /**
     * Read metadata for a .aaxplugin bundle directory.
     * Always succeeds — falls back to bundle name when VERSIONINFO unavailable.
     */
    static AaxMetadata read(const juce::File& bundleDir);

private:
#if JUCE_WINDOWS
    static void readVersionInfo(const juce::File& dll, AaxMetadata& meta);
#endif

    AaxMetadataReader() = delete;
};
