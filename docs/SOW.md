# TurboMetaBot Metadata Browser — Scope of Work

**Status:** **v1.0.5.1** first public beta (API rev **158**, July 2026). Launcher: **`TurboMetaBot.dsa`**.  
**Platform:** Daz Studio **6.x** (native SDK plugin + minimal QtScript launcher)  
**Product:** Modeless **metadata browser** — Smart Content category tree from **`Default`**, tiled CMS gallery, sort, filters, apply / convert, multi-instance.

**Authoritative implementation docs:** `docs/HANDOFF.md`, `plugin/README.md`, `docs/DesignContract.md` (§0 / §0.1 / §8.5)

---

## 1. Product definition

| Item | Value |
|------|--------|
| **User-facing name** | TurboMetaBot Metadata Browser |
| **Shipped artifact** | `dsp_turbometabot_metadata.dll` |
| **Primary UI** | `TurboMetaBotBrowserDialog` + `TurboMetaBotGalleryWidget` |
| **Entry point** | Launcher script calls **`TurboMetaBotBrowserDialog.launchPrimaryBrowser()`** |
| **Fallback** | **None** — if DLL missing, script prints install instructions and exits |

The product is **not** a script-built UI. Scan, filter, sort, gallery, and browser chrome live in **native C++**.

---

## 2. Objectives

Deliver a **fast, stable, modeless** metadata browser that:

- Uses **local CMS metadata only** (AssetMgr + local PostgreSQL Tier B in plugin) — **no filesystem library walks**
- Shows a **scrollable tiled thumbnail gallery** (≥1000 assets per view; no global `AssetMgr` page-size hacks on the product path)
- Applies assets (and optional cross-figure convert) to the **selected scene figure**
- Supports **multiple independent browser instances** with user labels
- Does **not regress** locked fixes documented in `docs/HANDOFF.md`

Workflow accelerator for CMS metadata under **`Default`** — not full Smart Content parity with every Daz pane.

---

## 3. In scope (shipped through v1.0.4.2)

### 3.1 Browser UI (plugin)

- Modeless window parented to Daz main window; usable while the scene is interactive
- Category tree under **`Default`** (all descendant CMS paths)
- **Scan Category** — only action that refreshes the gallery; options apply on **next** scan
- **Include subcategories**; figure filter: none / selected figure / figure list (JSON config)
- **Sort by** + direction (CMS SQL at scan time)
- **Filter by name…** — boolean label filter (`&&`, `||`) after scan (debounced)
- **New Instance** — additional independent browser windows with editable instance labels
- Compact **Minimize** mode (floating icon + label)
- Collapsible **Log** + status footer (release build)
- **Load**, **Convert & Apply** (tile right-click), **Close**
- Clean shutdown when browser or Daz exits — no orphan windows (rev 108+)

### 3.2 Scan backends (plugin)

| Mode | Backend |
|------|---------|
| **All scans** | Tier B PostgreSQL (`CategoryContent`) → relative paths → AssetMgr bind |
| Figure filter **on** | Same + compat CTE in SQL |
| Forbidden | SDK container enumeration fallback, `searchForAssets`, filesystem scan |

### 3.3 Launcher script (minimal)

- Detect plugin API rev ≥ 7 via **`TurboMetaBotBrowserDialog.productApiRevision()`**
- Call **`launchPrimaryBrowser(figureListConfigPath)`** — focus existing primary or create one
- Re-run script with browser open → **focus** existing window (no duplicate primary)
- If DLL missing: clear error message only (no script UI)

---

## 4. Explicit non-goals

- Favorites, ratings, tagging, cross-pane sync
- Dockable `DzPane` product shell (future idea only)
- SQL-driven category tree replacing AssetMgr tree (unless explicitly re-scoped)
- Full legacy third-party metadata suite parity

---

## 5. Definition of success (v1.0.5.1 — met)

With plugin deployed and Daz restarted:

1. Launcher **`TurboMetaBot.dsa`** opens **native Metadata Browser** (API rev **158**, file version **1.0.5.1**)
2. Categories load **once**; scan populates large tiled gallery without mutating global AssetMgr
3. Figure filter, sort, label filter, multi-instance behave as documented
4. Apply / Convert & Apply work with a figure selected in Scene
5. Re-run launcher with browser open → existing primary window focused (rev 109+)
6. Close browser and exit Daz — **no crash**, **no orphan plugin window**
7. Multi-instance compact floaters all drop behind other apps when Daz loses OS foreground
8. Sort-rescan on a very large gallery uses CMS temp-table reorder (no full-rescan fallback)
9. No recurrence of failures listed in `docs/HANDOFF.md`

---

## 6. Operating rules for future work

- Prefer **smallest correct change** in `plugin/TurboMetaBotGallery/`
- Update **`docs/HANDOFF.md`** API rev table when behavior changes
- Re-run **`cms_db_schema_probe.dsa`** before Tier B SQL changes
- Stability over refactors; do not retry approaches in HANDOFF “failed approaches”
