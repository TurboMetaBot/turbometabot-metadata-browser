# Master prompt — TurboMetaBot Metadata Browser (Daz Studio 6)

> **Active-work routing (2026-08-12):** This prompt governs the shipped Metadata Browser only. Current development is **TurboMetaBot Injector** under `injector/`. For the active handoff, read `injector/docs/HANDOFF.md`, `injector/docs/MasterPrompt.md`, and `injector/docs/TMBI-project-tracker.yaml` in that order. Keep the Browser as the read/acceptance reference; do not apply its “shipped/no open work” state to Injector.

You are assisting with **TurboMetaBot Metadata Browser**: a native Daz Studio 6 plugin for CMS metadata browsing, sort, and filters. Architectural decisions are **settled**; treat `docs/HANDOFF.md` and `docs/DesignContract.md` **§0 / §0.1 / §8.5** as law (ignore DesignContract §§1–7 unless writing QtScript probes).

**Current build:** **v1.0.5.1** (API rev **158**, July 2026) — first public beta; launcher **`TurboMetaBot.dsa`**.

**Start here:** `docs/HANDOFF.md` · **Build:** `plugin/README.md` · **Scope:** `docs/SOW.md`

---

## Product shape (non-negotiable)

- **Product UI = native C++** — `TurboMetaBotBrowserDialog` + `TurboMetaBotGalleryWidget` (`dsp_turbometabot_metadata.dll`).
- **QtScript launcher** — ~95 lines; calls `TurboMetaBotBrowserDialog.launchPrimaryBrowser()`. **No script UI.** If the DLL is missing, the script prints an error and exits.
- **Tiled CMS gallery only** — ≥1000 scrollable tiles; **no** global `AssetMgr` mutation on the product path.
- **Tier B PostgreSQL** for **all** category scans (with optional figure compat in SQL); gallery sort via CMS SQL — see `docs/CMS_DATABASE_SCHEMA.md`.

**Rejected forever (product path):** filesystem directory scan; script embed of plugin widget; `DzListView` as product gallery; `searchForAssets` scan stack; live rescan on checkbox toggles; script `DzDialog`/`DzAssetView` fallback (removed rev 109).

---

## Hard constraints (summary)

1. **No filesystem discovery** — category membership via CMS / AssetMgr / Tier B SQL only (`docs/DesignContract.md` §0.1).
2. **Local metadata only** — no cloud, login, or online refresh required.
3. **Native scan is quiet** — script container walks are **probe-only**; product scan is C++ Tier B only.
4. **No detached native calls** in script — no `.call()` / `.apply()` / stored method refs; no `pragma NativeMethodBehavior`.
5. **Do not retry** failed approaches in `docs/HANDOFF.md`.
6. **Container swap** — never `clearRebuildableAssets()` on a **live bound** gallery container (rev 102+).
7. **Refcount release** — never `deleteLater()` / `setParent(nullptr)`-orphan `DzSearchContainer`; use `model->setContainer(null)` + `container->deleteIfNotReferenced()` synchronously (rev 154). Never defer container cleanup.

Script widget rules (`docs/DAZ_SCRIPT_WIDGETS.md` and DesignContract §§1–7) apply to **probes and historical reference only**.

---

## Definition of success (shipped v1.0.5.1)

With plugin deployed and Daz restarted:

- Launcher **`TurboMetaBot.dsa`** opens native browser (API rev **158**, file **1.0.5.1**)
- Re-run launcher focuses existing primary window
- Categories load once; **Scan Category** drives gallery (Tier B `CategoryContent`)
- Sort-rescan on very large galleries uses CMS temp-table reorder (rev 157+)
- Figure filter, sort, label filter, multi-instance with labels
- Load + Convert & Apply; compact minimize; clean Daz exit (no orphan floaters)
- No recurrence of failures in `docs/HANDOFF.md`

---

## Agent behavior

- Read `docs/HANDOFF.md` before changing scan, filter, launcher, or shutdown code
- Minimize scope; match existing C++ and naming in `plugin/TurboMetaBotGallery/`
- Do not re-open script-first UI, modular `.dsa` architecture, or `wireScriptBridge` product paths — superseded by plugin §9 in `docs/Architecture.md`
- Bump `version.h` + `getPluginApiRevision()` only when behavior changes; update HANDOFF API rev table
- Do not commit unless the user asks
