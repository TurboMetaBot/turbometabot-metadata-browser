# CMS PostgreSQL Schema (Tier B — TurboMetaBot Metadata Browser)

**Status:** Schema notes for Tier B SQL. **Re-run the probe on your machine** after CMS/Daz upgrades — do not treat any example IDs or counts from old notes as universal.

**Product use:** All category scans in the native plugin query the local CMS database via Tier B SQL (`CategoryContent` scope). See `tcpcmsdatabasequery.cpp`.

**Authority:** Local cluster only while Daz Studio is running (`dbname=Content`, user `dzcms`). See `docs/DesignContract.md` §0.1.

---

## How to regenerate (required before changing Tier B SQL)

1. Build/deploy plugin, restart Daz.
2. Run **`scripts/probes/cms_db_schema_probe.dsa`**
3. Report: `Documents/DAZ 3D/Studio/cms_db_schema_probe_report.txt`
4. Confirm table/column names against the report before editing SQL.

**Plugin API:** `writeCmsDatabaseSchemaProbe()` — rev **58+**.

**Do not commit** machine-specific probe reports (row counts, category RecIDs, compatibility RecIDs, ports, or absolute paths). Those vary by install.

---

## Architecture (typical DS6 CMS)

| Topic | Finding |
|--------|---------|
| **Schema** | CMS user tables typically live in **`dzcontent`**. Schema **`public`** may be empty. |
| **search_path** | Unqualified names (`content`, `category_content`) resolve via the Daz connection (often includes **`dzcontent`**). Quoted `"tblCategories"` / `"tblType"` also work. |
| **Dual model** | **Modern** lowercase tables (`content`, `category_content`, …) used for Tier B SQL. **Legacy** `tbl*` tables (`tblContent`, `tblCategoriesContent`, …) may remain in the same schema. Do not assume 1:1 row counts between pairs without validation. |
| **Flags** | Modern `content.*` and `category_content.*` often use native **`boolean`**. Existing Tier B SQL may compare with **`'t'`/`'f'`** (works on the PostgreSQL versions Daz ships). Prefer `true`/`false` in new SQL when touching these columns. |
| **FK metadata** | `information_schema` FK queries limited to `table_schema = 'public'` may return **no rows**; use **`dzcontent`** or `pg_catalog` if needed. |

### Core tables (`dzcontent`) used by product scans

| Table | Role |
|-------|------|
| `content` | Asset row; `file_and_path`, flags, `content_type_id`, `compatibility_base_id` |
| `category_content` | Category membership; `category_id` → `"tblCategories"."RecID"` |
| `compatibility_base_content` | Extra compat links (`is_vendor`; may **not** have `show_vendor_categorization`) |
| `"tblCategories"` | Category tree |
| `"tblCompatibilityBase"` | Compat hierarchy |
| `"tblType"` | Type names (`fldType`) |
| `product` | Product metadata (name, artists, install/purchase dates) — used for sort / reorder |

Row counts and RecIDs are **install-specific**. Resolve categories and compatibility bases through the SDK (`findCategoryID`, `findCompatibilityBaseID`, etc.), not hard-coded RecIDs from another machine.

---

## Tier B scan SQL (implemented)

**Tables:** `content` + `category_content` + `"tblType"` + recursive `"tblCategories"` + recursive `"tblCompatibilityBase"` (+ optional `compatibility_base_content`).

**Category / compat seeds:** Obtained at runtime from AssetMgr / figure filter — never assume fixed RecIDs across installs.

**Types (pose-biased scopes):** `"fldType"` values such as `'Preset/Pose'` and `'Preset/Pose/Hierarchical'` — look up RecIDs via `"tblType"` on your cluster if needed.

**Compat CTE:** `compat_up` / `compat_down` must output **`("RecID", "fldCompatibilityBaseParent")`** — not `RecID` alone.

**Gallery sort (scan time):** CMS SQL `ORDER BY` per `TcpPoseGallerySortMode` — filename (default), product name, artist, date installed/purchased/added, last updated. Applied when **Scan Category** runs (rev 67+); not live re-sort on combo change (rev 68+). Inner query still uses `DISTINCT ON (c.file_and_path)` for dedupe.

**Large path reorder (rev 157+):** PostgreSQL bind-parameter limits apply. Path lists over the in-repo threshold use a temp table (`tcp_resort_paths`) instead of a single huge `IN (?)` list.

**Figure-filter scans:** **Tier B DB only** — no `searchForAssets` SDK fallback (rev **61+**).

---

## Column reference (confirm with your probe)

### `content` (dzcontent)

`id`, `product_id`, `filename`, `path`, **`file_and_path`**, `content_type_id`, **`compatibility_base_id`**, `hide`, **`user_facing`**, **`is_installed`**, `is_vendor`, … (full list from probe).

### `category_content`

`id`, **`content_id`**, **`category_id`**, **`is_vendor`**, **`show_vendor_categorization`**.

### `compatibility_base_content`

`id`, **`content_id`**, **`compatibility_base_id`**, **`is_vendor`** (often no `show_vendor_categorization`).

### `"tblCategories"`

`RecID`, `fldCategoryName`, **`fldCategoryParent`**, **`fldIsVendor`**, `fldIsUnassigned`, `fldNewCount`.

### `"tblCompatibilityBase"`

`RecID`, `fldCompatibilityBase`, **`fldCompatibilityBaseParent`**, `fldIsFilter`, `fldIsVendor`.

### `"tblType"`

Look up pose-related rows by **`fldType`** string; RecIDs are not guaranteed identical on every install.

---

## Legacy `tbl*` pairs (same schema, not used by current scan SQL)

| Modern | Legacy analogue |
|--------|------------------|
| `content.id` | `"tblContent"."RecID"` (different column names: `fldOriginalFilename`, …) |
| `category_content` | `"tblCategoriesContent"` (`fldContent`, `fldCategory`) |
| `compatibility_base_content` | `"tblContentCompatibilityBase"` |

Older CMS docs often cite `tbl*` names; **Tier B product scans use the modern `content` / `category_content` path** because diagnostics and SDK `relPath` align with `content.file_and_path`.

---

## Errata (general)

| Assumption | Actual |
|------------|--------|
| CMS tables always in `public` | Often **`dzcontent`**; `public` may be empty |
| Compat CTE only needs `RecID` | Must also expose **`fldCompatibilityBaseParent`** |
| Vendor category rows are never vendor-flagged | Some category rows use **`fldIsVendor = true`** — trust the DB / SDK, not path heuristics |
| `cbc.show_vendor_categorization` always exists | May be **absent** on `compatibility_base_content` (only `is_vendor`) |

---

## Related

- SQL: `plugin/TurboMetaBotGallery/tcpcmsdatabasequery.cpp`
- Probe: `scripts/probes/cms_db_schema_probe.dsa`
- Errata: `docs/DAZ_SCRIPT_API_ERRATA.md` §14
