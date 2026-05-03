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
 *   3. Extract: ProductName  → name
 *               CompanyName  → vendor
 *               ProductVersion → version
 *   4. Fall back to the bundle folder name if VERSIONINFO is absent.
 *
 * Why not use the AAX SDK?
 *   The AAX SDK is for plugin developers, not hosts.  Loading AAX DLLs
 *   and calling AAXGetPlugIn() outside a Pro Tools context is undefined
 *   behaviour and often crashes.  VERSIONINFO is always present, safe to
 *   read, and gives us the metadata we need.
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
    static AaxMetadata read(const juce::File& bundleDir)
    {
        AaxMetadata meta;

        // Derive a sensible fallback name from the bundle folder name
        // ("Serum.aaxplugin" → "Serum")
        meta.name   = bundleDir.getFileNameWithoutExtension().toStdString();
        meta.vendor = "(vendor unknown)";

#if JUCE_WINDOWS
        // Locate Contents\Win64\<BundleName>.aaxplugin  (the main DLL)
        juce::File win64 = bundleDir.getChildFile("Contents")
                                    .getChildFile("Win64");

        if (win64.isDirectory())
        {
            // The main DLL has the same name as the bundle directory
            juce::String dllName =
                bundleDir.getFileName();                 // "Serum.aaxplugin"
            juce::File mainDll = win64.getChildFile(dllName);

            if (!mainDll.existsAsFile())
            {
                // Some bundles use a slightly different name — take the first
                // .aaxplugin file in Win64 as a fallback
                auto candidates = win64.findChildFiles(
                    juce::File::findFiles, false, "*.aaxplugin");
                if (!candidates.isEmpty())
                    mainDll = candidates[0];
            }

            if (mainDll.existsAsFile())
                readVersionInfo(mainDll, meta);
        }
#endif

        return meta;
    }

private:
#if JUCE_WINDOWS
    static void readVersionInfo(const juce::File& dll, AaxMetadata& meta)
    {
        const juce::String path = dll.getFullPathName();
        const wchar_t* wpath    = path.toWideCharPointer();

        DWORD handle = 0;
        DWORD size   = ::GetFileVersionInfoSizeW(wpath, &handle);
        if (size == 0)
            return;

        std::vector<BYTE> buf(size);
        if (!::GetFileVersionInfoW(wpath, handle, size, buf.data()))
            return;

        // ── Enumerate available language/codepage pairs ───────────────────────
        struct LangCodePage { WORD lang; WORD codePage; };
        LangCodePage* trans = nullptr;
        UINT transLen       = 0;

        if (!::VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation",
                              (LPVOID*)&trans, &transLen) || transLen == 0)
        {
            // No translation table — try the common English/Unicode pair
            static LangCodePage fallback = { 0x0409, 0x04B0 };
            trans    = &fallback;
            transLen = sizeof(LangCodePage);
        }

        const UINT numLangs = transLen / sizeof(LangCodePage);

        for (UINT i = 0; i < numLangs; ++i)
        {
            wchar_t subBlock[64];

            auto query = [&](const wchar_t* field) -> juce::String
            {
                ::wsprintfW(subBlock, L"\\StringFileInfo\\%04x%04x\\%s",
                            trans[i].lang, trans[i].codePage, field);
                void*  valPtr = nullptr;
                UINT   valLen = 0;
                if (::VerQueryValueW(buf.data(), subBlock, &valPtr, &valLen)
                    && valLen > 0 && valPtr != nullptr)
                {
                    return juce::String(reinterpret_cast<const wchar_t*>(valPtr));
                }
                return {};
            };

            juce::String productName = query(L"ProductName");
            juce::String companyName = query(L"CompanyName");
            juce::String productVer  = query(L"ProductVersion");

            // Accept the first language that gives us a non-empty product name
            if (productName.isNotEmpty())
            {
                meta.name            = productName.trim().toStdString();
                meta.fromVersionInfo = true;

                if (companyName.isNotEmpty())
                    meta.vendor = companyName.trim().toStdString();

                if (productVer.isNotEmpty())
                    meta.version = productVer.trim().toStdString();

                break;
            }

            // If ProductName is empty, try FileDescription as a fallback
            juce::String fileDesc = query(L"FileDescription");
            if (fileDesc.isNotEmpty() && fileDesc != meta.name)
            {
                meta.name            = fileDesc.trim().toStdString();
                meta.fromVersionInfo = true;

                if (companyName.isNotEmpty())
                    meta.vendor = companyName.trim().toStdString();
                if (productVer.isNotEmpty())
                    meta.version = productVer.trim().toStdString();

                break;
            }
        }
    }
#endif   // JUCE_WINDOWS

    AaxMetadataReader() = delete;
};
