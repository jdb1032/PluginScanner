# PluginScanner

A native Windows GUI application for discovering and cataloguing VST2, VST3, and AAX audio plugins. Built with **JUCE** and **CMake**, targeting **Visual Studio 2022**.

Enumerates plugins the same way a professional DAW does — by loading plugin factories through JUCE APIs and asking *the plugins themselves* for their metadata. No filename heuristics. No PowerShell. No external processes.

---

## Features

| Capability | Detail |
|---|---|
| **VST2 scanning** | Full enumeration via `VSTPluginFormat::findAllTypesForFile()` |
| **VST3 scanning** | IPluginFactory class enumeration via `VST3PluginFormat` |
| **AAX scanning** | Bundle detection + VERSIONINFO metadata (no AAX SDK required) |
| **WaveShell** | Shell plugins auto-expanded into individual plugins (CLA-2A, SSL G-Comp, …) |
| **Vendor knowledge base** | `plugin_db.json` resolves vendors for AAX plugins; seeded from built-in data + `vendors-db/` folder; grows with every scan |
| **Full Scan / Scan New Only** | Full scan replaces results; Scan New Only skips already-known file paths so DLLs are never reloaded |
| **Live results** | Plugins appear in the list as they are found; incremental JSON written crash-safely during scan |
| **Grouped list view** | Plugins displayed in a table grouped by vendor with columns for Name, Format, Version, Category, and Location |
| **Real-time filter** | Instant search across name, vendor, format, and path |
| **Export / Import JSON** | Save the current list to any `.json` file; load results from a previously saved file |
| **Persistence** | Directories, scan results, and the plugin knowledge base are saved between sessions |
| **Crash isolation** | SEH (`__try/__except`) on Windows prevents one bad plugin from aborting the scan |
| **Deduplication** | Cross-format duplicates removed by (name, vendor, format, path) key |

---

## Prerequisites

| Tool | Required | Notes |
|---|---|---|
| Windows 10/11 | Yes | x64 |
| Visual Studio 2022 | Yes | C++ Desktop workload, MSVC v143 |
| CMake 3.22+ | Yes | Bundled with VS 2022 or from cmake.org |
| JUCE 7.x | Yes | Auto-fetched via FetchContent **or** provided via `-DJUCE_PATH` |
| VST2 SDK (vstsdk2.4) | Optional | Required to enable VST2 scanning |

No AAX SDK is required. AAX bundles are discovered via directory search and their metadata is read directly from Windows VERSIONINFO resources.

---

## Build

### 1 — Quick start (JUCE fetched automatically)

```batch
git clone https://github.com/jdb1032/PluginScanner.git
cd PluginScanner

cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The executable is written to:

```
build\PluginScanner_artefacts\Release\Plugin Scanner.exe
```

---

### 2 — Use a local JUCE checkout

```batch
cmake -B build -G "Visual Studio 17 2022" -A x64 ^
      -DJUCE_PATH="C:\JUCE"
cmake --build build --config Release
```

---

### 3 — Enable VST2 scanning

Point CMake at the folder containing `pluginterfaces/vst2.x/aeffect.h`:

```batch
cmake -B build -G "Visual Studio 17 2022" -A x64 ^
      -DJUCE_PATH="C:\JUCE" ^
      -DVST2_SDK_PATH="C:\SDKs\vstsdk2.4"
cmake --build build --config Release
```

---

## Usage

Launch `Plugin Scanner.exe`. The window opens with any previously scanned plugins already loaded.

### Directory management

- **Add Folder** — opens a folder browser; the path is saved immediately
- **Remove** — removes the selected directory from the list

Default directories are pre-populated on first launch:

```
C:\Program Files\Common Files\VST3
C:\Program Files\VSTPlugins
C:\Program Files\Steinberg\VSTPlugins
C:\Program Files\Common Files\Avid\Audio\Plug-Ins
```

### Scanning

Click **Scan Plugins**. If results already exist, a dialog offers two modes:

| Mode | Behaviour |
|---|---|
| **Full Scan** | Clears existing results and re-scans all directories |
| **Scan New Only** | Keeps existing results; skips any file path already in the list so no DLL is reloaded — significantly faster on large collections |

A spinner and filename in the status bar show live progress. Plugins appear in the table as they are discovered.

### Filtering

Type in the **Filter** box to instantly narrow the list. The filter matches against name, vendor, format, and file path simultaneously. The counter at the bottom-right updates to show `<filtered> of <total>`.

### Export / Import

- **Export JSON** — saves the full plugin list to a `.json` file of your choice
- **Import JSON** — loads a previously exported file; replaces the current list

---

## Persistent storage

All data files live in `%APPDATA%\PluginScanner\`:

| File | Contents |
|---|---|
| `app_state.json` | Saved plugin directory list |
| `scan_results.json` | Last complete scan results (written incrementally during scan) |
| `plugin_db.json` | Plugin knowledge base used to resolve AAX vendors |
| `crash_log.txt` | Last file being scanned at the time of any unexpected exit |
| `failed_plugins.txt` | Plugins that caused errors or crashes during scanning |

---

## Plugin knowledge base (`plugin_db.json`)

AAX plugins do not expose metadata through JUCE. PluginScanner reads VERSIONINFO resources directly from the DLL inside each `.aaxplugin` bundle (no AAX SDK required). When VERSIONINFO is absent, the knowledge base fills in the vendor and category.

**How it works:**

1. On first run the knowledge base is seeded from:
   - ~300 built-in entries covering FabFilter, iZotope, Waves, Slate Digital, Plugin Alliance / Brainworx, Softube, Antares, Celemony, UAD, Native Instruments, Arturia, Soundtoys, Valhalla DSP, Eventide, Sonnox, and more
   - `vendors-db/waves-plugins.json` — 1,154 Waves plugin entries from a previous scan
   - `vendors-db/audio-vendors.json` — vendor → plugin name lists for 12 major vendors
2. Every VST2/VST3 plugin found during a scan is **upserted** into the knowledge base — vendor and category information accumulates over time
3. During AAX scanning, if VERSIONINFO doesn't provide a vendor, the bundle name is looked up in the knowledge base (normalised: lowercased, "Mono"/"Stereo" suffixes stripped)
4. The knowledge base is saved at the end of every scan

The `plugin_db.json` file is plain JSON and can be edited manually to add or correct entries.

---

## JSON output format

Each plugin entry (in `scan_results.json` or an exported file):

```jsonc
{
  "name":            "CLA-2A",
  "vendor":          "Waves",
  "format":          "VST2",
  "path":            "C:\\Program Files\\VSTPlugins\\WaveShell-VST 16.0.dll",
  "version":         "16.0.0",
  "uid":             "574156455",
  "category":        "Fx|Dynamics",
  "descriptiveName": "CLA-2A Compressor"
}
```

| Field | Always present | Source |
|---|---|---|
| `name` | Yes | Plugin factory |
| `vendor` | Yes | Plugin factory / VERSIONINFO / knowledge base |
| `format` | Yes | `"VST2"`, `"VST3"`, or `"AAX"` |
| `path` | Yes | File path of the DLL or bundle |
| `version` | When available | Plugin factory or VERSIONINFO |
| `uid` | When available | FourCC (VST2) or UID hash (VST3) |
| `category` | When available | Plugin factory or knowledge base |
| `descriptiveName` | When different from name | Plugin factory |

---

## WaveShell behaviour

`WaveShell-VST 16.x.dll` is a VST2 shell that embeds many Waves plugins. JUCE's `VSTPluginFormat::findAllTypesForFile()` queries the shell factory and receives one `PluginDescription` per embedded plugin. Each becomes a separate row in the list.

The VST3 WaveShell bundles are handled identically. An earlier regression caused only ~7 of 27 WaveShell VST3 bundles to scan successfully — the background scan thread had no COM apartment, causing cross-apartment marshaling to fail silently. This is fixed by initialising a COM MTA (`CoInitializeEx(COINIT_MULTITHREADED)`) at the start of every scan.

---

## Project layout

```
PluginScanner/
├── CMakeLists.txt
├── vendors-db/
│   ├── waves-plugins.json          Waves entries (scan-result format)
│   └── audio-vendors.json          Vendor → plugin name lists
└── src/
    ├── Main.cpp                    Entry point, JUCE application init
    ├── MainWindow.h                Top-level resizable window
    ├── MainComponent.h / .cpp      UI layout, scan orchestration, file I/O
    ├── GroupedPluginModel.h / .cpp ListBoxModel: vendor-grouped table with filter
    ├── Scanner.h / .cpp            Core discovery engine (VST2 / VST3 / AAX)
    ├── PluginExtractor.h / .cpp    juce::PluginDescription → PluginInfo
    ├── PluginDb.h / .cpp           Plugin knowledge base (seed, lookup, upsert, save)
    ├── AaxMetadataReader.h / .cpp  VERSIONINFO reader for .aaxplugin bundles
    ├── AppState.h / .cpp           JSON persistence (directories, results, plugin DB)
    ├── JsonWriter.h / .cpp         PluginInfo[] → UTF-8 JSON
    ├── CrashLogger.h / .cpp        Writes last-scanned path for crash diagnosis
    └── FailedPluginLogger.h        Logs plugins that errored during scanning
```

---

## Architecture notes

### Why `findAllTypesForFile()` and not `KnownPluginList`?

`findAllTypesForFile()` returns the raw `OwnedArray<PluginDescription>` directly, giving full control over deduplication, error handling, and ordering. `KnownPluginList` is designed for DAW-style persistent caching; PluginScanner manages its own persistence via `AppState`.

### Why no AAX SDK?

The AAX SDK is for plugin developers, not hosts. Loading AAX DLLs and calling `AAXGetPlugIn()` outside Pro Tools is undefined behaviour and frequently crashes. Windows VERSIONINFO resources are always present, safe to read without loading the DLL, and provide all the metadata needed (name, vendor, version).

### Why a hand-rolled JSON serialiser?

To keep the binary self-contained with no third-party JSON library. The output schema is fixed; the hand-rolled serialiser in `JsonWriter` is ~60 lines and is more maintainable than adding nlohmann/json or RapidJSON to the build.

### COM apartment initialisation (WaveShell fix)

VST3 plugins — especially WaveShell — make COM calls during factory enumeration. JUCE initialises COM (STA via `OleInitialize`) on the message thread only. When the scan runs on a background `juce::Thread`, no COM apartment exists, and cross-apartment marshaling fails silently after the first few loads. `Scanner` initialises a COM MTA (`CoInitializeEx(COINIT_MULTITHREADED)`) at the start of every `scanDirectories()` call to fix this.

---

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| No VST2 results | VST2 SDK not provided at build time | Rebuild with `-DVST2_SDK_PATH=…` |
| WaveShell shows fewer plugins than expected | COM not initialised on scan thread | Already fixed in current build |
| AAX plugins show "(vendor unknown)" | VERSIONINFO absent and plugin not in knowledge base | Add an entry to `plugin_db.json`, or run a VST2/VST3 scan first to populate the DB |
| Scan hangs on a specific plugin | Plugin constructor blocks indefinitely | Check `crash_log.txt` for the filename; remove that directory from scan paths |
| `failed_plugins.txt` has entries | Plugin crashed or returned no types | Informational only — other plugins are unaffected due to SEH crash isolation |
| "Scan New Only" finds nothing new | All file paths already in results | Expected — use Full Scan to re-read metadata from existing files |
