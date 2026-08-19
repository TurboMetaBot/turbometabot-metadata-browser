# TurboMetaBot Metadata Browser — Agent Handoff

> **Active-work routing (2026-08-12):** The Metadata Browser below remains the shipped read-path product and this document remains its historical handoff. Current development is **TurboMetaBot Injector** under `injector/`. A new agent continuing the active project must next read `injector/docs/HANDOFF.md`, then `injector/docs/MasterPrompt.md`, then `injector/docs/TMBI-project-tracker.yaml`. Do not use the Browser statement “No open coding task” as Injector status.

**Last updated:** 2026-08-19 (in-repo API rev **159** — optional remote CMS overlay in `TurboMetaBot.dsa`; shipped public beta remains **v1.0.5.1** / API **158** until the next package cut)  
**Target runtime:** Daz Studio 6 (native plugin + minimal QtScript launcher)  
**Status:** **Phase 2 complete + Metadata Browser shipped.** Product = native **`TurboMetaBotBrowserDialog`**. **`TurboMetaBot.dsa`** is a **plugin-only launcher** (~80 lines) — no script UI fallback. Requires **`dsp_turbometabot_metadata.dll`** (API rev ≥ 7).

**Primary onboarding:** Read this file first, then `plugin/README.md`, `releases/v1.0.5.1/README.md`, `docs/SOW.md`, `docs/DesignContract.md` **§0 / §0.1 / §8.5** (product law; §§1–7 are QtScript probe/historical), and `docs/DAZ_SCRIPT_API_ERRATA.md` §13.

**Design mandates:** Tiled CMS gallery only (no list view as product UX). Minimum **1000 tiles** in one scrollable view. Prefer **no global `AssetMgr` mutation** — see `docs/DesignContract.md` §8.5.

**Data backend:** SDK/AssetMgr for category tree metadata and binding paths to `DzAsset` handles; **Tier B PostgreSQL** for **all** category scan queries (with optional figure compat in SQL), gallery sort `ORDER BY`, and post-scan reorder. Connection defaults to AssetMgr DSN; **loopback only** still overlays local `ContentCluster` port. Non-loopback DSN hosts keep DSN port. Optional `PB.CMS_HOST` (etc.) in `TurboMetaBot.dsa` overlays host/user/password (API rev **159**). **No** SDK container enumeration fallback on scan. **No** `searchForAssets` scan path in plugin (removed rev 70). Filesystem directory scanning remains forbidden.

---

## Next agent — start here (2026-07-29)

**You are taking over a shipped product.** Phase 2 is complete. The browser is **100% native C++**. The launcher script is **~95 lines** and does not build UI.

### Handoff snapshot (this session)

| Item | State |
|------|--------|
| **Release** | **v1.0.5.1** — **first public beta** (GPL-3.0); staged `releases/v1.0.5.1/` |
| **Versions** | File **1.0.5.1** · API rev **158** · launcher **`TurboMetaBot.dsa`** (renamed from `pose_browser.dsa`) |
| **Docs** | DesignContract product law = §0 / §0.1 / §8.5; public release README is first-ship framing (not “carried from”) |
| **Git** | Repo may show **no commits yet** / all files untracked — **do not `git init` or commit** unless the user asks |
| **No open coding task** | Product is stable at scale (very large galleries). Optional polish only |

**Validated recently:** large Default/Poses scan + close (refcount release); largeRescan without CTD; Sort-by on a very large gallery via CMS temp-table reorder (seconds, no full-rescan fallback).

### Read order (15 min)

1. This file — current state, safe rules, failed approaches
2. `docs/SOW.md` — scope and success criteria
3. `plugin/README.md` — build, script API surface
4. `docs/DesignContract.md` **§0 / §0.1 / §8.5** — product law (skip §§1–7 unless writing probes)
5. `docs/DAZ_SCRIPT_API_ERRATA.md` §13 — native plugin patterns (container swap, refcount release, CMS reorder, shutdown)
6. `docs/Architecture.md` §9 — as-built module map only (§§5–7 are superseded)
7. `releases/v1.0.5.1/README.md` — install + validation checklist

**Ignore for product work:** script `DzDialog`/`DzAssetView` fallback (removed rev **109**), modular `.dsa` architecture (never shipped), `App.__TurboMetaBotPB` callback bridge in the product launcher (`wireScriptBridge=false`).

### Current release

| Item | Value |
|------|--------|
| File version | **1.0.5.1** (`plugin/TurboMetaBotGallery/version.h` — PLUGIN_REV 5, BUILD 1) |
| API rev | **158** (`getPluginApiRevision()` / `productApiRevision()`) |
| Staged package | `releases/v1.0.5.1/` (**first public beta**) |
| Launcher | **`TurboMetaBot.dsa`** |
| Build | `scripts\build-plugin-release.bat` — **close Daz first** |
| License | **GNU GPL v3** (`LICENSE`) |

**Signed off 2026-07-29** — first public beta cut; launcher rename; GPL-3.0.

### Shipped in v1.0.5.1 — first public beta (API rev 158)

| Change | Detail |
|--------|--------|
| **Public beta cut** | Package `releases/v1.0.5.1/`; file **1.0.5.1**; **GPL-3.0**; first-public README (no “carried from” framing) |
| **Launcher rename** | **`TurboMetaBot.dsa`** replaces `pose_browser.dsa` |

### Pre-public development (API rev 137–157) — archived as v1.0.4.11

| Change | Detail |
|--------|--------|
| **Container lifecycle (137–154)** | Rejected deferred cleanup (150–151) and `setParent(nullptr)` orphaning (152–153). **Refcount release (154):** `releaseRetiredAssetModel()` + `releaseSearchContainer()` / `deleteIfNotReferenced()`; `QPointer` guards; `[scan] release` logs |
| **Shutdown log hygiene (155)** | Track released model ids; pass-through shutdown reason; quiet when nothing left |
| **Rollback UAF (156)** | `LiveGalleryScanRollback` holds `QPointer`; `commit()` before largeRescan model swap |
| **CMS resort bind limit (157)** | `orderRelPathsViaCmsDatabaseImpl`: ≤30K paths keep `IN (?)`; >30K use temp table `tcp_resort_paths` (5K insert batches) + JOIN/ORDER BY — no full-rescan fallback on huge path lists |

### Carried from post–v1.0.4.10 (API rev 128–136)

| Change | Detail |
|--------|--------|
| **CMS worker thread (128)** | Category scan SQL on `QtConcurrent` worker; per-thread DB connections |
| **Foreground/shutdown hardening (129–132)** | Unified foreground helper; compact topmost via `SetWindowPos` |
| **Multi-figure filter + sticky selection (134)** | OR-merge compat IDs across scene multi-selection |
| **Compact reposition (135)** | Native screen-origin save/restore for compact floaters |
| **Stability + hygiene (136)** | Purge superseded containers; failed-scan rollback; wait for scans before app shutdown |

### Shipped in v1.0.4.10 (API rev 116–127)

| Change | Detail |
|--------|--------|
| **Main-minimize orchestration (116–118, 121–122)** | Registry hides all plugin windows when Daz main is minimized; restores on un-minimize; geometry saved through move/resize/suppress/restore; compact restore uses saved full-window rect (not icon position) |
| **Multi-instance restore (119)** | `isActiveBrowserInstance()` includes `m_suppressedForMainMinimize` so spawned instances are not skipped on restore |
| **Foreground debounce (120)** | 150ms debounced `refreshHostForegroundState()`; suspend during compact flag changes; no per-dialog activate/deactivate loop |
| **Content Library (123)** | Tile context menu **Show Asset in Content Library** → `browseToAsset` |
| **Narrow gallery (124–125)** | Minimum width ~one tile; filter toolbar in horizontal clip row (controls clip off-screen when narrow, not removed) |
| **Background compact — all instances (126–127)** | Windows `GetForegroundWindow()` process check; compact topmost via `SetWindowPos` (no hide/show loop); all instances drop behind other apps when Daz loses OS focus |

### Shipped in v1.0.4.9 (API rev 110–115)

| Change | Detail |
|--------|--------|
| **Launcher fallback (110)** | `openPrimaryBrowser()` instance method when static `Q_INVOKABLE` unavailable in QtScript |
| **Compact persistence (111–112)** | Text filter, selection, scroll-to-selected survive compact minimize/restore |
| **Exit crash fix (113–115)** | Safe gallery teardown on app exit; registry collects live dialogs only; no `clearRebuildableAssets()` during destroy |
| **Background compact (115)** | `WindowStaysOnTopHint` only while Daz is active; removed when app is backgrounded |

### Shipped in repo (v1.0.4.2 / rev 109 baseline)

| Change | Detail |
|--------|--------|
| **Product name** | TurboMetaBot **Metadata Browser** (not Pose Browser / TurboContent) |
| **DLL** | `dsp_turbometabot_metadata.dll` (CMake target `turbometabot_metadata`) |
| **Script classes** | `TurboMetaBotBrowserDialog`, `TurboMetaBotGalleryWidget` (GUIDs unchanged) |
| **Category tree root** | **`Default`** and all descendants; only **`Default`** expanded on open (rev 75) |
| **Scan backend** | **Tier B PostgreSQL only** — `CategoryContent` scope (rev 74+); no SDK container walk fallback |
| **Figure filter** | Default **filter to selected figure** (rev 75); optional figure list JSON |
| **Multi-instance** | **New Instance** button; isolated gallery cache per instance (rev 89+) |
| **Instance labels** | Editable **Instance label…** field; shown in title + compact floater (rev 106–107) |
| **Compact minimize** | Custom TurboMetaBot logo; label strip below icon (rev 85, 107) |
| **Text filter** | Debounced tile-label filter; **`&&`** AND, **`||`** OR; cleared on **Scan Category** |
| **Gallery CTD fix** | **Container swap** — never `clearRebuildableAssets()` on live bound gallery (rev 102–105) |
| **Application exit** | Registry shuts down **all** browser windows on `dzApp::closing()` or main-window destroy (rev 108) |
| **Launcher** | **`TurboMetaBot.dsa`** — plugin-only; calls **`TurboMetaBotBrowserDialog.launchPrimaryBrowser()`** (rev 109); re-run focuses existing window |
| **Script deploy path** | `My Library/Scripts/turbometabot/` (incl. `figure_filter_list.json`) |

### Deploy / verify

1. **Build + stage** — `scripts\build-plugin-release.bat` (close Daz first; Admin if copy to Program Files fails).
2. **Staged package** — `releases/v1.0.5.1/` (`dsp_turbometabot_metadata.dll`, `TurboMetaBot.dsa`, `figure_filter_list.json`, `README.md`).
3. **Verify** — `getPluginApiRevision() === 158`, file version **1.0.5.1**, window title **TurboMetaBot Metadata Browser**.
4. **Launcher** — re-run **`TurboMetaBot.dsa`** with browser open → existing window focused (not destroyed); spawned instances remain.
5. **Exit test** — open 2+ browser instances (normal + compact), close Daz — no crash, no orphan floater, process exits.
6. **Background test** — with 2+ compact floaters, Alt+Tab to another app — **all** floaters drop behind (not just instance 1).
7. **Main-minimize test** — minimize Daz from taskbar with multiple instances open — all hide; restore — all return at saved geometry.
8. **Large gallery** — scan a very large category; change Sort by + Scan — expect temp-table ORDER BY log, not full rescan; close window — instant `[scan] release` logs, no CTD on second largeRescan.

### Resolved (rev 102–105) — do not reintroduce

| Crash scenario | Root cause | Fix |
|----------------|------------|-----|
| Sort-rescan on 600+ bound tiles | `clearRebuildableAssets()` on live bound container | Container swap in `rebindScannedAssetsForPaths()` (rev 102) |
| Full category scan after prior bind | `processEvents()` during asset resolve repaints live tiles | Early quiesce `scan.bind.prepLiveGallery` + container swap in `bindCategoryPathScan()` (rev 103) |
| Filter `stand &&` (incomplete / zero match) | Empty rebind cleared live container in-place | Container swap for empty results + `isIncompleteFilterExpression()` deferral (rev 104) |
| Second large rescan CTD (rev 153) | Model unref destroyed container; raw `ownedSearchContainer` / `superseded` used after free | Null raw pointer before unref; `QPointer` guard; refcount release (rev 154) |
| UI freeze on close after deferred cleanup (rev 150–151) | Batch `removeAsset()` / registry deferred release on idle timer | **Rejected** — synchronous `releaseRetiredAssetModel` + `releaseSearchContainer` with diagnostic logs (rev 154) |
| LargeRescan rollback UAF (rev 156) | `LiveGalleryScanRollback` held raw `previousLiveContainer` destroyed by model swap | `QPointer` + `commit()` before swap |
| CMS resort fallback on huge path lists (rev 157) | PostgreSQL 65535 bind-param limit on large `IN (?)` | Temp table path reorder when >30K paths |

### Known limitation

Tier B function name `collectPoseRelPathsViaCmsDatabase` is historical; product scans use **`TcpCmsTierBContentScope::CategoryContent`**. Assets with **no** CMS compatibility row are omitted when figure filter is on (intentional).

### Known leftovers (non-blocking)

| Item | Notes |
|------|--------|
| Empty launcher **probe dialogs** | Script `new TurboMetaBotBrowserDialog()` + `hideBrowser` can leave empty dialogs until `deleteAtShutdown` — product launcher uses `launchPrimaryBrowser()` and is fine |
| `QSqlDatabasePrivate::removeDatabase: connection … still in use` | Occasional Qt warning on CMS connection release — noisy, not a CTD |
| `releasedAssetModelIds` address reuse | Medium hygiene: pointer ids tracked across long rescan sessions could theoretically collide if the same address is recycled; not observed as a bug |
| Morph / encrypted cloud file warnings | Daz content noise during large binds — ignore for product truth |

### Repo hygiene notes

- Git folder name may still be `turbocontent-pose-browser` — product branding in code/docs is **TurboMetaBot**.
- Old release folders (`v1.0.0.2` … `v1.0.4.11`) are **pre-public / archived**; **current public** is **v1.0.5.1**.
- Legacy launcher name **`pose_browser.dsa`** is retired — use **`TurboMetaBot.dsa`**.
- `crash-dump-*` logs may contain old paths/names — ignore for product truth.
- Phase 0 probes still hard-code `Default/Poses/...` test categories — fine for pose-focused probes; not the product tree root.
- Working tree may be entirely untracked until first commit — **do not commit unless user asks**.
- Scrub personal Windows paths before any public push; do not publish the Daz SDK under `reference/`.
### Do not commit unless user asks

Launcher copy under My Library is local deploy only.

---

## Current state (2026-07-29, API rev 158)

### What works

| Area | Implementation |
|------|----------------|
| **Browser shell** | `TurboMetaBotBrowserDialog` — modeless `QDialog`, parented to `DzMainWindow` for focus (rev 13+); multi-instance spawn (rev 89+) |
| **Tile gallery** | `TurboMetaBotGalleryWidget` — `QListView` IconMode + `DzAssetItemModel`; per-model `setItemsPerPage()`; **no** global AssetMgr mutation |
| **Categories** | **`Default`** and descendants via `getCategoryData()`; tree collapsed except **`Default`** on open (rev 75) |
| **Scan** | **Manual only** — **Scan Category**; options apply on **next** scan only. **Always Tier B SQL** (`CategoryContent`): figure filter adds compat CTE; filter off omits compat clause. Bind via AssetMgr path lookup only. **No** SDK container walk fallback. Container swap + refcount release on bind/teardown (rev 102–103, 154). |
| **Gallery sort** | **Sort by** + ↑↓; on **Scan Category** only; CMS reorder SQL (rev 67–68, 100, **157** temp table for >30K paths) |
| **Name filter** | **Filter by name…** — debounced tile **labels**, case-insensitive; **`&&`** AND, **`||`** OR (rev 105); incomplete expr deferred (rev 104); cleared on scan (rev 105) |
| **Figure filter** | CMS compatibility base **ID** in **Tier B SQL** (rev 45+): **default = filter to selected figure** (rev 75); also figure list JSON or none. |
| **Scan UX** | Progress bar + collapsible **Log** (rev 69) + status footer |
| **Apply / Convert** | **Load** footer + double-click; Convert & Apply via tile right-click (rev 81); native apply in C++ only |
| **Compact minimize** | Floating icon; gallery detached while compact (rev 85, 90); OS foreground sync for all instances (rev 127) |
| **Shutdown** | Registry closes all instances on Daz exit (rev 108+); per-dialog unwire (rev 18+) |
| **Release UI** | `TCP_RELEASE_BUILD=ON`: no Type Check toolbar |
| **Launcher** | `scripts/phase2/TurboMetaBot.dsa` — **plugin-only** (~80 lines); `launchPrimaryBrowser()`; re-run focuses existing window |

### Build & deploy

| Item | Path |
|------|------|
| Source | `plugin/TurboMetaBotGallery/` |
| **Release build** | `scripts/build-plugin-release.bat` → `releases/v1.0.5.1/` + Daz plugins folder |
| **Dev / probe build** | `scripts/build-plugin.bat` → `build/ds6-plugin/output/` (`TCP_RELEASE_BUILD=OFF`) |
| Deploy target | `C:\Program Files\DAZ 3D\DAZStudio6\plugins\dsp_turbometabot_metadata.dll` |
| **Rule** | **Close Daz Studio** before deploy; Administrator if copy fails |

### Launcher script (not the product UI)

| Item | Path |
|------|------|
| Source | `scripts/phase2/TurboMetaBot.dsa` |
| Typical deploy | `Documents/DAZ 3D/Studio/My Library/Scripts/turbometabot/TurboMetaBot.dsa` |
| Dev probe | `scripts/probes/plugin_gallery_probe.dsa` |

---

## Plugin API revision history (`getPluginApiRevision()` on dialog)

Reported by dev **Type Check**, scan log `pluginApiRev=`, or `browser.getPluginApiRevision()`. **Current in-repo build** = API rev **159** (`getPluginApiRevision()` in C++). Last public package remains **v1.0.5.1** / API **158**.

| Rev | Summary |
|-----|---------|
| 7–71 | (see prior rows in git history — pose browser evolution, Tier B, sort, log toggle, Metadata Browser rebrand, etc.) |
| **72** | Tier B figure filter: **`CategoryContent`** (all installed user-facing assets in category + compat match) |
| **73** | *(superseded)* SDK container walk for figure filter — **removed in rev 74** |
| **74** | **Tier B only** for all scans — no SDK container enumeration fallback |
| **75** | Figure filter default ON; category tree collapsed except **`Default`** |
| **76–77** | Native apply only (no script double-merge); Z-order / focus fixes |
| **79** | Browser **never hidden** during load/apply |
| **81** | v1.0.3.0 UI: **Load** footer; Convert on tile right-click; figure list JSON beside launcher |
| **82–84** | Figure list config path resolution (launcher + plugin) |
| **85** | Compact minimize (floating icon) |
| **88–90** | Container lifecycle hygiene; multi-instance; compact/peer scan suspend |
| **100** | CMS reorder SQL syntax fix (missing `)` in large `IN` clause) |
| **102** | **Container swap** for sort-rescan rebind — no in-place clear on live gallery |
| **103** | Early quiesce before full category scan replace (`scan.bind.prepLiveGallery`) |
| **104** | Container swap for empty filter rebind; defer incomplete filter expressions |
| **105** | **`||`** OR in text filter; auto-clear text filter on **Scan Category** |
| **106–107** | Editable **instance labels**; compact logo + label strip; UI layout polish (**New Instance**, label beside Figure list) |
| **108** | **Application exit:** registry closes all browser instances on Daz shutdown / main-window destroy; `deleteLater()` after gallery detach; drop compact `StaysOnTopHint` |
| **109** | **Plugin-only launcher** — slim `pose_browser.dsa`; `launchPrimaryBrowser()` / `focusPrimaryBrowserIfOpen()`; script `DzDialog` fallback **removed** |
| **110** | Launcher **`openPrimaryBrowser()`** instance fallback when static QtScript methods unavailable |
| **111–112** | Compact minimize persistence — text filter, selection, scroll-to-selected on restore |
| **113–115** | Application exit crash fix (multi-instance + compact); safe gallery teardown; registry live-dialog collection only |
| **115** | Compact **`StaysOnTopHint`** only while Daz is foreground app |
| **116–118** | Main-window minimize: hide/restore all instances; foreground refresh on main activate/deactivate |
| **119** | Multi-instance restore after main minimize — suppressed instances remain “live” in registry |
| **120** | Debounced foreground refresh; suspend during compact `WindowFlags` changes |
| **121–122** | Saved geometry through main-minimize restore; compact expand restores full-window placement |
| **123** | Context menu **Show Asset in Content Library** |
| **124–125** | Minimum gallery width (~one tile); toolbar horizontal clip (not `Ignored` collapse) |
| **126–127** | Multi-instance background: ignore plugin windows in focus heuristics; Windows OS foreground PID + `SetWindowPos` topmost toggle |
| **128–136** | CMS worker thread; foreground/shutdown hardening; multi-figure filter; compact reposition; container purge after rebind; failed-scan rollback |
| **137–149** | Container lifecycle hardening iterations |
| **150–151** | *(rejected)* Deferred container cleanup — UI freeze on close; opaque diagnostics |
| **152–153** | *(rejected)* Immediate orphan via `setParent(nullptr)` — wrong memory model; CTD on second large rescan |
| **154** | **Refcount-correct synchronous release** — `releaseRetiredAssetModel` + `releaseSearchContainer`; `QPointer` guards; `[scan] release` diagnostic logs |
| **155** | Shutdown release-id tracking; pass-through reason; quiet `remaining=0` |
| **156** | Live-gallery rollback `QPointer` + `commit()` before largeRescan model swap |
| **157** | CMS path reorder: temp table when >30K paths (PostgreSQL bind limit) |
| **158** | First public beta; file **1.0.5.1**; launcher renamed to **TurboMetaBot.dsa**; GPL-3.0 |
| **159** | Optional `PB.CMS_HOST` overlay; do not apply local ContentCluster port to non-loopback DSN |

Dialog and widget return the same API rev (**159**). Script should use **`TurboMetaBotBrowserDialog.productApiRevision()`** or dialog **`getPluginApiRevision()`**.

Plugin file version (`version.h`): **1.0.5.1** (PLUGIN_REV 5, BUILD 1). Release folder: **v1.0.5.1** (first public beta).

For full rev 7–69 table, see git blame on this file or prior commit; table truncated here to reduce drift — **always trust `version.h` + `getPluginApiRevision()` in C++** when they disagree with prose.

<details>
<summary>Full API rev table (7–69)</summary>

| Rev | Summary |
|-----|---------|
| 7 | Single plugin window; developer toolbar; probe signals |
| 8 | Native C++ category bind (`bindCategoryPathSubset`) |
| 9 | Native bind uses container handles correctly (Standing crash fix) |
| 10 | Native find categories + DzCallBacks to script |
| 11 | Native full category scan + figure compat filter in C++ |
| 12 | Apply path resolution; script skips re-scan when rev ≥ 12 and gallery bound |
| 13 | Focus: `Qt::Tool` + parent `DzMainWindow` |
| 14 | Gallery icon grid reflow after apply/resize |
| 15 | Auto-load categories; shrinkable tree pane |
| 16 | Text filter; deferred category load |
| 17 | First shutdown attempt (`browserClosing` on exit — superseded) |
| 18 | Exit crash fix: `unwireExternalCallbacks()`; no `browserClosing()` on app exit |
| 19 | Alphanumeric category sort; scan progress bar |
| 20–21 | Filter debounce; **DzAssetHandle** cache fix |
| 30 | Convert & Apply via Content Library + Pose Convertor |
| 38 | Gallery updates **only** on Scan Category |
| 39–42 | Scan prep / container lifecycle fixes; `scanCategoryRequested` only when `bound < 0` |
| 43 | Release UI; semver 1.0.0.2 |
| 61+ | Figure-filter scans: Tier B only |
| 67–68 | Gallery Sort by + direction on scan only |
| 69 | Collapsible log |

</details>

---

## Architecture decision: plugin-owned dialog (unchanged)

Ship the browser UI as a **C++ plugin `QDialog`**, not as a `DzDialog` script shell with an embedded plugin widget.

**Rejected:** Script embed of `TurboMetaBotGalleryWidget` in `DzDialog` / `DzScrollArea` — orphan windows, type mismatch. See **G10**.

**GUIDs:** Widget `A7B3C901-2E4F-4D8A-9B1C-0F1E2D3C4B5A` · Dialog `B8C4D012-3F5E-4E9B-0C2D-1A2B3C4D5E6F`

### Plugin UI layout (release v1.0.4.2)

```
TurboMetaBotBrowserDialog
├── QSplitter
│   ├── Left: Scan Category | Sort by | ↑↓ | progress | category tree (from Default)
│   └── Right: Instance label | Figure list | Include subcats | figure filter | Filter by name… | tile gallery
├── Log toggle (▼/▶) + console
└── Footer: status | Load | Minimize | Close  (+ Convert & Apply on tile right-click)
```

**New Instance** sits on the figure-filter row (right of radials). Dev builds add **Type Check** above the splitter.

### Legacy script bridge (`wireScriptBridge=true`) — not used by product launcher

The C++ dialog can still wire DzCallBacks to a script namespace when constructed with `wireScriptBridge=true` (dev probes / historical). **Product launcher uses `wireScriptBridge=false`** (rev 109). Do not reintroduce script scan or script UI as a fallback.

| Callback | Signal | When wired |
|----------|--------|------------|
| `TC_PB_CxxFind` | `findCategoriesRequested()` | Legacy bridge only |
| `TC_PB_CxxScan` | `scanCategoryRequested()` | Legacy bridge only — native scan is always Tier B |
| `TC_PB_Plugin*` | — | Legacy bridge only |

Probe group: `TurboMetaBotPluginGalleryProbe`.

---

## Launcher integration (`TurboMetaBot.dsa`)

Plugin-only launcher (rev **109+**). No script UI, no `DzAssetView` fallback.

```javascript
// Typical flow (see scripts/phase2/TurboMetaBot.dsa)
TurboMetaBotBrowserDialog.launchPrimaryBrowser(PB.FIGURE_LIST_JSON_PATH);
```

- **`launchPrimaryBrowser(path)`** — focus first live window, or create primary and `showBrowser()`
- **`focusPrimaryBrowserIfOpen()`** — focus only; returns whether a window was raised
- **`productApiRevision()`** — API rev without opening a window (when available)
- Additional windows: **New Instance** in the plugin (C++ only)

If the DLL is missing, the script prints install instructions and exits.

Historical **`DzDialog` + `DzAssetView`** fallback was removed in rev **109**. Phase 0 probes under `scripts/probes/` remain for dev validation only.

Do **not** embed `TurboMetaBotGalleryWidget` in script dialogs.

---

## Gallery architecture (250 cap & globals)

| Option | Status |
|--------|--------|
| **C. Native plugin dialog** | **Product path** |
| **A. Script `DzAssetView` + globals** | **Removed** from product launcher (rev 109); probes only |
| **B, D, E** | Rejected (see earlier handoff / DesignContract §8.5) |

---

## Validation baseline (sign-off for v1.0.5.1)

1. Deploy release DLL from `releases/v1.0.5.1/`; restart Daz.
2. Run `TurboMetaBot.dsa` from `turbometabot` folder.
3. Confirm **API rev 158**, file version **1.0.5.1**, window title **TurboMetaBot Metadata Browser**.
4. Re-run launcher with browser open → existing window **focused** (not destroyed); **New Instance** windows remain.
5. Category tree shows **Default** children (only **Default** expanded on open).
6. Scan with figure filter **off** and **on** — Tier B **CategoryContent** populates.
7. Sort, name filter (`&&`, `||`), log toggle, Load/convert, compact minimize, multi-instance — no crash.
8. **CTD regression:** large category (600+) sort-rescan; category-to-category rescan (e.g. Default/Poses → a large subcategory); filter `stand &&` while typing; close browser after large scan — instant close with `[scan] release` logs; clean Daz exit.
9. **Window mgmt:** 2+ compact floaters — Alt+Tab to another app hides all behind it; main-window minimize hides all; restore returns saved geometry.
10. Remove DLL → launcher prints install error only (no script UI).

Dev: `plugin_gallery_probe.dsa` + `build-plugin.bat` for Type Check.

---

## Failed approaches (DO NOT RETRY)

### CMS / scan

| # | Approach | Result |
|---|----------|--------|
| 1 | `searchForAssetsInCategory()` + stored handles | Empty paths / warning flood |
| 2–7 | (prior handoff entries) | 0 poses or minutes-long scan |

### Gallery UI / container lifecycle

| # | Approach | Result |
|---|----------|--------|
| G7 | `DzAssetView` + view index getters | **Crash** |
| G8 | `DzAssetView` speculative setters | **Crash** |
| G9 | Single-arg `findAssetsForFile(rel)` for subset bind | 0 assets |
| G10 | Embed plugin `QWidget` in script `DzDialog` | **Rejected** — second window |
| G11 | Filter rebind: raw `DzAsset*` in `DzAssetList` | **ACCESS_VIOLATION** — use **`DzAssetHandle`** |
| G12 | `emit browserClosing()` on `dzApp::closing()` | Exit instability |
| G13 | Auto-rescan / re-filter gallery on checkbox toggle | User rejected; removed rev 38 |
| G14 | `clearSearchContainerAssets()` — per-asset remove during prep | **ACCESS_VIOLATION** on 2nd scan (rev 39) |
| G15 | `deleteLater()` on `DzSearchContainer` + `processEvents()` in prep | **ACCESS_VIOLATION** in `notifyInternal2` (rev 40–41) |
| G16 | Orphan container via `setParent(nullptr)` during active scan / as release strategy | **ACCESS_VIOLATION** / wrong memory model — use refcount release (rev 42, 152–153) |
| G17 | `emit scanCategoryRequested()` when native scan returns **0** | Emit only on **`bound < 0`** (rev 42) |
| G18 | `clearRebuildableAssets()` on **live bound** `DzSearchContainer` during rebind/rescan/filter | **ACCESS_VIOLATION / CTD** on 600+ tiles — use **container swap** (`bindOwnedContainer(..., clearPrev=false)`) (rev 102–105) |
| G19 | Deferred container cleanup (idle-timer batch `removeAsset`, registry deferred release) | UI freeze on close; murky diagnostics — **rejected** (rev 150–151) |
| G20 | Raw `ownedSearchContainer` not nulled before model drops last ref | **Use-after-free CTD** on second large rescan — null before unref; use `QPointer` (rev 153–154) |
| G21 | `deleteIfNotReferenced()` without first clearing model `DzTSharedPointer` refs | Container **retained** — release models before containers (rev 154) |

### Shutdown

| # | Approach | Result |
|---|----------|--------|
| S1 | Rely on script `browserClosing()` at exit | `TypeError` on null namespace |
| S2 | Only clear gallery; leave DzCallBacks wired | `QObject::disconnect` at teardown |

**Correct shutdown (rev 18+, updated rev 108):** `TcpBrowserInstanceRegistry::prepareAllForApplicationShutdown()` on `dzApp::closing()` and main-window `destroyed` → each dialog `shutdownBrowserWindow()` → `unwireExternalCallbacks()`, `clearGalleryForShutdown()`, drop compact on-top flags, `deleteLater()`. Per-dialog `DzApp::deleteAtShutdown(this)` retained as belt-and-suspenders.

---

## Native `this` warning policy (ACCEPTED — probes only)

Native C++ scan is quiet. Script probes that walk containers may log native `this` warnings — accepted in **probe** code only. The product path does not use script scan. Log lines `Loaded morph deltas:` during scan are **Daz figure evaluation**, not plugin indexing.

---

## Key source files

| Path | Purpose |
|------|---------|
| `plugin/TurboMetaBotGallery/tcposebrowserdialog.cpp/h` | Shell, tree, scan, filters, apply, shutdown |
| `plugin/TurboMetaBotGallery/tcposegallerywidget.cpp/h` | Tile grid, scan/bind, container lifecycle |
| `plugin/TurboMetaBotGallery/tcpbrowserinstanceregistry.cpp/h` | Multi-instance registry, focus primary, app shutdown |
| `plugin/TurboMetaBotGallery/tcpconstants.h` | **`Default`** category root helpers |
| `plugin/TurboMetaBotGallery/tcpcmsdatabasequery.cpp` | Tier B SQL (pose-biased when figure filter on) |
| `plugin/TurboMetaBotGallery/version.h` | Semver **1.0.5.1** |
| `plugin/TurboMetaBotGallery/CMakeLists.txt` | Target `turbometabot_metadata` |
| `scripts/phase2/TurboMetaBot.dsa` | Launcher (was `pose_browser.dsa`) |
| `scripts/build-plugin-release.bat` | Release build + stage `releases/v1.0.5.1/` |
| `releases/v1.0.5.1/` | Staged DLL + README + launcher scripts (first public beta) |

---

## Safe rules for new features

1. Never persist `DzAssetHandle` in global script state.
2. Never call `getCurrentIndex()` on `DzAssetView` from script.
3. Never `AssetMgr.setMaxItemsPerPage(0)`.
4. Never append raw `DzAsset*` to `DzAssetList` — use **`DzAssetHandle`**.
5. Never emit `browserClosing()` during application exit.
6. Never auto-rescan on checkbox toggle — **Scan Category only**.
7. Never `deleteLater()` / `delete` / `setParent(nullptr)`-orphan `DzSearchContainer` as release — use **`setContainer(null)` + `deleteIfNotReferenced()`** (rev 154).
8. Never emit `scanCategoryRequested()` on successful empty native scan.
9. Never embed plugin gallery widget in script dialogs.
10. Never `clearRebuildableAssets()` on a **live bound** gallery container — **container swap** instead (rev 102+).
11. Never defer container cleanup to idle timers or batch `removeAsset()` loops — synchronous release with `[scan] release` logs (rev 150–151 rejected).
12. Never leave `ownedSearchContainer` raw pointer set after model may have dropped the last ref — null before unref; guard with `QPointer` (rev 154).
13. Release **models before containers** on shutdown — models hold counted refs (rev 154).
14. Release builds: log + status footer visible.

---

## Release history

| Version | API rev | Notes |
|---------|---------|--------|
| **v1.0.5.1** | **158** | **Current — first public beta** (GPL-3.0); launcher `TurboMetaBot.dsa` |
| v1.0.4.11 | 157 | Pre-public archive — refcount release; CMS temp-table resort |
| **v1.0.4.10** | **127** | Multi-instance window mgmt; Content Library browse; narrow gallery |
| **v1.0.4.9** | **115** | Exit crash fix; compact background (initial) |
| **v1.0.4.2** | **109** | Plugin-only launcher; exit shutdown; instance labels |
| v1.0.4.1 | 108 | Application exit orphan-window fix |
| v1.0.4.0 | 105–107 | Multi-instance, container-swap CTD fixes, compact logo |
| v1.0.3.0 | 81–84 | Load footer, Convert on right-click, figure list JSON path fixes |
| v1.0.2.0 | 72–79 | Metadata Browser rebrand, Tier B `CategoryContent`, apply/focus fixes |
| v1.0.1.0 | 70 | Phase 2 hygiene; legacy DLL name; archived under `releases/v1.0.1.0/` |
| v1.0.0.2 | 43 | First product release |

---

## Related docs

| Doc | Use |
|-----|-----|
| `docs/SOW.md` | Scope, product definition, success criteria, non-goals |
| `docs/DesignContract.md` | Product law: **§0 / §0.1 / §8.5**; §§1–7 = QtScript probe/historical only |
| `docs/DAZ_SCRIPT_API_ERRATA.md` | SDK observations; **§13** native plugin patterns (read before scan/shutdown changes) |
| `docs/Architecture.md` | Conceptual modules (§1–4); **§9 as-built map** — ignore §§5–7 |
| `docs/MasterPrompt.md` | Short agent constraints (points here) |
| `docs/DAZ_SCRIPT_WIDGETS.md` | Script widget catalog — **probes/historical only** |
| `docs/CMS_DATABASE_SCHEMA.md` | Live PostgreSQL schema for Tier B SQL changes |
| `plugin/README.md` | Build commands, QtScript API, GUIDs |
| `releases/v1.0.5.1/README.md` | End-user install (first public beta) |

### Suggested next work (optional — no blocker)

| Item | Notes |
|------|--------|
| Quiet CMS connection release | Investigate `QSqlDatabasePrivate::removeDatabase … still in use` if log noise matters |
| Probe dialog lifecycle | If empty leftover dialogs from probe scripts annoy during testing — ensure probes use `launchPrimaryBrowser` / proper shutdown |
| `releasedAssetModelIds` hygiene | Clear set on shutdown or use generation tokens if long multi-rescan sessions grow |
| Dockable `DzPane` | Product shell — future |
| SQL-driven category tree | Optional; AssetMgr tree is canonical today |
| Favorites / disk discovery | Out of SOW |

---

## Phase 1 note (historical)

`scripts/phase1/cms_backend.dsa` — console CMS validation under **`Default/Poses`**; not the product path. Product category tree root is **`Default`** (all descendants).
