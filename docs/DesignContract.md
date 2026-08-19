# Design Contract — TurboMetaBot Metadata Browser

**Product law for agents:** **§0**, **§0.1**, and **§8.5** (plus the product checklist at the end).  
**Everything else in this file** is either native-plugin implementation notes (§8) or **QtScript probe / historical** rules (§§1–7) — do **not** treat §§1–7 as requirements for the shipped C++ browser.

**Formerly titled** “DAZ-Script-Safe Design Contract” — that name reflected a QtScript-first product plan that was **superseded** (rev **109+**). The product UI is native **`TurboMetaBotBrowserDialog`**; `TurboMetaBot.dsa` is a thin launcher only.

**Related:** `docs/HANDOFF.md` · `docs/DAZ_SCRIPT_API_ERRATA.md` §13 (plugin) · `docs/DAZ_SCRIPT_WIDGETS.md` (probes only)

---

## 0) Non-negotiable goals

1. **Correctness beats cleverness.** Prefer explicit, boring code.

2. **Fastest and most reliable wins.** Choose the data backend that browses and filters large libraries without freezing Daz Studio. Performance and stability are the primary constraints — not ideological purity about *how* metadata is accessed.

3. **Category drives inclusion.** An asset is included because CMS category membership says so — never because a file path contains `"poses"` or similar heuristics.

4. **Do not exclude pose types by name** ("!!Zero", "Expression", "Reset") unless the user explicitly requests it.

### 0.1 Data backend policy (Jul 2026)

**Why this exists:** Early project iterations used a strict **CMS-only** rule because assistants kept defaulting to **filesystem directory scanning** — walking the content library on disk. That approach is unusably slow (hours-long lockups) and semantically wrong (folder layout ≠ Smart Content categories). The CMS-only rule was a guardrail against file-based discovery, not a permanent ban on all non-SDK data paths.

**Still forbidden (filesystem discovery):**

- Directory walking, `searchFiles()`, or any scan that enumerates the library by folder structure on disk
- Inferring categories or membership from filesystem paths
- Path-substring heuristics for inclusion (e.g., "must contain `/Poses/`")
- Blocking the UI thread on unbounded disk I/O during browse/scan

**Allowed backends (pick the fastest reliable option for the implementation tier):**

| Tier | Backend | Notes |
|------|---------|--------|
| **A. SDK / AssetMgr** | `getCategoryData`, container walk, `getAsset(i)`, `DzSearchContainer`, `DzAssetView` | Category tree + AssetMgr bind in plugin; **probes** may use script container walk. Not the product scan path (Tier B since rev 74). |
| **B. Local CMS database** | Direct PostgreSQL via `LIBPQ` (`dbname=Content user=dzcms`) | Valid for native plugin. Confirmed tables include `content`, `product`, `category_content`, `compatibility_base_content`. **Live schema:** run `scripts/probes/cms_db_schema_probe.dsa` and maintain `docs/CMS_DATABASE_SCHEMA.md` — do not assume column names from SDK strings alone. Remote CMS: use Daz's DSN when host is not loopback; optional `PB.CMS_*` in `TurboMetaBot.dsa` (API rev 159). Category IDs still come from AssetMgr — Daz must be using the same CMS. |
| **C. Hybrid** | DB or SDK for query/cache; SDK for apply (`ContentMgr.openFile`) and scene events | Likely long-term architecture for metadata-heavy plugins. |

**Local CMS by default:** Backends must work against the CMS Daz is already using. No cloud sync, login, or online metadata refresh required. A **remote PostgreSQL** that Daz itself uses is in scope (DSN or `PB.CMS_HOST`); a second unrelated database is not.

**Display vs discovery:** Reading a **sidecar thumbnail** next to a known CMS `relPath` for gallery display is fine. Using disk walks to **discover** which assets exist is not.

**Product implementation (Jul 2026 — v1.0.5.1 / API rev 158):** Native plugin **`TurboMetaBotBrowserDialog`** (TurboMetaBot Metadata Browser). QtScript launcher **`TurboMetaBot.dsa`** is plugin-only (~80 lines).

| Tier | Role in Metadata Browser |
|------|----------------------|
| **A. SDK / AssetMgr** | Category tree (`getCategoryData`); `findAssetsForFile` bind after Tier B path query; apply via `ContentMgr` |
| **B. Local CMS DB** | **All category scans**, gallery **sort ORDER BY**, path reorder — `tcpcmsdatabasequery.cpp` (`CategoryContent` scope) |
| **C. Hybrid** | Tier B for query/sort + Tier A for tiles and apply (**current product path**) |

Script `.dsa` launcher does **not** scan or build UI. Phase 0/1 probes may use Tier A patterns only.

---

## 8.5 Gallery UI (design mandates — Jul 2026)

**Non-negotiable product requirements:**

1. **Tiled view only.** The browser must show a **scrollable grid of CMS thumbnail tiles with labels** (Smart Content–style). A vertical list (`DzListView`, `QListView` list mode, text rows) is **unacceptable** as the primary or user-facing gallery.
2. **Minimum visible capacity: 1000 tiles per scrollable view.** CMS default `MaxItemsPerPage` (~250) is a **design failure** for this product. The gallery must scroll through **at least 1000** filtered assets in one continuous tiled view (target: full filtered set).
3. **Prefer no global `AssetMgr` mutation.** Do not persist `ShowLargeIcons` / `MaxItemsPerPage` to the user's Daz registry. **Probe 0h (Jul 2026):** no QtScript path satisfies (1)–(3) without globals — **`DzAssetItemModel` / `QListView` are plugin-only**. A **native SDK gallery plugin** is required for the target architecture.

**Target implementation (shipped, v1.0.5.1 / API rev 158):**

- **Plugin-owned dialog:** `TurboMetaBotBrowserDialog` — category tree, manual scan, figure filter (Tier B SQL), gallery sort, tile-label filter, collapsible log, Load / Convert & Apply / Close, multi-instance.
- **Tile widget:** `TurboMetaBotGalleryWidget` — `QListView` IconMode + `DzAssetItemModel`; `TcpCategoryScanRequest` + `bindCategoryPathScan()`; container swap on rebind (rev 102+); refcount-correct synchronous release on teardown (rev 154 — see `docs/DAZ_SCRIPT_API_ERRATA.md` §13.7); CMS path reorder via temp table when >30K paths (rev 157).
- **Launcher role:** `TurboMetaBot.dsa` calls **`TurboMetaBotBrowserDialog.launchPrimaryBrowser()`** — no script UI, no DzCallBack bridge (`wireScriptBridge=false`).
- Build/validate: `plugin/README.md`, `scripts/build-plugin-release.bat`, `scripts/probes/plugin_gallery_probe.dsa` (dev build).

**Removed (rev 109):** script `DzDialog` + `DzAssetView` fallback when DLL missing. Launcher now prints install instructions and exits.

**Forbidden as primary gallery:**

- `DzListView` / `DzListViewItem` list rows
- CMS-default ~250 tile cap without mitigation
- Script-side “250 tiles per page” paging as the main browse experience
- Manual `QScrollArea` / cell-pool grids (failed in DS6 script probes)
- **Script embed of native plugin `QWidget` in `DzDialog` / `DzScrollArea`** (opens orphan top-level window; type mismatch — see `docs/HANDOFF.md`)

---

## Product checklist (shipped plugin)

Before accepting a **product** change:

- Category controls inclusion; no path heuristics (§0)
- No filesystem directory scanning for discovery (§0.1)
- Product scan is native C++ **Tier B** only — no script scan path
- Gallery stays tiled CMS thumbnails; ≥1000 scrollable tiles; no global `AssetMgr` mutation for capacity (§8.5)
- No `searchForAssetsInCategory` for product enumeration
- Native plugin caches `DzAssetHandle` for filter rebind — see errata §13
- Container lifecycle: **swap** on live rebind; **refcount release** on teardown (`setContainer(null)` + `deleteIfNotReferenced()`) — errata §13.7
- CMS path reorder: no unbounded `IN (?)` lists — temp table when >30K paths (rev 157) — errata §13.8
- No `browserClosing()` signal on application exit — registry shutdown in C++
- No raw `DzAsset*` appended to `DzAssetList` — use `DzAssetHandle` + `insertAsset()`
- Logging is throttled (no per-asset spam on large scans)

---

## 8) Native plugin implementation notes (DS6, validated Jul 2026)

These rules reflect **observed** behavior in the **native plugin**. Script probe patterns below are historical — see `docs/DAZ_SCRIPT_API_ERRATA.md` §11–13 and `docs/DAZ_SCRIPT_WIDGETS.md`.

### 8.1 Category discovery vs scan use different CMS surfaces

- **Categories (product):** `getCategoryData()` + path resolution — auto-load in plugin.
- **Scan (product):** Tier B SQL → relative paths → `findAssetsForFile` bind. **Do not** use SDK container walk or `searchForAssetsInCategory()` for product scan (rev 74+).
- **Historical (probes):** container walk + `getAsset(i)` for enumeration; store path **strings** in script state, not long-lived container handles in script globals.

### 8.2 `DzAssetHandle` during bind / filter rebind

Contract ideal says minimize handle storage; DS6 reality for filter rebind and path reads: the native plugin caches **`DzAssetHandle`**. See errata §13.2.

**Historical probe note:** chained or property-only path reads returned **zero** assets in testing; warnings (~2 per `.duf`) were accepted in probes.

### 8.3 Pose / asset state after scan (product)

Persist only data needed for rebind/filter (`label`, `relPath`, handles as required by the model). Never store handles in script globals like `App.__PoseBrowserState` (legacy — not used by product launcher).

### 8.4 Thumbnails

**Tiled gallery (mandatory):** CMS-native labeled thumbnails via **`DzAssetItemModel`** in the native plugin (`QListView` IconMode). Thumbnails and labels must match Smart Content tile presentation (not a single-column list). See **§8.5** above.

**Historical (probes only):** `DzAssetView` + `DzSearchContainer` or `DzListView` + sidecar pixmaps — not acceptable as product UX.

**Paged-grid last resort:** `findAssetsForFile(rel)[0]` per visible cell; prefer `thumbnailPixmap` before `thumbnailSmallPixmap`. Manual 6×3 paging is **not** a substitute for scrollable tiled browsing at scale.

### 8.6 UI signals (probes only)

- DzCallBack via `App.getCallBackMgr()` for modeless **probe** dialogs — not used by the product launcher.

---

# QtScript probe / historical rules (§§1–7)

> **Audience:** `scripts/probes/*.dsa` and archived script experiments only.  
> **Not product law.** The shipped Metadata Browser is C++; do not reshape the plugin to satisfy these script-binding constraints.  
> Full widget catalog: `docs/DAZ_SCRIPT_WIDGETS.md`. Binding hazards: `docs/DAZ_SCRIPT_API_ERRATA.md`.

---

## 1) API interaction rules (QtScript)

### 1.1 Never "detach" native methods

**Rule:** Never store a method reference and call it later.

Safe: `obj.getNumAssets()` / `obj.getAsset(i)`

Unsafe: `var fn = obj.getNumAssets; fn();` or `var fn = obj["getNumAssets"]; fn();`

**Reason:** Native bindings require the original object as the `this` receiver.

### 1.2 Never use `call()` / `apply()` on DAZ native methods

Do not use `Function.call` / `apply` / `bind` with anything that might be a native method. Prefer `obj.method(a,b)`.

### 1.3 Don't wrap native calls in "generic invokers"

Avoid helpers that accept `(obj, methodName, args)` and invoke dynamically. Prefer direct calls at the usage site; if you must abstract, abstract *data*, not *method calls*.

### 1.4 Treat "handles" as a separate type system

CMS frequently returns handle objects (e.g., `DzAssetHandle`, `DzSearchContainerHandle`).

- Never assume a handle is a file.
- Never assume a handle can resolve to a local file path.
- Never assume `uri` exists or is usable.
- Treat handle data as **metadata only** unless you explicitly resolve it via supported API methods.

---

## 2) Content selection rules (historical / still aligned with §0)

### 2.1 Category = inclusion source of truth

A pose/asset is included if and only if it is returned by the CMS query for the selected category. No path filtering. No heuristics. (Same intent as §0.3 — product enforces via Tier B.)

### 2.2 Filtering is *only* on:

- Category membership (CMS)
- Optional user text filter on the **display label** (not file path)
- Optional user filter on file extension (`.duf`) if needed

### 2.3 "Pose-like" classification is opt-in and must be conservative

Safe definition: **DUF assets in the category** are "pose-like" unless you can prove otherwise without reading file contents. Do not rely on reading DUF contents or guessing by filesystem path.

---

## 3) UI construction rules (DAZ script UI / Qt-ish bindings)

**Probes only** — product UI is C++/Qt widgets in the plugin.

### 3.1 Assume Qt parity is false

If something "looks like Qt", that means nothing for script bindings. Examples that regularly fail: `setLayout`, `setWindowTitle`, widgets missing from DAZ script (`DzSpinBox`, etc.).

Only use UI classes verified in *your build* via `typeof` checks and minimal tests.

### 3.2 Preferred UI primitives

Use the safest set (Tier 1 in `docs/DAZ_SCRIPT_WIDGETS.md`):

- `DzDialog`, `DzBasicDialog`, `DzGroupBox`, `DzLabel`, `DzLineEdit`
- `DzPushButton`, `DzCheckBox`, `DzComboBox`
- `DzVBoxLayout`, `DzHBoxLayout`, `DzGridLayout`
- `DzCallBack` (required for modeless dialog signals in DS6)

Avoid unproven convenience widgets (Tier 3): spinboxes, `DzTreeView`, finicky view models, layout constructors with exact argument patterns.

### 3.3 Layout ownership rule

Layouts must be attached the way DAZ expects, not the way Qt expects. If `setLayout` is missing, that class doesn't support it in DAZ script — don't fight it.

---

## 4) Logging & reporting rules

### 4.1 Logging must be throttled

Never log per-asset by default when scanning thousands of assets. Prefer summary totals, sample first N, or every Kth asset when debugging.

### 4.2 Reports must be deterministic

Given the same category selection, scan cap, and filter text, report output should be deterministic (ordering, sampling).

---

## 5) Performance rules (CMS / script scans)

### 5.1 Always scan with a cap (script probes)

Never iterate tens of thousands of items in one UI-thread loop without chunking. Cap scanning or chunk with timer/yield. (**Product** uses Tier B SQL + native bind with progress — different mechanism, same goal: don't freeze Daz.)

### 5.2 No filesystem discovery — display paths are OK

Do not walk directories, stat arbitrary paths, or use disk existence to decide **inclusion**. Allowed: resolve `relPath` from CMS/database; load sidecar thumbnails for a known `relPath`; apply via `ContentMgr.openFile(relPath)`.

---

## 6) Error handling rules

### 6.1 Fail gracefully per subsystem

If a category scan fails: report the category + error; continue other categories if multi-category; never crash the whole tool unless unavoidable.

### 6.2 Defensive existence checks (script)

Before using any script class or method: check it exists; degrade cleanly if it doesn't.

---

## 7) "No undocumented features" rule (script)

- **No `pragma`**
- No reliance on internal engine switches
- No assumptions about "it should work like Qt"

If the engine prints a suggestion (like the AcceptThisObject pragma), treat it as **informational**, not actionable.

---

## Probe / historical checklist (QtScript only)

Before accepting a **probe script** as "safe":

- No `.call()` / `.apply()` anywhere
- No storing native method refs (`var fn = obj.method`)
- No dynamic invoker wrappers for native calls
- Category controls inclusion; no path heuristics
- No filesystem directory scanning for discovery (see §0.1)
- Logging is throttled (no per-asset spam)
- UI uses verified classes only (no `DzSpinBox` assumptions)
- Scan loop is capped or chunked
- Errors are caught and reported without killing the whole run
