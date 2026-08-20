# TurboMetaBot Injector

**Status (2026-08-13):** DIM Build trusted (TMBI-129). Pack **0.1.21** — App **Scene ID gate** (CT+compat → hierarchy-aware confirm mesh↔base → categories); gate fires only on package-internal DSF refs (TMBI-188); Scene ID editor persists window state (TMBI-186). Plugin never raises missing-CompatibilityBase attention (TMBI-187). Wardrobe + accessory synonym leaves (0.1.16–0.1.19). Explorer §1.1 Studio smoke PASS. Full suite **11/11**. **Next:** TMBI-144, TMBI-148/149, TMBI-147, TMBI-157..160. Live DIM install is **last** (TMBI-68).  
**Host:** standalone Qt worker + Daz review plugin (Option C)  
**Stack:** C++ / Qt 6.10.3 (same toolchain as the Metadata Browser)

Creates Smart Content metadata and DIM packages for third-party zips that lack CMS metadata.

## Product boundary

This folder is a **separate product** inside the TurboMetaBot monorepo. It does **not** share paths with the Metadata Browser:

| Path | Owns |
|------|------|
| `plugin/` (repo root) | Metadata Browser Daz plugin |
| `docs/` (repo root) | Browser docs + shared Daz/CMS reference |
| **`injector/`** (this tree) | Injector app, review plugin, shared contract library, rule pack, Injector docs |

Do not place Injector files under root `plugin/`, root `docs/`, or `releases/` — those remain Browser-owned.

## Product laws (short)

1. Explicit **Save** only (no autosave); bulk Save = dirty fields only (§1.1)
2. User close = **submit**; Studio exit ≠ submit
3. **Build DIM package** = staged Content + Support + Manifest/Supplement → persistent zip under `Documents/TurboMetaBot Injector/Packages` (optional gzip); live install last
4. Live DIM install last (TMBI-68)
5. Tracker YAML (`docs/TMBI-project-tracker.yaml`): edit one `TMBI-NN:` block in place only
6. Plugin explorer laws: DesignContract §1.1 (selection freeze while dirty; yellow parent / green field-section chrome)
7. GUI ingest pauses for **Scene ID confirmation** after compatibility minting, but only for DUFs whose loaded geometry references package-internal `.dsf` files (CLI auto-accepts)

## Layout

```
injector/
  app/                   Standalone Qt Widgets executable
  plugin/                Injector review/edit Daz plugin
  shared/                MetadataModel + IPC framing
  config/inference/      Default YAML rule pack (layout + stages + review_attention.yaml)
  third_party/miniz/     Vendored zip (extract + DIM compress)
  third_party/yaml-cpp/  Vendored YAML parser for rule packs
  docs/                  Injector product law and architecture (start at HANDOFF.md)
  scripts/               Tracker validate helper (check only)
```

## Build

From the **`injector/` folder**:

```cmd
scripts\build-injector.bat
```

App only (no Daz SDK / no plugin deploy):

```cmd
scripts\build-injector.bat app
```

Core regression tests are registered with CTest when `BUILD_TESTING=ON` (the default):

```cmd
C:\Qt\Tools\CMake_64\bin\cmake.exe --build build\injector --target tmbi_core_tests tmbi_duf_reader_tests
C:\Qt\Tools\CMake_64\bin\ctest.exe --test-dir build\injector --output-on-failure
```

Outputs in `build\injector\output\`:

| Artifact | Role |
|----------|------|
| `TurboMetaBotInjector.exe` | Standalone app (+ Qt DLLs via windeployqt) |
| `dsp_turbometabot_injector.dll` | Review plugin → Studio `plugins\` (close Studio first) |
| `config/inference/` | Rule pack copied beside the exe |

Build also overwrites `Documents\…\Scripts\turbometabot\InjectorReview.dsa`.

Headless smoke:

```cmd
build\injector\output\TurboMetaBotInjector.exe --ingest-zip path\to\vendor.zip
build\injector\output\TurboMetaBotInjector.exe --ingest-zip path\to\vendor.zip --build-package
```

`--build-package` writes Support `.dsx`/`.dsa` paths only (no zip). App log: `%LOCALAPPDATA%\TurboMetaBot\Injector\logs\`.

## Start here (docs)

1. `docs/HANDOFF.md` — **next agent entry point** (includes locked product laws)
2. `docs/PLUGIN_LIFETIME.md` — required before any `plugin/` work
3. `docs/DesignContract.md`
4. `docs/Architecture.md` (§0 / §0.1 / §0.2)
5. `docs/TMBI-project-tracker.yaml` — edit one `TMBI-NN:` block in place; `python injector/scripts/check_tmbi_tracker.py` validates only

## Distribution intent

Injector ships **with** TurboMetaBot (same repo, same Qt 6.10.3 toolchain). Releases remain **separate artifacts** (Browser zip vs Injector zip), not one merged DLL.
