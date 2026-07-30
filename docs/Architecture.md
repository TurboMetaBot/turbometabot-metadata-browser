TurboMetaBot Metadata Browser — Architecture
========================================

> **As-built truth:** §9 describes the **shipped product** (**v1.0.5.1 / API rev 158**). §§1–4 are conceptual roles (still useful vocabulary). **§§5–7 are superseded pre-ship script-modular plans — ignore for product work.**

1) High-level module map
------------------------

### A. `AppController` (or `Main`)

**Responsibility:** Orchestrates the run: initialize, build UI, route user actions, call scan engine, render results, export report.

**Owns:**

-   lifecycle (`init → show UI → run scan → render → export`)

-   current "session config" (root category, selected category, cap, filter text, samples)

-   the active `ScanJob` state (progress, cancel, totals)

**Hard rule:** `AppController` is the *only* place that calls UI methods.

* * * * *

### B. `UiView`

**Responsibility:** Creates and manages widgets, and exposes safe getters/setters that do not assume Qt parity.

**Provides:**

-   `getSelectedCategoryPath()`

-   `getRootPath()`

-   `getCap()`

-   `getFilterText()` (label filter, not path)

-   `setStatus(text)`

-   `setReportText(text)`

-   `setProgress(current, total)` (optional / if safe)

-   `onRunClicked(handler)`

-   `onCancelClicked(handler)`

-   `onExportClicked(handler)`

**Hard rules:**

-   No `setLayout` assumptions. Layout happens via DAZ-supported container/layout patterns only.

-   No exotic widgets. If a widget class is missing, `UiView` substitutes a simpler primitive. See `docs/DAZ_SCRIPT_WIDGETS.md` for the full catalog and tier guidance.

* * * * *

### C. `ContentBackend` (conceptual — was `CmsCategoryService`)

**Responsibility:** Local metadata navigation + enumeration for categories and assets. Implementation may use SDK/AssetMgr APIs, direct local CMS database access, or a hybrid — see `docs/DesignContract.md` §0.1.

-   enumerate categories under a root

-   resolve assets for a category (handles, rows, or cached records)

-   produce iterable asset metadata for scan/filter

**Key methods (SDK — used in probes; product scan is Tier B SQL):**

-   `listCategories(rootPath) -> [categoryPath]`

-   `getContainer(categoryPath) -> containerHandle`

-   `getAssetCount(containerHandle) -> int`

-   `getAssetAt(containerHandle, index) -> assetHandle`

**Hard rules:**

-   Direct method calls only when using SDK (no wrappers that detach methods).

-   **No filesystem directory walking** for discovery.

-   Treat asset handles / DB rows as metadata sources; persist data-only records after scan.

* * * * *

### D. `AssetClassifier`

**Responsibility:** Defines what we count and what we sample, using **metadata from the active backend** (SDK handles or DB rows — not filesystem walks).

**Key methods:**

-   `isDuf(assetHandle) -> bool` (based on whatever safe extension/uri/label is available)

-   `matchesLabelFilter(assetHandle, filterText) -> bool`

    -   Filter applies to display label or formal asset label, not file path substrings.

-   `getDisplayRef(assetHandle) -> string`

    -   Something stable for report lines (often relative reference string from CMS if available; otherwise label).

**Hard rules:**

-   No "pose-like" heuristics based on path (e.g., not "/Poses/").

-   No name exclusions ("!!Zero", "Reset", etc.) unless user asks.

-   In all backends: "pose-like" should be **equivalent to** "DUF in category" unless there is a *proven* metadata field indicating pose type.

* * * * *

### E. `ScanEngine`

**Responsibility:** Performs the scan for a category using:

-   `CmsCategoryService` for enumeration

-   `AssetClassifier` for filtering/classification

-   `Logger` for throttled logging

**Input:** `ScanConfig`\
**Output:** `ScanResult`

**Hard rules:**

-   Always enforce a cap.

-   Never log per-asset unless explicitly enabled debug mode (and even then throttle).

-   Must support cancellation.

* * * * *

### F. `ReportBuilder`

**Responsibility:** Converts `ScanResult` into the exact report text.

**Key method:**

-   `buildReport(scanConfig, scanResult) -> string`

**Hard rule:** deterministic ordering (the scan order, consistent sampling).

* * * * *

### G. `ExportService`

**Responsibility:** Save report text to file (or copy to clipboard) in a DAZ-safe way.

**Hard rules:**

-   No assumptions about filesystem dialogs beyond what DAZ reliably supports.

-   If a save dialog is risky, default to "Export to known folder" + timestamped filename (configurable).

* * * * *

### H. `Logger`

**Responsibility:** Centralized `info/warn/debug` with throttling.

**Key features:**

-   `logEveryN` counters

-   `debugEnabled`

-   collects warnings/errors for final report section

**Hard rule:** prevents console spam.

* * * * *

2) Core data structures (plain objects)
---------------------------------------

### `ScanConfig`

-   `mode`: `"CMS_ONLY"`

-   `rootCategoryPath`: e.g., `"Default/Poses"`

-   `categoryPath`: e.g., `"Default/Poses/By Function/Standing"`

-   `cap`: e.g., `5000`

-   `labelFilter`: string (optional)

-   `sampleAnyLimit`: e.g., `50`

-   `samplePoseLikeLimit`: e.g., `200` (may mirror any)

-   `includeNonDuf`: boolean (usually false unless you need it)

-   `debug`: boolean

### `ScanResult`

-   `categoryPath`

-   `assetsReportedTotal` (from CMS container count)

-   `assetsScanned` (how many iterated, <= cap)

-   `assetsMatched` (if labelFilter is active)

-   `anyDufCount`

-   `poseLikeCount` (metadata-backed: equals `anyDufCount` unless proven otherwise)

-   `sampleAnyRefs[]`

-   `samplePoseLikeRefs[]`

-   `warnings[]`

-   `errors[]`

* * * * *

3) Control flow (end-to-end)
----------------------------

### Startup

1.  `AppController.init()`

2.  `UiView.build()`

3.  `CmsCategoryService.listCategories(root)` to populate dropdown/list

4.  UI shows idle state

### User hits "Run"

1.  `AppController.onRun()` gathers `ScanConfig` from `UiView`

2.  `AppController` creates `ScanEngine` job and resets UI status

3.  `ScanEngine.runCategoryScan(config)`:

    -   container = `CmsCategoryService.getContainer(config.categoryPath)`

    -   total = `CmsCategoryService.getAssetCount(container)`

    -   for `i in 0..min(total, cap)-1`:

        -   if cancelled: stop

        -   asset = `CmsCategoryService.getAssetAt(container, i)`

        -   if `labelFilter` present and `!matchesLabelFilter(asset)`: continue (counts as scanned but not matched, depending how you define)

        -   classify:

            -   if `isDuf(asset)` increment `anyDufCount`

            -   "poseLikeCount" increment under category-membership rule (same as above)

        -   sample collectors add first N refs

        -   logger throttled progress messages (every 250 or 500)

4.  Return `ScanResult`

5.  `ReportBuilder.buildReport(config, result)`

6.  `UiView.setReportText(report)`

7.  UI enables "Export"

### Export

-   `ExportService.saveText(report)` with safe filename:\
    `Pose Browser - CMS Category Scan Report - YYYYMMDD-HHMMSS.txt`

* * * * *

4) Where the contract is enforced
---------------------------------

### Contract enforcement points

**No method detachment**

-   Enforced by design: only `CmsCategoryService` touches CMS objects; its code uses direct calls only.

**Category-only inclusion**

-   Enforced by `ScanEngine`: it only iterates assets returned by container handle.

**No path filtering**

-   Enforced by `AssetClassifier`: it never checks file path for "Poses".

**Include "!!Zero/Reset/Expression"**

-   Enforced by absence: no name exclusions exist anywhere in classifier unless explicit option is added.

**No pragma**

-   Enforced by code review rule: no "pragma" usage in any file; no reliance on warning message suggestions.

**UI safety**

-   Enforced by `UiView`: it uses only verified widget classes and simple layouts.

**Spam avoidance**

-   Enforced by `Logger`: scan loop cannot print per asset.

* * * * *

5)–7) Superseded (pre-plugin script modular design)
---------------------------------------------------

Sections 5–7 described a multi-file QtScript layout (`main.dsa`, `ui_view.dsa`, report export, combo-based category UI). **That design was not shipped.** The product is **`TurboMetaBotBrowserDialog`** in C++. See §9.

The old monolithic script browser (~4700 lines) was **removed** in rev **109**. `scripts/phase2/TurboMetaBot.dsa` is now a plugin-only launcher (~95 lines).

* * * * *

9) Phase 2 as-built (Jul 2026 — v1.0.5.1 / API rev 158)
------------------------------------------

Phase 2 ships as **native plugin browser** + **thin QtScript launcher** (`scripts/phase2/TurboMetaBot.dsa`, ~80 lines).

**Product UI:** **`TurboMetaBotBrowserDialog`** (API rev **158**, file **v1.0.5.1**). Launcher calls **`TurboMetaBotBrowserDialog.launchPrimaryBrowser()`**. No script UI fallback (removed rev 109).

| Conceptual module | As-built location |
|-------------------|-------------------|
| AppController (launcher) | `PB.start` → `launchPrimaryBrowser()` / `focusPrimaryBrowserIfOpen()` |
| UiView (product) | **`TurboMetaBotBrowserDialog`** — tree, sort, scan, filters, progress, collapsible log, Load/close |
| Category tree | C++: `AssetMgr.getCategoryData()` under **`Default`** → `QTreeView` |
| ScanEngine | `TcpCategoryScanRequest` → `bindCategoryPathScan()`. **All scans:** Tier B SQL (`CategoryContent`) → `findAssetsForFile`. Manual **Scan Category** only |
| Compat filter | CMS compatibility base IDs — scene selection or figure list JSON (in SQL when filter on) |
| Gallery | **`TurboMetaBotGalleryWidget`** — IconMode + `DzAssetItemModel`; handle/label cache; debounced label filter rebind; **container swap** on rebind; **refcount release** on teardown (`releaseRetiredAssetModel` / `releaseSearchContainer`, rev 154); CMS path reorder uses temp table when >30K paths (rev 157) |
| Multi-instance | `TcpBrowserInstanceRegistry` — primary focus, spawn, app shutdown, foreground/minimize orchestration |
| Tier B SQL | `tcpcmsdatabasequery.cpp` — paths, sort `ORDER BY`, schema probe |
| Thumbnails | CMS via `DzAssetItemModel` (plugin) |
| Shutdown | Registry + per-dialog `shutdownBrowserWindow()`; no `browserClosing()` on app exit |
| Logger | Plugin log + status; `PB.log` in launcher |

### Scan policy (locked)

- Gallery changes **only** on **Scan Category** (rev 38+).
- Sort combo + ↑↓ affect the **next** scan, not the current gallery (rev 68+).
- `scanCategoryRequested` — legacy only when `wireScriptBridge=true` (probes); product launcher uses `wireScriptBridge=false`.

### Not used (product path)

- Filesystem directory walk
- `searchForAssetsInCategory` / plugin `searchForAssets` scan stack (removed rev 70)
- Storing `DzAsset*` in script state or `DzAssetList`
- Script embed of plugin `QWidget` in `DzDialog`

### Validation baseline

**Plugin:** categories load once; large category scan via Tier B; label filter; sort on scan; multi-instance; compact minimize; clean Daz exit; re-run launcher focuses primary; all compact floaters background with OS focus loss.

**Probes:** `scripts/probes/` — dev validation only; may use legacy script patterns.

### Direction (post v1.0.4.2)
- Dockable pane, favorites, full Smart Content parity — out of scope (see `docs/SOW.md`)

**Primary handoff:** `docs/HANDOFF.md`