# PluginScanner

A native C++ audio plugin scanner built with **JUCE** and **CMake**, targeting **Visual Studio 2022**.

Enumerates VST2, VST3, and AAX plugins the same way a professional DAW does —
by loading plugin factories through JUCE APIs and asking *the plugins themselves*
for their metadata. No filename heuristics. No PowerShell. No external processes.

---

## Features

| Capability | Detail |
|---|---|
| **VST2** | Full enumeration via `VSTPluginFormat::findAllTypesForFile()` |
| **VST3** | IPluginFactory class enumeration via `VST3PluginFormat` |
| **WaveShell** | Auto-expanded into individual plugins (CLA-2A, SSL G-Comp, …) |
| **AAX** | Full metadata with AAX SDK; fallback detection without it |
| **Crash isolation** | SEH (`__try/__except`) on Windows prevents one bad plugin from killing the scan |
| **Deduplication** | Cross-format duplicates removed by (name, vendor, format, path) key |
| **JSON output** | Clean UTF-8 JSON array on stdout; diagnostics on stderr |

---

## Prerequisites

| Tool | Required | Notes |
|---|---|---|
| Visual Studio 2022 | Yes | C++ workload with MSVC v143 |
| CMake 3.22+ | Yes | Bundled with VS 2022 or from cmake.org |
| JUCE 7.x | Yes | Auto-fetched **or** provided via `-DJUCE_PATH` |
| VST2 SDK (vstsdk2.4) | Optional | Enable VST2 scanning |
| Avid AAX SDK | Optional | Enable full AAX metadata |

---

## Build

### 1 — Quick start (JUCE fetched automatically)

```batch
git clone https://github.com/you/PluginScanner.git
cd PluginScanner

cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The binary is written to `build\PluginScanner_artefacts\Release\PluginScanner.exe`.

---

### 2 — Use a local JUCE checkout

```batch
cmake -B build -G "Visual Studio 17 2022" -A x64 ^
      -DJUCE_PATH="C:\JUCE"
cmake --build build --config Release
```

---

### 3 — Enable VST2 scanning

You need the Steinberg VST2 SDK (`vstsdk2.4`). Point CMake at the folder that
contains `pluginterfaces/vst2.x/aeffect.h`:

```batch
cmake -B build -G "Visual Studio 17 2022" -A x64 ^
      -DJUCE_PATH="C:\JUCE" ^
      -DVST2_SDK_PATH="C:\SDKs\vstsdk2.4"
cmake --build build --config Release
```

---

## Usage

```
PluginScanner [options] <dir1> [dir2] ...

Options:
  --compact       Compact (non-indented) JSON output
  --verbose       Write progress info to stderr
  --no-recurse    Do not recurse into sub-directories
```

### Typical invocation

```batch
PluginScanner.exe ^
    "C:\Program Files\VSTPlugins" ^
    "C:\Program Files\Steinberg\VSTPlugins" ^
    "C:\Program Files\Common Files\VST3"
```

### Pipe to jq

```batch
PluginScanner.exe "C:\Program Files\Common Files\VST3" | jq ".[].name"
```

### Save to file

```batch
PluginScanner.exe --compact "C:\Program Files\VSTPlugins" > plugins.json
```

---

## Output format

A single JSON array on stdout. Each element:

```jsonc
{
  "name":            "CLA-2A",           // required — from plugin factory
  "vendor":          "Waves",            // required — from plugin factory
  "format":          "VST2",             // required — "VST2" | "VST3" | "AAX"
  "path":            "C:\\…\\WaveShell-VST 16.0.dll",  // required

  "version":         "16.0.0",           // optional
  "uid":             "574156455",        // optional — hex FourCC (VST2) or UID hash
  "category":        "Compressor",       // optional
  "descriptiveName": "CLA-2A Compressor" // optional — only when different from name
}
```

---

## WaveShell behaviour

`WaveShell-VST 16.x.dll` is a VST2 shell that embeds many Waves plugins.
The scanner does **not** special-case it. JUCE's `VSTPluginFormat::findAllTypesForFile()`
calls the shell factory and gets back one `PluginDescription` per embedded plugin.
Each becomes a separate JSON entry:

```json
[
  { "name": "CLA-2A",    "vendor": "Waves", "format": "VST2", … },
  { "name": "CLA-3A",    "vendor": "Waves", "format": "VST2", … },
  { "name": "SSL G-Comp","vendor": "Waves", "format": "VST2", … },
  { "name": "RComp",     "vendor": "Waves", "format": "VST2", … }
]
```

---

## Project layout

```
PluginScanner/
├── CMakeLists.txt
└── src/
    ├── main.cpp             Entry point, argument parsing, JUCE init
    ├── Scanner.h / .cpp     Core JUCE-based discovery engine
    ├── PluginExtractor.h / .cpp   juce::PluginDescription → PluginInfo
    ├── JsonWriter.h / .cpp  PluginInfo[] → UTF-8 JSON string
```

---

## Architecture decisions

### Why `findAllTypesForFile()` instead of `KnownPluginList::scanAndAddFile()`?

`findAllTypesForFile()` returns the raw `OwnedArray<PluginDescription>` directly,
giving us full control over deduplication, error handling, and output ordering.
`KnownPluginList` is designed for DAW-style persistent caching; we don't need
persistence between runs.

### Why in-process loading instead of a helper subprocess?

The requirements explicitly prohibit spawning external processes per file.
Crash isolation is achieved on Windows via SEH (`__try/__except`), which catches
access violations that would otherwise terminate the process.

### Why a hand-rolled JSON serialiser?

To keep the binary self-contained with no third-party JSON library dependency.
The output schema is fixed and simple; a 60-line serialiser is more maintainable
than adding nlohmann/json or RapidJSON to the CMake graph.

---

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Zero VST2 results | VST2 SDK not provided | Pass `-DVST2_SDK_PATH=…` |
| Scan hangs | Plugin with blocking constructor | Kill and add dir to exclude list |
| `[]` output | Directories don't exist or are empty | Check paths; use `--verbose` |
| AAX shows `(AAX — SDK required…)` as vendor | AAX SDK not linked | Add AAX SDK and set `JUCE_PLUGINHOST_AAX=1` |
