DAZ Studio Script API --- Documentation Errata
============================================

*(CMS, AssetMgr, UI, native plugin — script patterns are probe/historical reference)*

**Project context:** **TurboMetaBot Metadata Browser** — product UI is native **`TurboMetaBotBrowserDialog`**. Launcher is plugin-only (rev **109+**). This errata covers SDK observations for the plugin and legacy QtScript patterns in **probes**. Plugin-specific patterns: **§13**; Tier B SQL: **§14** + `docs/CMS_DATABASE_SCHEMA.md`.

**Scope:**\
Observed, reproducible behaviors **not** reliably documented in official DAZ Script / SDK materials — corrective layer, not a replacement.

* * * * *

1\. CMS / AssetMgr Behavior Errata
----------------------------------

### 1.1 CMS Categories Are Authoritative --- Not File Paths

**Documentation implies:**

-   Categories are a convenience layer over content folders.

**Actual behavior:**

-   CMS categories are **first-class containers**.

-   Assets returned by `searchForAssetsInCategory()` **must be treated as authoritative**, regardless of their file path.

-   Assets in a pose category **may live in arbitrary directories** that do *not* contain `/Poses/`.

**Erratum:**

> Any logic that filters by filesystem path instead of CMS category membership is invalid.

* * * * *

### 1.2 `DzSearchContainerHandle` Is Not a `DzContentFolder`

**Documentation implies:**

-   CMS containers behave similarly to folder objects.

**Actual behavior:**

-   `DzSearchContainerHandle` exposes asset enumeration APIs but **does not behave like a directory**.

-   It does **not** guarantee dereference into a concrete container object.

-   Attempting to "unwrap" the handle often fails or returns undefined behavior.

**Erratum:**

> Treat `DzSearchContainerHandle` as an opaque enumeration surface only.

* * * * *

### 1.3 Asset Handles Are Metadata Proxies, Not Assets

**Documentation implies:**

-   `DzAssetHandle` can be treated interchangeably with asset objects.

**Actual behavior:**

-   Many expected methods are missing or stubbed.

-   `container.getSupportFile(assetHandle)` may return an empty string even for valid assets.

-   `getAsLocalFile()` may return empty even when the asset exists on disk.

**Erratum:**

> `DzAssetHandle` should be treated as **CMS metadata only**, not a file-backed object.

* * * * *

### 1.4 CMS Asset Counts Are Upper Bounds, Not Guarantees

**Documentation implies:**

-   `getNumAssets()` reflects reliably iterable assets.

**Actual behavior:**

-   Reported counts can be very large (e.g., 44k+).

-   Iteration must be capped manually.

-   Enumeration performance degrades rapidly without explicit caps.

**Erratum:**

> Any CMS enumeration must enforce a hard iteration cap.

* * * * *

2\. Asset Classification Errata
-------------------------------

### 2.1 There Is No Reliable "Pose Type" Flag in CMS

**Documentation implies:**

-   Pose assets can be distinguished from other DUFs via metadata.

**Actual behavior:**

-   No stable CMS-exposed flag reliably identifies a "pose".

-   Category membership is the only reliable signal.

-   Name-based heuristics (`!!Zero`, `Reset`, `Expression`) are **not authoritative**.

**Erratum:**

> When using SDK enumeration: **"pose-like" == "DUF asset returned by pose category"**. Same rule applies to DB-backed category queries.

* * * * *

### 2.2 Filtering by Filename or Path Is Semantically Incorrect

**Documentation implies:**

-   File path inspection is acceptable for classification.

**Actual behavior:**

-   CMS categories explicitly override filesystem organization.

-   Valid pose assets appear in:

    -   Clothing folders

    -   Product folders

    -   Environment folders

    -   Legacy vendor-specific structures

**Erratum:**

> File path inspection must never be used to decide asset inclusion.

* * * * *

3\. Native Method Invocation Errata
-----------------------------------

### 3.1 Method Detachment Is Broken by Design

**Documentation omits:**

-   Constraints on calling native (C++) methods.

**Actual behavior:**

-   Calling native methods via:

    -   `.apply()`

    -   `.call()`

    -   indirect references\
        causes repeated warnings:

> *Calling C++ methods with 'this' objects different from the one they were retrieved from is broken...*

**Erratum:**

> Native methods must be invoked **directly on their owning object** with fixed arity.

* * * * *

### 3.2 `pragma NativeMethodBehavior` Is Not Supported in DAZ Script

**Documentation / warnings imply:**

-   `pragma NativeMethodBehavior: AcceptThisObject` is a viable solution.

**Actual behavior:**

-   DAZ Script **does not support `pragma`**.

-   Adding it causes syntax or runtime errors.

**Erratum:**

> Any warning suggesting `pragma` usage is misleading and must be ignored.

* * * * *

4\. UI API Errata (Qt vs DAZ Script)
------------------------------------

**Widget catalog:** See `docs/DAZ_SCRIPT_WIDGETS.md` for the full list of script/SDK/Qt widgets and tier guidance.

### 4.1 Qt API Parity Is Incomplete and Inconsistent

**Documentation implies:**

-   Qt classes behave similarly to Qt C++ / PyQt.

**Actual behavior:**

-   Common Qt methods may not exist:

    -   `setLayout`

    -   `setWindowTitle`

-   Some widgets may not exist at all:

    -   `DzSpinBox` (in some builds)

**Erratum:**

> DAZ Script UI must assume **partial, version-dependent Qt support**.

* * * * *

### 4.2 Layout Constructors Are Strict

**Documentation omits:**

-   Constructor argument constraints.

**Actual behavior:**

-   `DzHBoxLayout` and similar classes throw:

    > *Illegal argument(s) handed to constructor*

-   Passing unexpected parent arguments fails silently or crashes.

**Erratum:**

> Layout objects must be constructed with **exactly supported signatures**.

* * * * *

5\. Logging & Performance Errata
--------------------------------

### 5.1 Console Logging Is a Performance Hazard

**Documentation implies:**

-   Logging inside loops is acceptable.

**Actual behavior:**

-   Per-asset logging causes:

    -   UI freezes

    -   Script stalls

    -   Log spam that obscures real errors

**Erratum:**

> Logging inside CMS enumeration loops must be throttled or disabled.

* * * * *

6\. Execution Model Errata
--------------------------

### 6.1 DAZ Script Is Single-Threaded and UI-Blocking

**Documentation implies:**

-   Long operations are acceptable in scripts.

**Actual behavior:**

-   CMS enumeration blocks the UI.

-   No reliable background threading exists for scripts.

**Erratum:**

> All long-running operations must:

-   Be capped

-   Support cancellation

-   Minimize UI interaction during execution

* * * * *

7\. Documentation Gaps (Explicitly Missing)
-------------------------------------------

The following **do not exist** in official documentation but are essential:

-   CMS-only vs disk-backed behavior differences

-   Asset handle lifecycle guarantees

-   `DzBase` dual memory model (Parent Ownership vs Reference Counting) — which SDK types use which model

-   Safe native method invocation patterns

-   Widget availability matrix by DAZ version

-   Performance characteristics of CMS enumeration

-   Official stance on category vs filesystem authority

* * * * *

8\. Summary Statement (Errata Verdict)
--------------------------------------

> The DAZ Studio scripting environment is **not a thin wrapper over Qt or the SDK**.\
> It is a constrained, legacy-sensitive runtime where:
>
> -   CMS categories are authoritative
>
>
> -   Native method invocation is fragile
>
>
> -   UI APIs are partial
>
>
> -   Documentation overstates consistency and understates constraints

Any correct design must therefore **treat the API as hostile-by-default** and rely only on **observed, contractually safe behavior**.

* * * * *

9\. Phase 2 CMS enumeration — observed patterns (DS6, Jul 2026)
--------------------------------------------------------------

Historical context from QtScript probe work. **Product scans use Tier B PostgreSQL only** (rev 74+). This section explains why SDK search helpers were rejected.

### 9.1 Prefer category containers over `searchForAssetsInCategory` for path reads

**Documentation implies:**

-   `searchForAssetsInCategory(categoryPath, …)` is the canonical way to list assets in a category.

**Actual behavior (DS6 QtScript probes, pre-plugin scan path):**

-   Returns `DzSearchContainerHandle` — **not** equivalent to `getCategories()` container nodes.

-   Storing the search handle and calling `getAsset(i).getRelativeFilePath()` produces warning floods and/or **empty path strings**.

-   Chained reads without storing `DzAssetHandle` also returned **empty paths** → zero poses in UI.

**Working pattern:**

-   `getCategories()` → walk to `Default/Poses/…` → `node.getAsset(i)` on **category container** nodes.

-   Path requires **stored** asset handle + method call:
    `asset = node.getAsset(i); rel = asset.getRelativeFilePath();`

**Erratum:**

> For pose browser scan in DS6, use **category container enumeration**, not `searchForAssetsInCategory`, unless re-validated with path output.

* * * * *

### 9.2 Property Reads ≠ Method Results on `DzAssetHandle`

**Documentation / Q_PROPERTY headers imply:**

-   Fields like `getRelativeFilePath` may be read as properties without `()`.

**Actual behavior:**

-   Property-first or chained property reads on container assets during scan returned **empty strings** for paths.

-   Method calls on a **stored** handle return correct paths but emit native `this` warnings (~2 per `.duf`).

**Erratum:**

> Do not assume Q_PROPERTY names work as readable path strings in DS6 scan loops. Validate with pose counts, not absence of warnings.

* * * * *

### 9.3 `getCategoryData` vs Container Walk for Category Lists

**Actual behavior:**

-   **Category paths (plugin):** C++ auto-loads from `getCategoryData(true)` on show; script syncs via `getCategoryPaths()` — path strings only, no warnings on discovery.

-   **Resolve scan target:** container walk via `getCategories()` / `getChildContainer` → warnings on node methods but **required** for asset enumeration.

**Erratum:**

> Use path-table APIs for discovery UI; use container nodes only where asset handles are needed.

* * * * *

### 9.4 Thumbnail Pixmaps on `DzAssetHandle`

**Actual behavior:**

-   `thumbnailSmallPixmap` is often valid but low resolution when upscaled in UI.

-   **`thumbnailPixmap` first** gives acceptable preview quality.

-   Icon priming methods (`loadIcon`, `loadDefaultIcon`, `forceImageReload`) improve reliability but add ~2 native warnings per preview when handle is stored.

-   Property-only pixmap reads without priming may miss thumbs for some assets.

**Erratum:**

> Prefer `thumbnailPixmap` before `thumbnailSmallPixmap`; accept thumb warnings or use disk sidecar fallback.

* * * * *

10\. Native `this` Warnings — Accepted Operational Policy (Jul 2026)
--------------------------------------------------------------------

**Observed:**

-   Warning text: *Calling C++ methods with 'this' objects different from the one they were retrieved from…*

-   DS6 continues execution using the **original** native object; scan counts, apply, and thumbnails remain correct.

**Policy:**

-   **Accepted** during scan and thumbnail refresh until a proven zero-warning path exists.

-   **`pragma NativeMethodBehavior: AcceptThisObject` is forbidden** — not supported in DAZ Script.

**Do not:**

-   Break working scans to reduce warnings (chained/property path reads → 0 poses).

-   Re-introduce per-asset `searchForAssetsInCategory` helpers (unusably slow).

**See:** `docs/HANDOFF.md` — Failed approaches table.

* * * * *

11\. UI Signal Wiring (Daz Studio 6) — probes / legacy
-------------------------------------------------------

**Actual behavior:**

-   QtScript `.connect()` handlers on widgets **do not survive** after the launching script returns.

-   **DzCallBack** via `App.getCallBackMgr()` works for modeless **probe** dialogs. Product launcher does not wire UI callbacks.

**Erratum:**

> Probes must use DzCallBack, not direct `.connect()`, for button/combo actions. The product browser is native C++ — no script UI.

* * * * *

12\. Gallery UI — Observed Patterns (DS6, Jul 2026)
---------------------------------------------------

**Product mandate (Jul 2026):** Tiled CMS thumbnail grid only; ≥1000 tiles per scrollable view. **`DzListView` list rows are not acceptable product UX.** See `docs/DesignContract.md` §8.5.

### 12.1 Primary: native plugin tiled gallery

**Product path (v1.0.5.1 / API rev 158):**

- **`TurboMetaBotBrowserDialog`** + **`TurboMetaBotGalleryWidget`** — `QListView` IconMode + `DzAssetItemModel`; per-instance `setItemsPerPage()`; no global `AssetMgr` mutation.
- Native scan via `bindCategoryPathScan()` (Tier B `CategoryContent`); filter rebind via **`DzAssetHandle`** cache (see §13).
- Launcher: **`TurboMetaBotBrowserDialog.launchPrimaryBrowser()`** — re-run focuses existing primary window.

### 12.2 Historical: script `DzAssetView` tiled gallery (pre-rev 109 — removed from product)

**Was validated in probes 0e–0g; no longer shipped:**

- **`DzAssetView` + `DzSearchContainer`** — Smart Content–style labeled tiles; scroll; click/double-click apply.
- Tile layout via **`AssetMgr.setShowLargeIcons(true)`** — **global**; restored on close.
- Capacity >250 via **`AssetMgr.setMaxItemsPerPage(N)`** — **global**, registry-persisted; **never `N=0`**.

**Erratum:** QtScript `DzAssetView` cannot exceed ~250 tiles without global `AssetMgr` mutation. **Do not restore** as product fallback — use the native plugin.

### 12.3 `DzListView` — probe / historical only

**Historical (Jul 2026):** `DzListView` + `DzListViewItem` provided scrollable list rows when AssetView was unavailable. **Not acceptable as the shipped gallery** per user mandate.

Manual Qt scroll/cell approaches still failed (G1–G6 in HANDOFF). ListView remains for init-failure debugging only.

**Working list pattern (fallback):**

```javascript
item = new DzListViewItem(listView);
item.setPixmap(0, pixmap);
item.setText(1, label);
item.addDataItem("poseIdx", index);
```

Signals via **DzCallBack**: `clicked(DzListViewItem*)`, `doubleClicked(...)`.

### 12.4 ListView thumbnails — disk sidecar vs CMS pixmap

**Actual behavior:**

- Per-row CMS pixmap reads work but warn heavily at scale.

- Tiled gallery in product uses **`DzAssetItemModel`** (plugin) — no manual pixmap per tile.

**Historical:** probe ListView paths used disk sidecars via `makePixmapForPose()`.

**See:** `docs/HANDOFF.md` — Gallery architecture and failed approaches G1–G6.

* * * * *

13\. Native Plugin Gallery — Observed Patterns (DS6, Jul 2026)
------------------------------------------------------------

**Scope:** `TurboMetaBotBrowserDialog` / `TurboMetaBotGalleryWidget` (`dsp_turbometabot_metadata.dll`). API rev **158**; file version **1.0.5.1**. See `plugin/README.md` and `docs/HANDOFF.md`.

### 13.1 Product gallery is plugin-only in QtScript

**Observed:**

- Probe 0h: `DzAssetItemModel` is not constructible from QtScript; raw `QListView` is not exposed.
- **`DzAssetView`** can tile ≥250 poses only by mutating global `AssetMgr` — unacceptable for product UX persistence.
- **Native C++ plugin** is the only path that satisfies tiled + ≥1000 scroll + no globals.

**Erratum:**

> Ship gallery UI in **`TurboMetaBotBrowserDialog`**. Launcher opens it via **`launchPrimaryBrowser()`** — never embed the widget in `DzDialog` / `DzScrollArea`.

### 13.2 `DzAssetList` is `QList<DzAssetPtr>` — not raw pointers

**Observed (rev 20 crash):**

- Caching scan results as `DzAsset*` and calling `assets.append(asset)` on a `DzAssetList` caused **ACCESS_VIOLATION** during pose text filter rebind (`rebindScannedAssetsForPaths`).
- `insertAssets(DzAssetList)` with incorrectly populated lists corrupts memory.

**Correct pattern (rev 21):**

- Cache **`QHash<QString, DzAssetHandle>`** (or `QList<DzAssetHandle>`) from scan.
- Rebind with **`insertAsset(handle)`** per tile — same as initial scan bind path.
- Do **not** append raw `DzAsset*` to `DzAssetList`.

**Erratum:**

> Treat `DzAssetList` as a list of **smart pointer handles**, not C++ raw asset pointers. When filtering/rebinding, resolve handles and call `insertAsset()` one at a time.

### 13.3 Application shutdown vs user close

**Observed (rev 17–18):**

- Emitting `browserClosing()` on `dzApp::closing()` invoked probe `onClose` when namespaces were already torn down → script errors and `QObject::disconnect: Unexpected nullptr parameter` at main-window teardown.
- Leaving DzCallBacks wired without native cleanup caused exit crashes after plugin use.

**Correct pattern (rev 18+):**

- **`browserClosing()`** only when the user clicks **Close** in the dialog.
- On app exit (rev **108+**): `TcpBrowserInstanceRegistry::prepareAllForApplicationShutdown()` on `dzApp::closing()` and main-window destroy → each dialog `shutdownBrowserWindow()` → `unwireExternalCallbacks()`, `clearGalleryForShutdown()`, drop compact on-top flags, `deleteLater()`. Legacy per-dialog `prepareForApplicationShutdown()` delegates to the same path.
- **Update (rev 154):** `clearGalleryForShutdown()` releases **`DzAssetItemModel`s first** (each holds a `DzTSharedPointer` ref on its container), then calls `deleteIfNotReferenced()` on remaining `DzSearchContainer`s. See §13.7.
- Probe/script handlers should use **guarded dispatch** (`cbDispatch`) — never call `App.__Namespace.onClose()` directly from a callback string that may run during teardown.

**Erratum:**

> Never rely on script-side close handlers for native cleanup at application exit. Unwire callbacks in C++ before Qt destroys the main window.

### 13.4 Native scan (product path)

**Observed (rev 74+ product; rev 70+ figure filter):**

- **All scans:** Tier B PostgreSQL (`CategoryContent` scope) → relative paths → `findAssetsForFile` → bind. No SDK container enumeration. No `searchForAssets` (removed rev 70).
- Figure filter adds compat CTE in SQL when enabled.
- Legacy `wireScriptBridge=true` could emit `scanCategoryRequested()` for script scan — **not used** by product launcher (rev 109+).

**Erratum:**

> All product scans are native C++ Tier B. Do not add script scan fallback.

### 13.5 Pose text filter (tile labels)

**Observed (rev 66+):**

- Filter matches **tile labels** (CMS `filename` at scan + `getDisplayName()` when resolved), case-insensitive — not raw file path substrings.
- **250 ms debounce** via `QTimer` before rebind; use **`DzAssetHandle`** cache (§13.2).

**Erratum:**

> Debounce text filter rebind; never rebind from raw pointer caches.

### 13.6 Scan policy — manual Scan Category only

**Observed (rev 38+):**

- Toggling **Include subcategories** or **Filter to selected figure** must **not** rescan or change the gallery.
- Only **Scan Category** runs `bindCategoryPathScan()`; checkboxes affect the **next** scan only.
- `prepareForCategoryScan()` clears gallery state at the start of each scan.

**Erratum:**

> Never wire checkbox `stateChanged` to scan logic. Never re-filter bound tiles when compat options change without an explicit user scan.

### 13.7 `DzSearchContainer` lifecycle — reference counting (rev 154)

**Documentation implies:**

- `DzSearchContainer` is a `QObject` child; `setParent(nullptr)` or parent destruction releases it.
- `deleteLater()` is a safe way to dispose of SDK containers.

**Actual behavior (DS6 SDK — `DzBase`, `DzTSharedPointer`):**

- `DzSearchContainer` inherits **`DzBase`**, which documents **two** memory models: Parent Ownership (`setParent`) and **Reference Counting** (`ref()` / `unref()` / `getRefCount()` / `deleteIfNotReferenced()`).
- `DzAssetItemModel::setContainer()` stores **`DzAbstractAssetContainerPtr`** (`DzTSharedPointer`) — binding the model **increments** the container ref count.
- `DzSearchContainer` has a **protected destructor** and self-deletes when its ref count reaches zero via `deleteIfNotReferenced()`.
- `setParent(this)` on the gallery widget is for QObject hierarchy only — it does **not** drop `DzTSharedPointer` refs held by models or other SDK objects.

**Rejected approaches (do not retry):**

| Approach | Result |
|----------|--------|
| `clearRebuildableAssets()` on a **live bound** container | **ACCESS_VIOLATION / CTD** on 600+ tiles (rev 39–105) |
| Per-asset `removeAsset()` loops during prep | **ACCESS_VIOLATION** on second scan (rev 39) |
| `deleteLater()` / `delete` on `DzSearchContainer` | **ACCESS_VIOLATION** in `notifyInternal2` (rev 40–41) — protected destructor; Qt deferred delete is unsafe |
| Orphan via `setParent(nullptr)` as release strategy | **ACCESS_VIOLATION** — does not unref; stale model refs (rev 42, 152–153) |
| Deferred cleanup (idle-timer batch `removeAsset`, registry-backed deferred release) | UI freeze on close; opaque lifecycle — **rejected** (rev 150–151) |
| Raw `ownedSearchContainer` left set after model drops last ref | **Use-after-free CTD** on second large rescan (rev 153) |

**Correct pattern (rev 102+ live rebind, rev 154 release):**

1. **Live rebind / rescan:** **container swap** — fresh `DzSearchContainer` + fresh `DzAssetItemModel` for large populations; never clear in place (`kTcpSearchContainerInPlaceClearMaxAssets = 0` in `tcpconstants.h`).
2. **Retire superseded container** (`releaseRetiredAssetModel` / `releaseSearchContainer` in `tcposegallerywidget.cpp`):
   - Null **`ownedSearchContainer`** raw pointer **before** any unref (model clearing can destroy the container synchronously).
   - Swap model off the live view (`listView->setModel(newModel)`).
   - **`releaseRetiredAssetModel(oldModel, reason)`** — `model->setContainer(DzAbstractAssetContainerPtr())` drops the model's counted ref; `model->deleteLater()`.
   - **`releaseSearchContainer(container, reason)`** — `container->deleteIfNotReferenced()`; returns whether destroyed.
   - Guard superseded pointer with **`QPointer<DzSearchContainer>`** — if already destroyed via model unref, skip redundant release and log `destroyedViaModelUnref`.
3. **Shutdown / window close:** `clearGalleryForShutdown()` — release **models first**, then containers (each model holds a counted ref on its container).
4. **Diagnostics:** every release emits **`[PoseBrowser] [scan] release …`** with container/model address, asset count, reason, and ref counts (`refs=N->destroyed` or `result=retained(refs=N)`).

**Erratum:**

> Never per-asset-clear, `deleteLater`, or `setParent(nullptr)`-orphan as container release. For live gallery rebind, **swap containers** (rev 102+). Release via **refcount** (`setContainer(null)` + `deleteIfNotReferenced()`), **synchronously**, with explicit log lines. Do not defer container teardown — deferred cleanup hides lifecycle bugs and freezes the UI on close.

### 13.8 CMS path reorder — bind-parameter limit (rev 157)

**Observed:**

- PostgreSQL caps prepared-statement bind parameters at **65535**.
- `orderRelPathsViaCmsDatabaseImpl` previously built one `IN (?)` list for every gallery path. At very large path counts the reorder failed and the UI fell back to a full category rescan.

**Fix (rev 157):**

- Path count **≤ 30000:** keep the existing `IN (?)` reorder.
- Path count **> 30000:** `CREATE TEMP TABLE tcp_resort_paths`, insert paths in batches of **5000**, then `JOIN` + `ORDER BY` (see `tcpcmsdatabasequery.cpp`).

**Erratum:**

> Never put unbounded gallery path lists into a single `IN (?)` clause for CMS reorder. Use the temp-table path when over the bind budget.

### 13.9 Empty filtered scan

**Observed (rev 42+):**

- Figure filter may legitimately match **zero** poses; this is success (`return 0`), not failure.
- Gallery must show empty tiles + clear status. Native scan success with zero matches is **`bound == 0`**, not failure.
- User can scan another category or turn off figure filter and scan again.

**Erratum:**

> Treat `bound == 0` as a completed native scan. Only emit `scanCategoryRequested()` when `bound < 0` **and** legacy script bridge is wired.

### 13.10 Release vs dev UI (`TCP_RELEASE_BUILD`)

**Observed (v1.0.4.2 / rev 109):**

- **Release builds** (`TCP_RELEASE_BUILD=ON`): no Type Check toolbar; **Log** toggle (collapsible, expanded by default) + **status footer** always available.
- **Dev builds** (`TCP_RELEASE_BUILD=OFF`): probe toolbar hidden until `setDeveloperMode(true)`.

**Erratum:**

> All product releases ship with `TCP_RELEASE_BUILD=ON`. Use `scripts/build-plugin-release.bat`. Probes use `scripts/build-plugin.bat`.

### 13.11 Category tree — single load (plugin)

**Observed (rev 70+):**

- C++ populates tree on `showBrowser()`. Product launcher does not rebuild the tree from script.
- Legacy `wireScriptBridge=true` could sync script `st.allCategories` via **`getCategoryPaths()`** — not used by product launcher (rev 109+).

### 13.12 Category tree sort

**Observed (rev 19/21):**

- Lexicographic sort puts `Standing 10` before `Standing 2`.
- Fix: `QCollator` with numeric mode + `QLocale::system()`; case-insensitive child lookup in tree build; sort stored paths at start of `rebuildCategoryTree()`.

**Erratum:**

> Use locale-aware numeric collation for category tree siblings — plain `QString::compare` is wrong for numbered category names.

**See:** `docs/HANDOFF.md` — API revision table and failed approaches G11–G12, S1–S2.

* * * * *

14\. Tier B — Local CMS PostgreSQL Schema
-----------------------------------------

**Documentation implies:**

- Legacy third-party table/column names from old binaries or SDK strings can be copied directly into SQL without validation — always confirm against `cms_db_schema_probe`.

**Actual behavior:**

- The live **`Content`** database on a running Daz instance is authoritative.
- Some join tables omit columns that appear in other CMS versions (e.g. **`show_vendor_categorization`** on **`compatibility_base_content`**).
- CMS user tables live in schema **`dzcontent`** on DS6 clusters; **`public`** may be empty in **`pg_catalog`** listings.
- Tier B **`WITH RECURSIVE`** compat CTEs must expose **`fldCompatibilityBaseParent`** on each step, not **`RecID`** alone (**42703** otherwise).

**Erratum:**

> Before writing or changing Tier B SQL, run **`scripts/probes/cms_db_schema_probe.dsa`** (plugin API rev **58+**) and update **`docs/CMS_DATABASE_SCHEMA.md`** from the generated report. Use **`pg_catalog`** column names from the probe, not assumed DzCore field names.

**See:** `docs/CMS_DATABASE_SCHEMA.md`, `docs/DesignContract.md` §0.1.