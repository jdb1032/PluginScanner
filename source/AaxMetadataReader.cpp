#include "AaxMetadataReader.h"

// Windows API headers must come before any header that defines WIN32_LEAN_AND_MEAN
// so that winver.h (version-info functions) is included.  We include them here in
// the .cpp to keep the header clean and avoid polluting every translation unit that
// only needs the AaxMetadata struct.
#if JUCE_WINDOWS
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <winver.h>   // GetFileVersionInfo, VerQueryValue
#  include <vector>
#endif

//==============================================================================
AaxMetadata AaxMetadataReader::read(const juce::File& bundleDir)
{
    AaxMetadata meta;

    // Sensible fallback: strip the .aaxplugin extension from the folder name.
    // "Serum.aaxplugin" → "Serum"
    meta.name   = bundleDir.getFileNameWithoutExtension().toStdString();
    meta.vendor = "(vendor unknown)";

#if JUCE_WINDOWS
    // Locate Contents\Win64\<BundleName>.aaxplugin  (the actual DLL)
    const juce::File win64 = bundleDir.getChildFile("Contents")
                                      .getChildFile("Win64");

    if (win64.isDirectory())
    {
        // The inner DLL shares the bundle's full filename ("Serum.aaxplugin")
        juce::File mainDll = win64.getChildFile(bundleDir.getFileName());

        if (!mainDll.existsAsFile())
        {
            // Some bundles use a slightly different inner name — take the first
            // .aaxplugin file found in Win64/ as a fallback.
            const auto candidates = win64.findChildFiles(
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

//==============================================================================
#if JUCE_WINDOWS
void AaxMetadataReader::readVersionInfo(const juce::File& dll, AaxMetadata& meta)
{
    const juce::String path = dll.getFullPathName();
    const wchar_t*     wpath = path.toWideCharPointer();

    DWORD dummy = 0;
    const DWORD size = ::GetFileVersionInfoSizeW(wpath, &dummy);
    if (size == 0)
        return;

    std::vector<BYTE> buf(static_cast<size_t>(size));
    if (!::GetFileVersionInfoW(wpath, 0, size, buf.data()))
        return;

    // ── Enumerate available language/codepage pairs ───────────────────────────
    struct LangCodePage { WORD language; WORD codePage; };

    LangCodePage* trans   = nullptr;
    UINT          transLen = 0;

    if (!::VerQueryValueW(buf.data(),
                          L"\\VarFileInfo\\Translation",
                          reinterpret_cast<LPVOID*>(&trans),
                          &transLen)
        || transLen == 0)
    {
        // No translation table — fall back to English/Unicode
        static LangCodePage englishUnicode = { 0x0409, 0x04B0 };
        trans    = &englishUnicode;
        transLen = static_cast<UINT>(sizeof(LangCodePage));
    }

    const UINT numLangs = transLen / static_cast<UINT>(sizeof(LangCodePage));

    for (UINT i = 0; i < numLangs; ++i)
    {
        // Build the sub-block path for this language/codepage.
        wchar_t subBlock[64];

        auto queryString = [&](const wchar_t* field) -> juce::String
        {
            ::wsprintfW(subBlock,
                        L"\\StringFileInfo\\%04x%04x\\%s",
                        trans[i].language, trans[i].codePage, field);

            void* valPtr = nullptr;
            UINT  valLen = 0;

            if (::VerQueryValueW(buf.data(), subBlock, &valPtr, &valLen)
                && valLen > 0 && valPtr != nullptr)
            {
                return juce::String(reinterpret_cast<const wchar_t*>(valPtr));
            }
            return {};
        };

        const juce::String productName = queryString(L"ProductName");
        const juce::String companyName = queryString(L"CompanyName");
        const juce::String productVer  = queryString(L"ProductVersion");

        if (productName.isNotEmpty())
        {
            meta.name            = productName.trim().toStdString();
            meta.fromVersionInfo = true;

            if (companyName.isNotEmpty())
                meta.vendor = companyName.trim().toStdString();

            if (productVer.isNotEmpty())
                meta.version = productVer.trim().toStdString();

            return;   // done — first matching language wins
        }

        // FileDescription as a secondary fallback when ProductName is blank
        const juce::String fileDesc = queryString(L"FileDescription");
        if (fileDesc.isNotEmpty())
        {
            meta.name            = fileDesc.trim().toStdString();
            meta.fromVersionInfo = true;

            if (companyName.isNotEmpty())
                meta.vendor = companyName.trim().toStdString();

            if (productVer.isNotEmpty())
                meta.version = productVer.trim().toStdString();

            return;
        }
    }
}
#endif   // JUCE_WINDOWS
