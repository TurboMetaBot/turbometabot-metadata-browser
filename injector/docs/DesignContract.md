# Design Contract — TurboMetaBot Injector

**Status:** Product law refined from CDDS emitters + TurboMetaBot Browser CMS consumption. **Compatibility / Scene ID direction revised 2026-08-11 and accepted through TMBI-178:** author Filter-by-Context identities from DUF-created scene hierarchy and user-facing context roots, not package-wide mesh counts. The authoritative CompatibilityBase/mapping editor is standalone-app-only. The plugin reviews ordinary asset metadata and displays the confirmed CompatibilityBase as selectable/copyable read-only text; TMBI-181/182 completes that UI transition. **2026-08-13 (TMBI-186/187/188):** the Scene ID editor persists its window state; the plugin never raises missing-CompatibilityBase attention (`compatibility_base_attention_enabled` ships `false` — base authorship already happened at the gate); the Scene ID gate fires only on package-internal DSF references. Pack 0.1.21 remains schema 1, with broader graph/bone/vendor evidence and policy representation still tracked under TMBI-157..160. **Review attention** and **plugin explorer + bulk-edit UX** remain locked.  
**Product law for agents:** Treat **§0**, **§0.1**, **§1**, **§1.1**, **§2**, and **§3** as binding.

**Related:** `docs/HANDOFF.md` · `docs/SOW.md` · `docs/Architecture.md` · `docs/METADATA_MODEL.md` · `docs/CMS_DATABASE_SCHEMA.md` · `docs/INFERENCE_RULE_PACK.md` · `docs/INFERENCE_MATRIX.md`

**Reference code:** `C:\Users\swallace\Projects\CDDS` (write) · `C:\Users\swallace\Projects\turbocontent-pose-browser` (read)

---

## 0) Non-negotiable goals

1. **Correctness beats cleverness.** Prefer explicit packaging and metadata paths proven by CDDS output shape and Browser query gates.

2. **User confirmation is the gate.** Inference proposes; the operator verifies. Do not package until required unknowns are resolved or explicitly skipped with an audit record.

**Review attention (locked 2026-08-07 — TMBI-50):**

| Severity | Meaning | Examples |
|----------|---------|----------|
| **Red** | Missing required field or conflict | Blank ContentType / Categories / Compatibilities; blank **CompatibilityBase only when required** (below); non-empty `conflicts[]`; ObjectCompat `needsReview` |
| **Yellow** | Type known, category leaf incomplete | Full Body poses missing `/Default/Poses/By Region/Full Body` **or** `/Default/Poses/By Function/…`; Partial Body poses missing a `/Default/Poses/By Region/Partial Body/…` leaf (By Function **not** required); root-only `/Default/Wardrobe` (etc.) without a child leaf |

**CompatibilityBase required when** the asset defines an independently useful **context root** in the scene hierarchy. ContentType may support that proposal but is not the deciding signal. Orchestration presets that load already-identified objects and child geometries inside one composite root do not require their own base. Materials, morphs, poses, and scripts do not define a base unless the operator explicitly establishes a new context target. Missing compatibility never raises review attention when raw DUF `asset_info.type` is `scene`, `scene_subset`, or `prop`, or when inferred ContentType is rooted at `Prop`, `Set`, or `Scene`. **Enforcement (TMBI-187):** the review plugin ships with `compatibility_base_attention_enabled: false` — it never re-judges base authorship because that happened at the app's Scene ID gate; only app-side surfaces that keep base policy may enable it.

**Pose yellow escapes:** `/Default/Poses/Expressions/…` or `/Default/Poses/Other/…` alone is enough (no By Function required). **Partial Body** poses need a By Region leaf only — By Function is required only when `/Default/Poses/By Region/Full Body` is present. Expression poses also receive `/Default/Poses/By Region/Partial Body/Head` from inference.

**UI / gate:** Red/yellow **tile chrome** (border + corner). Soft close gate — **Exit Anyway** records skips (`submit_review.skips` + app/plugin logs) or **Review** keeps the draft. Product-level blanks (vendor/SKU) are out of scope for tile chrome. **Scene ID gate scope (TMBI-188):** the gate fires only when a DUF loads geometry whose DSF node resolves inside the package's own content root; external figure/geometry references never gate, and packages with no internal DSF refs skip the gate. The editor also persists its window geometry (`scene_id_editor/geometry`, TMBI-186).

**Configurability (locked 2026-08-07):** Attention criteria are **editable YAML** (`config/inference/review_attention.yaml`, schema_version 1). App loads with the rule pack; plugin receives `attention_rules` on `hello_ack`. Shared `tmbi::ReviewAttention` interprets rules (compiled defaults mirror the shipped YAML).

3. **Browser-usable CMS result is the product.** After DIM install, authored metadata must satisfy TurboMetaBot Metadata Browser inclusion and bind rules — not merely “files installed on disk.”

4. **Formats are evidence-based.** Match working CDDS XML field sets and Daz docs. CMS meaning comes from Browser SQL + `docs/CMS_DATABASE_SCHEMA.md`. Do not invent columns or hard-code RecIDs.

5. **Vendor packages without metadata are first-class.** Renderosity, RenderHub, and similar layouts are in-scope; do not require DAZ Store packaging.

6. **CDDS is a template, not scripture.** Copy emission *shape*; do **not** copy brittle string-concat XML, order-dependent parsers, unchecked `7za` calls, or SKU/GlobalID heuristics unsuitable for third-party packs.

---

## 0.1 Write / host / package policy (v1)

| Decision | Rule |
|----------|------|
| **Host** | **Option C:** standalone worker owns all file operations, initial inference, and final package emission; **Daz Injector plugin owns the metadata review/edit GUI** and live installed-metadata/scene lookup. Plugin connects to the running standalone app. |
| **Stage layout** | `package-root/Manifest.dsx`, `package-root/Supplement.dsx`, `package-root/Content/...` — then zip the package-root **contents**. |
| **Support triad** | `Content/Runtime/Support/<identity>.dsx` + companion `.dsa` (`queueDBMetaFile`) + optional `.jpg`, all listed in Manifest. |
| **GlobalID** | One stable GUID per logical product; **same value** in Support DSX and Manifest (CDDS alignment). |
| **CMS population** | Indirect via DIM install + Support import. **No direct PostgreSQL CMS writes in v1.** Read-only installed-metadata lookup in the Daz review plugin is in scope. |
| **CMS docs role** | Read-model of what import creates and what the review plugin may query for installed bases; not a write API. |

**Still forbidden:**

- Live/destructive CMS writes without an explicit future SOW change
- Hard-coded CMS RecIDs
- Impersonating real DAZ store SKUs for third-party packs
- Treating directory names alone as category membership without review
- Silently inventing product-scoped CompatibilityBase / Compatibilities from filename tokens alone (stock figure Compatibility from strong path cues may be proposed; product base mint + sibling assign require review)
- Inventing Scene ID / ObjectCompatibility from ContentType, filename, or package-wide mesh inventory without evidence that the DUF instantiates that DSF/node as a context root
- Emitting Support-only packages without Manifest (or Manifest without Support triad when Smart Content is the goal)

---

## 1) UX principles

1. **Zip in → metadata out → DIM zip.** One product identity per input package. Support + Manifest/Supplement + Content stage into a DIM zip on explicit **Build DIM package**. Live DIM install remains last (TMBI-68).
2. **Standalone:** intake artifacts → extract → **layout normalize** (`Content/`) → inventory → read existing → infer → publish draft.
3. **Daz plugin:** connect → review/edit with live Daz context → **Save** working edits → close window to **submit** confirmed metadata (Studio exit does not submit).
4. **Standalone:** **Build DIM package** stages Content + Support triad + Manifest/Supplement, optionally gzips plain `.duf`/`.dsf` in the staged tree only, then publishes the DIM zip under `Documents/TurboMetaBot Injector/Packages` until output-directory intake (TMBI-20) lands. Plugin submit remains optional for review iteration.
5. **Confidence is visible.** Trust order in §2.
6. **Dry-run before write.** Plugin previews Support DSX (and later Manifest/Supplement) supplied by standalone — no Daz-side file writes.
7. **Inference is assistive.** Standalone proposes from clues; the Daz plugin review is the packaging gate.
8. **Thumbnails are review evidence, not decoration.** The plugin must render each asset's staged sidecar image (`<preset>.duf.png` / `.tip.png` / `.jpg`); for many assets the image is the only practical way to validate an inferred ContentType, category, or compatibility. Assets with no image are flagged as higher review risk. Package assets are **not installed**, so `DzAssetItemModel` / `findAssetsForFile` (the Browser's CMS-bound thumbnail path) cannot be reused — load images from disk read-only.
9. **Packaging is a separate, deliberate action.** Plugin metadata edits commit only on an explicit **Save** (no autosave). Closing the plugin window still **submits** a review (Studio exit does not). The operator may **Build DIM package** on the current draft without connecting the plugin. Optional gzip never mutates the extract working copy. Live DIM install remains last (TMBI-68).
10. **Context mapping is fully operator-editable.** Automation proposes from DUF load graphs and scene hierarchy. The operator may keep, edit, delete, or create CompatibilityBases and Scene ID associations, including confirming an intentionally empty result.
11. **Candidate visibility is not metadata emission.** Every DUF that instantiates geometry remains available in the standalone app context editor, including suppressed set/outfit loaders and composite children. A candidate emits nothing merely because it is visible. Pressing Continue verifies the current mapping set, including explicit operator overrides that contradict inference; only that verified app set may reach Support metadata. The plugin does not edit Scene ID mappings (TMBI-166..168).
12. **No compatibility is an authoritative emission decision, not automatic policy compliance.** Every candidate selector provides an explicit × / None choice that creates no base or Scene ID row and is distinguishable from unresolved, inferred suppression, deletion, and Cancel. The app persists the decision against the exact declined Scene ID, so a composite child can be declined while the main root remains mapped. A proposed/review context root that our rules say requires an association remains red even if another root on the same loader retains a base, until a future explicit warning-clear/acknowledgement feature is implemented. A suppressed loader or child that agrees with the rules does not gain that context-root warning (TMBI-169).

### 1.1 Plugin explorer + bulk-edit UX (locked 2026-08-08; selection-lock refined same day)

**Explorer (not tile-only):**

- Gallery supports **tile view** and **list view**, with explorer-like controls.
- List columns (v1): name, path, modified, created, size, ContentType, CompatibilityBase, attention/severity. File-extension “type” is useless (almost everything is `.duf`/`.dsa`) — omit it.
- Operator can sort by those columns in **list** view (column headers). In **tile** view, the same sort fields are available via a **right-click context menu** (no column headers in tile mode).

**Selection:**

- Multi-select is required (not single-tile only). Selection chrome must be **visually obvious** (more than text highlight alone).
- **Select All / Select None / Invert Selection** act on the **currently visible** gallery rows only.
- Selection is **sticky by asset identity**: changing folder filter (or include-subfolders) rebuilds the visible set; any previously selected assets that remain visible stay selected.
- **While a metadata field is locked for edit** (focused / mid-edit): gallery selection is **frozen**. Changing selection (click, Ctrl-click, Select All/None/Invert) prompts that the current edit must be **Saved** or **Discarded** before the selection can change; **Cancel** keeps the edit and the prior selection. Operator workflow: **select the target set first**, then edit, then Save.
- **Mode chrome:** A bright yellow outline marks the active workspace — **one ring** around the folder tree + gallery while selecting; the **Input fields** panel (parent) as soon as any editable metadata field holds the edit lock (TMBI-111). Typing in Categories/Compatibilities Add path (or any other editable field) engages the lock the same way as ContentType. Selecting/copying the read-only CompatibilityBase never engages that lock. **Save** or **Discard** (or clearing the lock) returns yellow to select mode; a failed Save restores edit chrome so the operator can retry.
- **Field lock chrome:** Nested inside Input fields: the locked editable field **section** (label + controls for ContentType / Categories / Compatibilities) shows a **green** outline. Yellow (parent) + green (child section) together. Only one editable field is locked at a time; switching requires Save / Discard / Cancel (TMBI-114/115). Selection stays frozen only while the lock is **dirty** (unchanged). CompatibilityBase is display-only and excluded from both yellow and green edit-scope borders (TMBI-181/182).

**Folder tree:**

- Tree is rooted at the children of **`Content/`** (the `Content` node itself is not a useful leaf — packages never place assets directly there).
- Default: gallery shows all inventoried assets (today’s behavior).
- Selecting a tree folder filters the gallery to that folder’s assets.
- Toggle: **this folder only** vs **this folder and subfolders**.
- Folder filter changes while a field is locked follow the same Save / Discard / Cancel gate as gallery selection (frozen target set).

**Bulk edit / Save (dirty fields only):**

**One field at a time:** Focusing an editable field locks that field for edit (single- or multi-select). Other editable metadata fields look inactive but remain **focusable** so the operator can click them to switch locks. CompatibilityBase remains focusable only for text selection/copy and never switches or acquires the edit lock. Save writes the locked dirty field onto **the frozen selection** (the set that was selected when the lock was taken).

Leaving a dirty lock (focus another field, or other leave-edit actions) prompts: **Discard Edit** / **Save Edit and Switch** / **Cancel**.

| Field | Display | Edit model | On Save (if that field is locked & dirty) |
|-------|---------|------------|---------------------------------------------|
| Categories[] / Compatibilities[] | **Union** of selected (sorted); read-only list | **Add** (input + Add) or **✕ remove** per row — no free-text replace of the whole list | For each selected asset: apply pending **adds** and **removes**; other entries on that asset stay |
| ContentType | Unanimous value, else **blank** (mixed) | Line edit | Written to every asset in the frozen selection |
| CompatibilityBase | Unanimous confirmed value, else **blank** (mixed) | Selectable/copyable read-only text; authored in standalone Scene ID editor | Never written by plugin Save |
| Untouched / grey fields | May show union / blank / values for context | Not editable while another field is locked | **Not written** |

So the operator can change only ContentType on a multi-selection and Save without disturbing Categories. **Add** of a path already present on the union still queues an ensure-all write (union ≠ unanimous). Mid-edit selection growth is **not** supported — select the full set before editing.

**List sort order:** Categories and Compatibilities are always shown sorted alphanumerically in the edit panel; Support DSX emit matches that display order.

**Path picker QoL (TMBI-117..126, TMBI-164, revised by TMBI-181):** Categories / Compatibilities / ContentType retain cascading browse/autocomplete and free-text where applicable. Categories use `Categories.txt`; ContentType uses `ContentTypes.txt`. Compatibility Browse has two source-separated sections: **Current Package** first, containing only bases from the active draft, and **Installed CMS** below it. Process/CMS caches must never retain or display package bases from a previous session. Pickers emit path strings only (no RecIDs); CMS reads are plugin-only and never writes. The plugin no longer offers a CompatibilityBase picker; its confirmed value is selectable/copyable read-only text.

**UI boundary:**

- Standalone UI is limited to zip selection, package artifacts (store/SKU/authors/image), output path, status/errors, and session controls.
- Daz plugin is the primary metadata authoring UI.
- `Supplement.dsx` is product-level intake data. Per-DUF assumptions belong to the draft metadata model / Support DSX, not Supplement.
- Daz plugin performs no extraction, copies/moves, compression, staging, or package writes.

---

## 2) Inference policy

**Host:** `InferenceEngine` lives in the **standalone app only**. The Daz plugin reviews and overrides proposals; it does not run inference or own rule editing.

**Rule pack (architecture law):**

- Inference criteria are **data-driven**, not hardcoded in engine logic. The standalone loads a versioned external rule pack at runtime.
- **Schema:** `docs/INFERENCE_RULE_PACK.md` (`schema_version: 1`). Default pack path: `config/inference/`.
- `docs/INFERENCE_MATRIX.md` seeds the **default** pack content and documents product-law floors; it is not the runtime config.
- **MVP ships a user-editable plain-text YAML rule pack.** Operators may edit those files directly; **no GUI rules editor in MVP**.
- **Post-MVP:** optional GUI editor over the same config format. Vendor packs are too varied for a fixed matrix to ever be complete; tunable criteria are required.
- User-edited rules must not bypass DesignContract safety floors (e.g. inventing Scene IDs without DUF-instantiated context-root evidence, inventing pose By Function leaves without tokens) unless an explicit advanced override is later scoped.

**Trust order (highest first):**

1. Existing Support `ContentDBInstall` in the package  
2. **DUF contents** (`asset_info.type`, etc. — after gunzip if needed)  
3. Filename tokens  
4. Library-relative path segments  
5. Existing DIM Manifest / Supplement product clues  

Detailed mapping tables (default seed): **`docs/INFERENCE_MATRIX.md`**. Runtime schema: **`docs/INFERENCE_RULE_PACK.md`**.

**Cardinality (product law):**

- Inference uses **multiple signals** (DUF fields, filename, path, existing Support) — not a single value lookup.
- **Many → one** is normal for ContentType (e.g. material family + `uber_iray` → `Preset/Materials/MDL`).
- **Categories** and **Compatibilities** are **multi-valued** on a single asset (one → many / many → many). Emit and review **lists**, not a single category or single compat.
- **CompatibilityBase** (define) vs **Compatibility** (reference) are distinct: mint product bases only on confirmed/proposed context roots; assign those paths as Compatibility on targeting siblings.
- **Scene ID** (`ObjectCompatibility`): selected object's node asset URI → CompatibilityBase `REF`. Propose from DUF-instantiated hierarchy, never raw mesh inventory cardinality.
- Future rules may expand many→many further; the data model must allow multiple categories and multiple compatibilities from the start.  

**Asset vs non-asset (starting baseline from CDDS `CanAdd`):**

- Default **exclude** from Smart Content `Assets`: Support/meta (`.dsx`, Support `.dsa`), images used as maps/thumbs, `/data` payloads, `.obj`, Poser cruft, `Thumbs.db`, text/html, etc.
- User-facing library presets (`.duf`, etc.) are the primary Asset candidates.
- Refine the exclusion list with review; do not treat substring heuristics as infallible.

**Must appear in review before packaging:**

- Third-party product identity (`StoreID` / `ProductToken` / optional Supplement store index)  
- Whether an asset is required to be figure-filterable (compat required) vs category-only  
- **Standalone Package Bases / Context Mapping workspace (TMBI-159):** package-base choices plus DUF load tree, exact Scene IDs, context-root selection, candidate promotion, explicit None, and mapping add/edit/delete. The plugin may use current-package and installed-CMS base paths when editing ordinary Compatibilities, but CompatibilityBase itself is display-only there and all authoring remains in the app.  
- When package has no mintable wearable/prop but has materials/morphs/poses → **required:** use Daz installed-metadata lookup or manual path entry in plugin review
- **Scene ID / ObjectCompat mappings:** operator reviews DUF → instantiated hierarchy → DSF/node Scene ID in the authoritative standalone editor, including intentionally empty mappings. CLI accepts only safe, unambiguous context roots and returns `review_required` otherwise.  
- Any CompatibilityBase / Compatibilities not backed by existing metadata or strong structured clues  
- Subcategories proposed only from weak folder heuristics (no filename/path token)  

**Inference hard rules (also see `docs/INFERENCE_MATRIX.md`):**

- Wearable with weak cues → default category **`/Default/Wardrobe/Outfits`** (do not leave blank)  
- Do **not** invent pose By Function subcategories (e.g. Standing) without a stand/sitting/… token in name or path  
- Do **not** auto-emit high-confidence product `CompatibilityBase` from filename or ContentType alone; propose from DUF load structure, instantiated DSF/node evidence, and user-facing context roots  
- Character morph/MAT packs targeting Genesis → stock figure `Compatibility` only unless a new loadable target is present  
- Propose ObjectCompatibility only for a context root instantiated by a DUF; a DSF existing on disk is evidence, not sufficient cause  
- A single DUF → single DSF-backed root normally defines one base/mapping  
- A whole-outfit preset loading independently identified pieces defines no additional base/mapping  
- A composite prop with multiple child geometries normally defines one base/mapping at the main root, including children parented beneath bones  
- The operator can override every proposed base and mapping and create missing ones  

**Category law for Browser usefulness:**

- Prefer category paths under **`/Default/...`** (Browser tree root is `Default`; leading `/` is stripped when resolving). Assets only categorized outside `Default` may install but **will not** appear in TurboMetaBot Browser’s category UI.

---

## 3) Browser consumer acceptance (product law)

After DIM install + metadata import, each intended browseable asset must meet the Browser’s hard gates (see `tcpcmsdatabasequery.cpp`):

| Gate | Requirement |
|------|-------------|
| **Category membership** | Row in `category_content` for a selected `Default/...` category (or descendant when subcats enabled) |
| **Visibility** | `content.user_facing = true`, `content.is_installed = true`, `content.hide = false` |
| **Vendor categorization** | Membership satisfies `is_vendor = false OR show_vendor_categorization = true` |
| **Path bind** | `content.file_and_path` resolves via AssetMgr (`findAssetsForFile`) to a tile |
| **Figure filter (when used)** | Compatible via `content.compatibility_base_id` (**CompatibilityBase** on defining asset) and/or `compatibility_base_content` (**Compatibility** refs); assets with **no** compat mapping are omitted under figure filter |
| **Scene-selection filter** | Browser resolves the selected node’s asset URI (**Scene ID**) to a compat base; injected meshes need `ObjectCompatibility` so selection resolves. Follower/prop selections match **exact** base paths — `REF`, `CompatibilityBase`, and material `Compatibility` strings must be identical |
| **Sort usefulness** | `product` name/artists/dates populated when Product/Artist/date sorts matter |

**Validation matrix (ship checklist):**

- [ ] Category scan finds the asset under the authored Default path  
- [ ] Figure filter includes it for each declared base  
- [ ] Figure filter excludes it for undeclared bases (when testing negatives)  
- [ ] Selecting each intended context root resolves the expected base and compatible assets  
- [ ] Selecting composite implementation children is not required to expose separate results unless the operator declared them independent targets  
- [ ] AssetMgr resolves emitted relative path  
- [ ] Product/artist/date sort placement matches authored product metadata  

---

## 4) Safety and recovery

- Isolated working directories per input zip  
- Audit inferred vs edited vs skipped vs written  
- Proper XML DOM/writer with full escaping (do not copy CDDS string concatenation)  
- Deterministic forward-slash paths; Manifest generated from the **final staged tree**  
- Idempotent re-run where practical  

---

## 5) Relationship to reference projects

- **CDDS** — working **writer**. Authority for package layout, Support/Manifest/Supplement field *sets*, Support `.dsa` import trigger, and Asset exclusion baseline.
- **TurboMetaBot Metadata Browser** — working **reader**. Authority for post-install inclusion, compat filtering, and path bind expectations.
- Injector sits between them: emit like CDDS; be consumable like the Browser expects.

---

## 6) Open design decisions

- [x] **Host:** Option C split — standalone worker + Daz review/edit plugin (see `docs/Architecture.md` §0)
- [x] Inference rule-pack format (`docs/INFERENCE_RULE_PACK.md` + skeleton `config/inference/`)
- [x] **Standalone stack: C++ / Qt 6.10.3 Widgets**, built and shipped from the **TurboMetaBot monorepo** alongside the Browser (see `docs/Architecture.md` §0.1). Chosen for one toolchain and one distribution, and so the `MetadataModel` + IPC envelope exist as **one** compiled implementation under `injector/shared/`
- [x] **Monorepo layout:** Injector is a sibling product tree under `injector/`; Browser keeps root `plugin/` / `docs/` / `releases/`. No path collisions; separate release artifacts (see `docs/Architecture.md` §0.2)
- [x] Plugin presentation model: Browser-style gallery + metadata edit panel (TMBI-47/48); explorer, tile/list, folder tree, bulk edit, selection freeze, and nested mode chrome accepted through TMBI-126; reuse the gallery grid shell, **not** CMS / `DzAssetItemModel`
- [x] Daz Injector plugin implementation strategy: **separate** Studio DLL under `injector/plugin/`; custom gallery model (TMBI-47); lifetime patterns from Browser via `docs/PLUGIN_LIFETIME.md` — no shared Browser binary
- [ ] Sidecar thumbnail naming coverage across vendors, and the placeholder/flag UX when a package ships no image *(placeholder tiles exist; coverage survey open)*
- [x] **Local IPC transport: Windows named pipe** (`QLocalServer` in the app ↔ `QLocalSocket` in the plugin, both `Qt6::Network`), carrying **length-prefixed JSON**. Chosen because it binds no port and is ACL-scoped to the current user, satisfying "no network exposure" without a token layer
- [ ] IPC protocol completeness: reconnect/cancel/packaging-status push (hello + list_sessions + fetch_draft + save_edits + submit_review live; formal schema doc still thin)
- [ ] Qt deployment model for the app: interim is **windeployqt beside the exe**; decide Studio-dir vs self-contained long-term (TMBI-85)
- [x] **Zip library: miniz** (Unlicense) vendored under `injector/third_party/miniz/` — bounded extraction and full DIM compression are live; staged DUF/DSF gzip memory bounding remains TMBI-144
- [x] **YAML library: yaml-cpp 0.8.0 (MIT)** vendored under `injector/third_party/yaml-cpp/` — `RulePackLoader` loads `config/inference/`; `LayoutNormalizer` consumes `LayoutRules` from `layout.yaml` (no C++ seed duplicate)
- [x] Hierarchy-aware Scene ID / ObjectCompatibility authoring with standalone operator control for canonical cases (completed acceptance slices TMBI-161..164 and TMBI-166..171 plus loader-specific ownership TMBI-178); broader graph/bone/vendor/schema scope remains TMBI-157..160, while TMBI-165 retains its repeated/mixed-drop edge work
- [x] Exact third-party `StoreID` / `ProductToken` / GlobalID namespace (TMBI-7 Done): StoreID=`vendors.yaml` display; ProductToken=SKU strip zeros (+ Generate); GlobalID=UUID once via `ensureGlobalId`; **ProductStoreIDX omitted** until live DIM
- [ ] Whether Support `Asset/@VALUE` keeps CDDS’s no-leading-slash form vs normalizing to leading slash (must stay consistent with Manifest/`file_and_path` after install — **validate live**)
- [ ] Exotic Poser-only ObjectCompat edge cases beyond `Runtime/Geometries` stem fallback
- [ ] Batch UX chrome (tabs vs queue)
- [ ] Continue expanding default pack **0.1.21** from `INFERENCE_MATRIX.md`; wardrobe, accessory, material, pose, morph, and settings slices exist, but the complete vocabulary matrix is not finished (TMBI-75/76)
- [x] **Review attention context-root revision (TMBI-163):** red/yellow chrome and pose laws retained; hierarchy evidence replaces ContentType as the context-root criterion, with a legacy fallback for drafts lacking hierarchy evidence
- [x] **Review attention YAML pack (TMBI-91):** `review_attention.yaml` + IPC `attention_rules` on `hello_ack`; unknown schema_version rejected
- [x] **Plugin-side base attention disabled (TMBI-187):** `compatibility_base_attention_enabled` ships `false`; `compatibility_exempt_category_prefixes` default `/Default/Wardrobe/Outfits` (exact-or-under, case-insensitive). The plugin never judges base authorship.
- [x] **Scene ID gate narrows to package-internal DSF refs (TMBI-188):** only DUFs whose loaded DSF nodes resolve under the package content root gate; external refs and internal-ref-free packages skip the gate.
- [x] **Scene ID editor window-state persistence (TMBI-186):** maximize hint + `scene_id_editor/geometry` saved/restored through `%LOCALAPPDATA%` QSettings on accept/reject.
---

## Product checklist

- [x] Host, package layout, and Browser acceptance locked; hierarchy-aware context mapping UX specified (implementation TMBI-157..163)  
- [x] Metadata layers documented in `docs/METADATA_MODEL.md`  
- [x] Stack, IPC transport, and monorepo layout locked (`Architecture.md` §0.1–§0.2)  
- [x] Failed approaches recorded in HANDOFF  
- [x] Vertical slice: extract → layout normalize → inventory → inference → IPC draft → plugin **thumbnail gallery**  
- [x] Full DIM writer emits staged Content + Support + Manifest/Supplement + zip (TMBI-129 trusted)  
- [x] Edit panel + explicit Save + submit-on-close IPC + TMBI-50/91 attention + TMBI-163 context-root attention
- [x] Plugin explorer + multi-select bulk edit (§1.1 / TMBI-93+; Studio smoke PASS through TMBI-116; TMBI-97 Done)
- [x] Path-picker QoL — cascading browse + autocomplete for Categories/Compatibilities/CT (§1.1 / TMBI-117..126); the prior plugin CompatBase picker is superseded by selectable read-only display under TMBI-181/182  
- [x] DUF load graph + context-root model + authoritative standalone Package Bases / Context Mapping editor for canonical cases; remaining breadth/schema work stays under TMBI-157..160  
- [ ] Writers + inference validated via **live DIM install** + Browser acceptance (TMBI-68 — **last**)  
- [ ] Post-install probe + Browser gallery/figure-filter check  
