# TurboMetaBot Injector — Metadata Model

**Status:** Refined from **CDDS** emitters + **TurboMetaBot Metadata Browser** CMS consumption; Support/Manifest/Supplement element set audited against samples 1–3. **Compatibility / Scene ID authoring model revised 2026-08-11 and accepted for canonical cases through TMBI-178:** infer user-facing context roots from each DUF's loaded scene hierarchy; preserve loader-specific choices when several DUFs share a Scene ID; do not pair bases from package-wide DSF counts. The standalone app owns the verified mapping set and every CompatibilityBase edit; only that accepted set is emitted. **2026-08-13 (TMBI-186/187/188):** the Scene ID editor persists window state; the plugin never raises missing-CompatibilityBase attention; the Scene ID gate fires only on package-internal DSF references.  
**Related:** `docs/DesignContract.md` · `docs/Architecture.md` · `docs/CMS_DATABASE_SCHEMA.md` · `docs/SOW.md` · `docs/HANDOFF.md` · `docs/INFERENCE_MATRIX.md`

This document defines **what metadata Injector creates**, **how it is recorded on disk**, and **how it relates to the local CMS** after DIM install — using two working codebases as guidelines.

### Working reference projects

| Project | Path | Use for |
|---------|------|---------|
| **CDDS** | `C:\Users\swallace\Projects\CDDS` | Support `ContentDBInstall`, Manifest, Supplement, Support `.dsa` trigger, zip layout, Asset exclusion baseline (`CanAdd`) |
| **TurboMetaBot Metadata Browser** | `C:\Users\swallace\Projects\turbocontent-pose-browser` | Post-install CMS gates: category membership, visibility flags, compat figure filter, `file_and_path` → AssetMgr bind, product sort fields |

When implementing: **diff emitters against CDDS**; **prove packages against Browser SQL gates** after DIM install. Official Daz docs name elements; these projects show what works.

---

## Layers at a glance

| Layer | Files | Purpose |
|-------|--------|---------|
| **A. Smart Content Support** | `Content/Runtime/Support/<identity>.dsx` (+ `.dsa` importer, optional `.jpg`) | Asset/product metadata imported into CMS |
| **B. DIM install envelope** | Zip-root `Manifest.dsx` + `Supplement.dsx` + `Content/` tree | Install Manager packaging |
| **C. Local CMS (post-install)** | PostgreSQL `dzcontent` (modern tables) | What Browser queries — **read-model only in v1** |

**Distinction:** “Metadata DSX” = Support `ContentDBInstall` (layer A). DIM still needs Manifest + Supplement (layer B). CDDS emits **all three**, plus a Support `.dsa` that calls `AssetMgr.queueDBMetaFile(baseName)`.

Injector does **not** write CMS directly in v1.

---

## Package layout (CDDS-proven)

```text
IM########-##_ProductName.zip          ← naming is CDDS-style; Injector may choose a clear third-party convention
├── Manifest.dsx                       ← zip root
├── Supplement.dsx                     ← zip root
└── Content/
    ├── Runtime/
    │   └── Support/
    │       ├── <StoreID>_<Token>_<Name>.dsx
    │       ├── <StoreID>_<Token>_<Name>.dsa   ← queues DB meta import
    │       └── <StoreID>_<Token>_<Name>.jpg   ← optional
    └── People/ | Props/ | data/ | Runtime/ | ...
```

**Staging rule:** Build `package-root/{Manifest.dsx, Supplement.dsx, Content/...}`, then zip the package-root **contents** (not an extra outer folder).

**Support identity filename (CDDS):** `<StoreID>_<ProductToken>_<ProductName>` with spaces and `:` → `_`; if StoreID empty → `<ProductToken>_<ProductName>`.

### Third-party identity (locked — TMBI-7)

| Field | Rule |
|-------|------|
| **StoreID** | Vendor **display name** from `config/vendors.yaml` (e.g. `Renderosity`, `DAZ 3D`). Never invent a fake DAZ store identity. |
| **ProductToken** | Intake SKU / Product ID; numeric tokens strip leading zeros (CDDS-style). Operator **Generate** fills an 8-digit random SKU when the pack has no store id (TMBI-92) — not a claimed DAZ store SKU. |
| **GlobalID** | Random UUID (no braces), minted **once** when the draft GlobalID is empty (`tmbi::ensureGlobalId` at ingest and write gate). **Never** regenerate if already set. **Same value** in Support DSX and Manifest. **Not** CDDS MD5-from-SKU. |
| **ProductStoreIDX** | **Omit.** CDDS does not emit it; deferred until live DIM (TMBI-68) proves need. |

DIM zip naming (when zip emit returns): `<CODE><8-digit SKU>-<2-digit index>_<Product Name>.zip` using the vendor **code** from `vendors.yaml` (separate from StoreID display name). Until output-directory intake (TMBI-20), the final zip is published under `Documents/TurboMetaBot Injector/Packages`; only staging remains in the temporary session tree.

---

## A. Smart Content Support DSX (`ContentDBInstall`)

**Physical path:** `Content/Runtime/Support/<identity>.dsx`  
**Root:** `ContentDBInstall VERSION="1.0"` (CDDS: `Form1.cs` Support writer ~1790–1981)

**Documented nesting (validated across samples 1–3, n=136 Support DSX):**

```text
ContentDBInstall VERSION="1.0"
└── Products                          ← wrapper (always present; usually one Product)
    └── Product VALUE="Display Name"
        ├── StoreID / GlobalID / ProductToken
        ├── Artists / Artist(+)
        ├── Assets / Asset(+)
        │     ├── ContentType, Audience
        │     ├── Categories / Category(+)
        │     ├── Tags / Tag(*)          ← uncommon in store packs
        │     ├── Compatibilities / Compatibility(*)
        │     ├── CompatibilityBase(?)
        │     └── Userwords / Userword(*)
        ├── SupportAssets / SupportAsset(+)
        └── ObjectCompatibilities / ObjectCompatibility(*)
```

### Product-level fields

Under `Products/Product` (not bare under `ContentDBInstall`):

| Field | Required (CDDS / samples) | Notes |
|-------|--------------------------|-------|
| `Products` | Always (samples) | Wrapper; **document and emit**. Typically one `Product` child |
| `Product/@VALUE` | Yes | Display name |
| `StoreID` | Optional / present in store packs | Injector: vendor display name from `config/vendors.yaml` (e.g. `DAZ 3D`). Support filename uppercases sanitized StoreID (`DAZ_3D_…`). Never invent a fake DAZ store SKU |
| `GlobalID` | Yes | Stable GUID; **same as Manifest GlobalID**. Injector: random UUID minted once (TMBI-7) |
| `ProductToken` | Yes | Injector: SKU / Product ID from intake; numeric tokens strip leading zeros (CDDS-style). DIM zip form `<CODE><8-digit SKU>-<2-digit index>_<name>.zip` |
| `Description` | Optional in CDDS | **Not observed** in samples 1–3 (0/136). Safe to omit unless we have real text |
| `Artists/Artist` | Yes in CDDS path / always in samples | Drives CMS `product.artists` → Browser artist sort; multiple `Artist` allowed |

### Asset-level fields (`Assets/Asset`)

CDDS writes `Asset/@VALUE` as **library-relative without a leading slash** (e.g. `People/.../Asset.duf`), stripping a `Content/` prefix from staged paths. Validate against live import whether leading `/` is also accepted; **keep Manifest / CMS path agreement**.

**Daz JSON Link (`.djl` / `*.duf.djl`):** Studio folder-view links (`{"path":"<target>"}`). **Not** Smart Content Assets — do not inventory or emit Support `Assets/Asset` rows for them. Still copy into the DIM Content tree (and list under `SupportAssets` like other non-asset payload).

| Field | Samples (n=136 DSX) | Browser impact |
|-------|---------------------|----------------|
| `ContentType` | Always when assets present | CMS `content.content_type_id` → `"tblType"."fldType"`. **Primary UX:** type badge / overlay on Smart Content and Content Library gallery tiles (e.g. “Pose”, “MDL”). Not what drives Browser figure-filter inclusion (that is Compatibility / CompatibilityBase). Still required for store-shaped Support and CMS consistency |
| `Audience` | Always; value **`Teens`** in all sampled assets | Soft metadata — default `Teens` unless operator overrides |
| `Categories/Category` | Always (≥1) | **Critical** → `category_content`. Prefer **`/Default/...`**. Browser only exposes `Default` tree. Emit Category children in **alphanumeric VALUE order** (matches plugin edit panel) |
| `Tags/Tag` | **Uncommon** (~20/136 packs) | Keywords; omit or empty OK |
| `Compatibilities/Compatibility` | Common (~121/136) | **References** → `compatibility_base_content` (figure filter). Emit Compatibility children in **alphanumeric VALUE order** (matches plugin edit panel) |
| `CompatibilityBase` | Common on defining assets (~106/136) | **Defines** → `content.compatibility_base_id` |
| `Userwords/Userword` | Almost always (~130/136); often empty `VALUE=""` | Soft metadata; emit empty placeholder to match store shape if desired |

**Sample audit (2026-08-05):** Every Support element seen in samples 1–3 is listed above. Only previously undocumented tag was the **`Products`** wrapper. No extra Asset children (`Region`, `Metadata`, etc.) appeared.

### Compatibility IDs (define vs reference)

Daz Smart Content uses **two related fields** that share path-string forms but play opposite roles. Nearly every Asset that must survive Browser/Smart Content **figure filter** needs at least one `Compatibility` reference. Assets that *are* a new filterable target (hair, wardrobe piece, prop, new actor) also **define** a `CompatibilityBase` so sibling materials/morphs can point at them.

| Role | Support field | Who gets it | CMS |
|------|---------------|-------------|-----|
| **Define** a filterable identity | `CompatibilityBase` | Loadable figure/prop/wearable that *is* the thing | `content.compatibility_base_id` |
| **Point at** an identity | `Compatibilities/Compatibility` (list) | Materials, morphs, presets; often the wearable itself (stock figure) | `compatibility_base_content` |

**Path form (canonical):**

- Leading `/`, no trailing `/`
- Stock figures: `/Genesis 9/Base`, `/Genesis 8/Female`, `/Genesis 8.1/Female`, `/Genesis 8/Male`, …
- Product-scoped (CDDS Custom Compatibility): `/<ProductName>/<ItemStem>` where `ProductName` is Supplement/product display name (operator-editable for vendor zips) and `ItemStem` is the defining asset filename without extension
- Outfit pieces often nest: `/<ProductName>/<PieceStem>`; some packs also use a root `/<ProductName>` base on the outfit wearable
- Prefer standard Studio paths; CDDS `#`-suffix Poser-style leaves are legacy — use only when matching existing Support

**Product laws:**

1. When figure/prop filterability matters, nearly every Asset gets **`Compatibilities[]`**. Operator may mark explicit “no filter” exceptions.
2. **`CompatibilityBase` only on assets that define a user-facing context target** — not on every MAT/pose and not merely because a DUF references geometry. A whole-outfit preset that loads already-identified shirt/pants/shoes objects defines no additional target. A composite prop with child geometry defines one target at its main context root unless a child is independently useful for Filter by Context. **ContentType is classification evidence, not proof that a base is required.** Review attention must use confirmed/proposed context-root evidence rather than ContentType prefixes alone (TMBI-163).
3. **Package-local base registry:** minting a base on asset A makes that path available to assign as `Compatibility` on sibling assets (mats, morphs, wearable presets) in the same review session.
4. An asset may list **multiple** `Compatibility` values (figure + product piece; G8 + G8.1; multi-piece hair).
5. Do **not** invent product bases from filename or ContentType alone at high confidence. Propose them from the DUF load graph, exact node/geometry references, and resulting parent hierarchy; require review for mint + sibling assignment.
6. Character morph/texture packs that only target Genesis usually need **stock figure `Compatibility` only** — no product `CompatibilityBase` / ObjectCompat unless they also ship a new loadable target with mesh.
7. Author `ObjectCompatibility` for each confirmed **context root** so selecting that live object can resolve its CompatibilityBase for Filter by Context. A DSF's mere presence does not require a mapping, and multiple DSFs under one composite root normally still produce one mapping.

**Hair package pattern (Soft Curls–style):**

```xml
<!-- Wearable DEFINES product base + REFERENCES stock figure -->
<Asset VALUE="People/Genesis 9/Hair/.../Soft Curls Long Hair Genesis 9.duf">
  <ContentType VALUE="Follower/Hair"/>
  <Compatibilities>
    <Compatibility VALUE="/Genesis 9/Base"/>
  </Compatibilities>
  <CompatibilityBase VALUE="/Soft Curls Long Hair for Genesis 9/Soft Curls Long Hair Genesis 9"/>
</Asset>

<!-- Material REFERENCES the product base (not CompatibilityBase) -->
<Asset VALUE="People/Genesis 9/Hair/.../MATS/Soft Curls Long Hair Color 001 Medium Brown.duf">
  <ContentType VALUE="Preset/Materials/MDL"/>
  <Compatibilities>
    <Compatibility VALUE="/Soft Curls Long Hair for Genesis 9/Soft Curls Long Hair Genesis 9"/>
  </Compatibilities>
</Asset>
```

**CDDS markers (reference only):** `~path` → `CompatibilityBase`; `` `path `` → `Compatibility`. Injector emits proper XML; same semantics.

**Browser gate:** With figure filter on, assets with **no** CMS compat row (`compatibility_base_id` nor `compatibility_base_content`) are **omitted**.

### SupportAssets

**Nesting:** inside `Product` (sibling of `Assets`, before `ObjectCompatibilities`).

CDDS:

```xml
<SupportAssets VALUE="/Runtime/Support/<identity>.dsx">
  <SupportAsset VALUE="/People/.../file.duf"/>
  <!-- CDDS lists essentially every package file (leading slash), not only “non-user-facing” -->
</SupportAssets>
```

**Injector policy:** Emit `SupportAssets/@VALUE` pointing at the Support `.dsx` (leading `/Runtime/Support/...`). Include `SupportAsset` children as required for a working import — **validate** whether full-tree listing (CDDS) is necessary or whether a minimal set suffices; do not assume the earlier “non-user-facing only” interpretation without a live test. Samples: present on **all** 136 Support DSX files.

### ObjectCompatibilities (Scene ID)

**Nesting:** inside `Product` (after `SupportAssets`). Product-level relative to assets, not a per-`Asset` child.

**Scene ID** binds the asset URI of a loaded scene object to the CompatibilityBase used by **Filter by Context**:

```xml
<ObjectCompatibilities>
  <ObjectCompatibility
    VALUE="/data/.../Item.dsf#NodeId"
    REF="/ProductName/ItemStem"/>
</ObjectCompatibilities>
```

| Part | Meaning |
|------|---------|
| `VALUE` (**Scene ID**) | Exact asset URI reported for the loaded context-root object, normally geometry `.dsf` path + `#` node id |
| `REF` | Same path string as that item’s **`CompatibilityBase`** (and what mats use as `Compatibility`) |

The primary purpose is runtime context resolution: selected scene object → Scene ID / node asset URI → CompatibilityBase → assets whose `Compatibility` references that base. ContentType has no role in that lookup. It remains an independent classification field.

**Soft Curls (1:1 mesh ↔ base):**

```xml
<ObjectCompatibility
  VALUE="/data/outoftouch/Soft%20Curls%20Long%20Hair/Soft%20Curls%20Long%20Hair%20Genesis%209/SoftCurlsLongHair_252749.dsf#SoftCurlsLongHair_252749"
  REF="/Soft Curls Long Hair for Genesis 9/Soft Curls Long Hair Genesis 9"/>
```

**Chaotic Fringe (piece base; `#` may be internal node id, not file stem):**

```xml
<ObjectCompatibility
  VALUE="/data/ForlornVoid/FV%20Chaotic%20Fringe%20Hair%20Genesis%209/.../FV_Chaotic_Fringe_Hair_Base_Genesis_9.dsf#FV_Hair_Cap_Genesis_9"
  REF="/dForce FV Chaotic Fringe Hair for Genesis 9/FV Chaotic Fringe Hair Base Genesis 9"/>
```

#### Context-root authoring model (revised 2026-08-11)

The unit of inference is **not** a package-wide DSF candidate or a DSF count. It is the scene hierarchy created by loading a DUF:

1. Parse each DUF's scene/node references and determine which DSF nodes it instantiates.
2. Preserve parent relationships, including children parented beneath bones of a skeletal root.
3. Identify **user-facing context roots**: independently selectable product objects for which compatible materials, poses, morphs, or presets should be returned.
4. Propose one CompatibilityBase + ObjectCompatibility per context root.
5. Present the complete DUF → scene object hierarchy → DSF/node/Scene ID evidence to the operator for full correction.

**Gate scope (TMBI-188):** only DUFs whose loaded DSF nodes resolve inside the package's own content root participate in the Scene ID gate. External figure/geometry references (e.g. `/data/DAZ 3D/...` stock figures) never gate; a package with no internal DSF references skips the gate entirely. The editor lists each loader's package-internal `.dsf` refs alongside the hierarchy evidence.

Package-wide `Content/data/**/*.dsf` inventory remains useful evidence and must still exclude `/Morphs/` and `/UV Sets/`, but it cannot decide association cardinality by itself.

**Canonical scenarios:**

| Loaded result | Bases / ObjectCompatibilities |
|---------------|-------------------------------|
| One DUF creates one DSF-backed scene object | One base and one Scene ID association |
| Shirt, pants, and shoes DUFs each create an independent object; outfit preset loads all three | Three mappings, one per piece; **none** for the outfit preset |
| One hair/prop DUF creates a main root plus ties, barrettes, buckles, or other children under the root/bones | Normally one mapping for the main context root; no child mappings |
| A child object is genuinely an independently useful Filter-by-Context target | Operator may promote it and create its own base/mapping |
| Pose/material/morph preset changes objects but creates no new context root | No new base or Scene ID mapping |

**Build Scene ID `VALUE`:**

1. Library-relative path with leading `/`, forward slashes; encode spaces as `%20` (XML writer escapes `&` etc. in attributes)
2. `#` fragment — prefer in order:
   - Primary figure/geometry node id parsed from the `.dsf` when identifiable
   - Else **file stem** (CDDS default; Soft Curls matches stem)
3. When DSF node id and stem disagree, prefer confident DSF node id; else stem + review flag

**Pair `REF`:** use the CompatibilityBase defined by the DUF asset that owns the confirmed context root. `REF`, the defining asset's `CompatibilityBase`, and compatible siblings' `Compatibility` strings must be byte-identical.

**Operator authority is mandatory.** The editor must allow keeping, deleting, editing, and creating CompatibilityBases and ObjectCompatibility rows. It must show current DUF → DSF/node/Scene ID relationships and parent hierarchy. Empty confirmation is valid and distinct from cancel. Automation cannot predict every authored hierarchy.

**Candidates are not output.** Every geometry-loading DUF remains visible as an optional authoring candidate even when inference suppresses it as an outfit/set loader or composite child. Visibility and dropdown availability do not create metadata. Loader choices remain distinct even when several DUFs instantiate the same Scene ID; the verified mapping row remains unique, and selecting a candidate transfers ownership to that exact loader (TMBI-178). When the operator explicitly creates or promotes a base/mapping and presses **Continue**, that pair becomes verified and may be written—even when it intentionally breaks the inferred rule. Final DSX writers consume only the verified mapping/base set. CompatibilityBase and Scene ID mapping authoring remain exclusively in the standalone app; the review plugin displays the resulting base as selectable/copyable read-only text and does not duplicate that editor (TMBI-166..168, TMBI-181).

**No compatibility is authoritative output, not a warning waiver.** A geometry candidate can be explicitly marked × / None. The decision is retained against the exact declined Scene ID in `compatibility_explicit_none_scene_ids`; the legacy loader-level `compatibility_explicit_none` flag is true only when the whole loader has no retained base. This permits a suppressed composite child to be declined while its main root remains mapped. A declined candidate creates no CompatibilityBase and no ObjectCompatibility row and remains distinguishable from unresolved evidence, suppression, deletion, or dialog Cancel. If the exact candidate is a proposed/review context root that policy says requires an association, that red is enforced by the **app-side** gates (interactive editor + headless review) — the plugin never raises it because base authorship already happened at the gate (TMBI-187). A suppressed candidate that agrees with inference does not gain that warning. A future explicit warning-clear/acknowledgement feature may suppress warnings. Scene ID association authoring remains app-only (TMBI-169).

**Do not** invent Scene IDs from filenames, ContentType, or unreferenced package geometry. Prefer exact node asset URIs derived from DUF/DSF evidence; uncertain relationships remain explicit review items.

#### Runtime consumption (validated in Browser plugin code)

When the operator selects an object in the Scene tab and filters to it, `TurboMetaBotGallery/tcposegallerywidget.cpp` (`buildFigureCompatContext`) resolves the selection through the node’s **asset URI** — the live form of the Scene ID:

```cpp
const DzUri uri = node->getAssetUri();
const qint64 baseId = assetMgr->getCompatibilityBaseForNodeUri( uri.toString() );
const QString basePath = assetMgr->getCompatibilityBasePathForNode( node );
```

Those seeds become the compat IDs/paths matched in Tier B SQL against `content.compatibility_base_id` / `compatibility_base_content`. Consequences for authoring:

| Behavior | Injector implication |
|----------|----------------------|
| Selection → node asset URI → compatibility base | Without `ObjectCompatibility`, a newly injected mesh may resolve to **no** base, so nothing matches when filtering to it |
| Figure / bone selection expands the compat **hierarchy** (`compat_up` / `compat_down`) | Stock figure `Compatibility` on wearables keeps them visible under figure filter |
| Follower / prop selection uses **exact seeds** (`selectionUsesFigureCompatHierarchy` false) | Product base path must match **exactly** between `ObjectCompatibility/@REF`, the wearable’s `CompatibilityBase`, and each material’s `Compatibility` — no near-miss spellings |
| Assets with no CMS compat row are omitted under figure filter | Author compat on every asset intended to appear for a selected object |

### Companion importer `.dsa` (CDDS-required convention for Smart Content)

CDDS always writes `Content/Runtime/Support/<identity>.dsa`:

```javascript
// DAZ Studio version 4.6.0.18 filetype DAZ Script
if( App.version >= 67109158 ) {
   var oFile = new DzFile( getScriptFileName() );
   var oAssetMgr = App.getAssetMgr();
   if( oAssetMgr ) {
      oAssetMgr.queueDBMetaFile( oFile.baseName() );
   }
}
```

List `.dsa` (and `.dsx`, `.jpg` if present) in **Manifest** as `Content/Runtime/Support/...`.

### Which files become Assets (CDDS `CanAdd` baseline)

**Typically excluded** from `Assets` (substring heuristics — refine in review):  
`.dsx`, `.dsa` (unless explicitly allowed), common image/map types, `/data`, `.obj`, Poser extensions, `Thumbs.db`, `.txt`, `.html`, `.psd`, etc.

**Typically included:** user-facing Studio presets such as `.duf` (and similar) under library paths.

---

## B. DIM package files

### `Manifest.dsx` (CDDS ~1317–1356)

```xml
<DAZInstallManifest VERSION="0.1">
  <GlobalID VALUE="<same-as-Support-GlobalID>"/>
  <File TARGET="Content" ACTION="Install" VALUE="Content/People/.../Asset.duf"/>
  <File TARGET="Content" ACTION="Install" VALUE="Content/Runtime/Support/<identity>.dsx"/>
  <File TARGET="Content" ACTION="Install" VALUE="Content/Runtime/Support/<identity>.dsa"/>
  <!-- optional .jpg -->
</DAZInstallManifest>
```

**Laws:**

- Every installable file: `TARGET="Content"`, `ACTION="Install"`, `VALUE="Content/<forward-slash-relative>"` — **only** these three attrs on `File` in samples
- Elements seen: `DAZInstallManifest`, `GlobalID`, `File` only
- Generate Manifest from the **final staged tree**; normalize `\` → `/`; do not list root `Manifest.dsx` / `Supplement.dsx` as Content files
- Include Support triad files

### `Supplement.dsx` (CDDS ~1983–1990)

```xml
<ProductSupplement VERSION="0.1">
  <ProductName VALUE="Product Name"/>
  <InstallTypes VALUE="Content"/>
  <ProductTags VALUE="DAZStudio4_5"/>
</ProductSupplement>
```

**Sample audit:** elements seen = `ProductSupplement`, `ProductName`, `InstallTypes`, `ProductTags` only. **No** `ProductStoreIDX` in sampled store packs.

**Note:** CDDS does **not** implement `ProductStoreIDX`. Official DIM docs describe it for store packages. **Injector (TMBI-7):** omit from writers; revisit only after live DIM (TMBI-68) if CMS indexing needs it.

Preserve existing `ProductTags` when re-packaging a zip that already has Supplement (CDDS recreation path).

---

## C. Mapping to local CMS (Browser read-model)

After DIM install + Support import, expect modern `dzcontent` tables. **RecIDs are install-local** — Support DSX uses **path strings**; CMS resolves IDs on import.

| Support / package field | CMS destination | Browser dependency |
|-------------------------|-----------------|--------------------|
| Product name / artists / ids | `product` | Product/Artist/date **sort** (`LEFT JOIN product`) |
| Asset path | `content.file_and_path` (+ `filename`) | Scan returns path; gallery **binds** via AssetMgr |
| ContentType | `content.content_type_id` → `"tblType"."fldType"` | **Tile type badge / overlay** in Smart Content and Content Library (e.g. Pose, MDL). Optional for TurboMetaBot Browser `CategoryContent` inclusion; required for some pose-only probe scopes. Not used for figure-filter matching |
| Categories | `category_content` → `"tblCategories"` | **Inclusion authority** |
| CompatibilityBase | `content.compatibility_base_id` → `"tblCompatibilityBase"` | Figure filter |
| Compatibilities (extra) | `compatibility_base_content` | Figure filter multi-base |
| Import/visibility outcomes | `user_facing`, `is_installed`, `hide` | Hard filters: facing + installed + not hidden |
| Category vendor flags | `category_content.is_vendor`, `show_vendor_categorization` | `is_vendor=false OR show_vendor_categorization=true` |

### Browser path conventions

| Kind | Canonical form | Notes |
|------|----------------|-------|
| Category | `Default/...` or `/Default/...` | Browser strips leading `/`, backslashes → `/`; **only `Default` tree is shown** |
| Compatibility base | `/Genesis 9/Base` (leading `/`) | Trailing `/` stripped; resolver tolerates some forms — emit canonical |
| Scene ID | `/data/<vendor>/<product>/<item>.dsf#<NodeId>` | Spaces `%20`; must match the node asset URI Daz reports for the loaded object |
| `file_and_path` | CMS-relative, `/` separators | Must match AssetMgr registration; case-folded cache key in Browser |

### Hard inclusion SQL (production CategoryContent)

From `tcpcmsdatabasequery.cpp`:

- `category_content` membership in selected category (or descendants)
- `(cc.is_vendor = false OR cc.show_vendor_categorization = true)`
- `c.user_facing = true AND c.is_installed = true AND c.hide = false`
- Optional figure-filter compat match on `content.compatibility_base_id` **or** `compatibility_base_content`
- Compat seeds come from the selected node (Scene ID → base) or a figure-list JSON; figure/bone selections expand the base hierarchy, follower/prop selections do not
- Dedupe: `DISTINCT ON (c.file_and_path)`

**Gap CDDS alone does not guarantee:** files in a zip ≠ category membership + visibility + compat. Injector’s review step must ensure those relationships are authored.

---

## Inference inputs (policy)

**Trust order:** DUF contents > filename > file path (after any existing Support metadata in-package). Draft tables: **`docs/INFERENCE_MATRIX.md`**.

1. Existing Support `ContentDBInstall`  
2. DUF `asset_info.type` (gunzip if needed; later deeper JSON clues)  
3. Filename tokens  
4. Library-relative path segments (with `CanAdd`-class exclusion for non-assets)  
5. Existing Manifest / Supplement product clues  

**Do not** treat folder name alone as final category membership without review.  
**Do not** invent Scene IDs / ObjectCompatibilities without an instantiated scene object and its DSF/node (or Poser geometry) evidence.  
**Do not** infer CompatibilityBase necessity from ContentType alone. Propose product bases from DUF load structure and context-root evidence, then let the operator fully revise them. Stock figure paths from strong path/filename cues are still valid `Compatibility` proposals.

Detailed define-vs-reference + Scene ID tables: **`docs/INFERENCE_MATRIX.md` §C**.

---

## Glossary

| Term | Meaning |
|------|---------|
| **Support DSX** | `Content/Runtime/Support/<Store>_<SKU>_<ProductName>.dsx` — root element `ContentDBInstall`; the Smart Content metadata file (same basename as companion `.dsa` / optional `.jpg`) |
| **Support identity** | Filename stem CDDS-style: `<StoreID>_<ProductToken>_<ProductName>` (spaces/`:` → `_`); third-party StoreID must not impersonate a real DAZ SKU |
| **Products / Product** | Support wrapper: `Products` → one (typical) `Product` holding identity, Assets, SupportAssets, ObjectCompatibilities |
| **Support DSA** | Same folder/basename as Support DSX; importer script calling `queueDBMetaFile` |
| **Manifest.dsx** | DIM install file list |
| **Supplement.dsx** | DIM product display / tags |
| **ContentType** | Smart Content type path string (Support `ContentType/@VALUE`). Drives the gallery tile type overlay in Smart Content / Content Library; inferred via `config/inference/content_type.yaml` |
| **Category** | Smart Content category path; Browser cares about `Default/...` |
| **CompatibilityBase** | Path that defines a user-facing context target (`/<Product>/<Stem>` or stock) |
| **Compatibility** | Path that **references** a base — materials/morphs/presets (and wearables → stock figures) |
| **Package base registry** | Bases minted in the current package, available to assign as Compatibility on siblings |
| **Stock figure base** | Canonical Genesis (etc.) path such as `/Genesis 9/Base` |
| **Product-scoped base** | `/<ProductName>/<ItemStem>` minted for a new hair/wardrobe/prop target |
| **Context root** | Independently useful scene object that should drive Filter by Context; composite implementation children normally share the main root's context |
| **Scene ID** | Selected object's node asset URI in `ObjectCompatibility/@VALUE`, normally `/data/.../file.dsf#NodeId` |
| **ObjectCompatibility** | Product-level Scene ID → CompatibilityBase `REF`, enabling selected-object context resolution |
| **DIM** | Daz Install Manager |
| **CMS** | Local Content Management PostgreSQL DB |

---

## Validation checklist

**Urban Pop Injector emit (2026-08-07 — historical flat-correlation validation; not acceptance for the revised context-root model):**

- [x] Support `.dsx` + `.dsa` (+ `.jpg`) present under `Content/Runtime/Support/`
- [x] XML well-formed (`ContentDBInstall` → `Products` → `Product`)
- [x] Browseable assets categorized under `/Default/...`
- [x] Historical output kept outfit/script without a base and assigned mats to minted piece bases
- [x] ObjectCompatibility present; `REF` byte-matches minted CompatibilityBase paths
- [ ] Zip layout Manifest + Supplement + `Content/` *(deferred — Support-only emit)*
- [ ] Support/Manifest `GlobalID` identical *(no Manifest yet)*
- [ ] DIM installs without layout errors
- [ ] Post-install CMS probe / Browser gates (TMBI-68)

Full checklist (unchanged intent):

- [x] Zip layout matches CDDS: root Manifest + Supplement + `Content/` *(TMBI-129/143 writer and clean-stage fixtures)*
- [x] Support `.dsx` + `.dsa` (+ optional `.jpg`) present and Manifest-listed
- [x] Support/Manifest `GlobalID` identical
- [x] XML well-formed (DOM writer; full escaping)
- [ ] Browseable assets categorized under `/Default/...`
- [ ] Filterable assets have `Compatibility` and/or `CompatibilityBase` as required; product bases are owned only by confirmed context-root assets; targeting siblings reference those bases
- [x] Confirmed context roots—not raw DSF counts—have matching `ObjectCompatibility` rows; canonical orchestration presets and composite children do not gain spurious bases *(broader graph/bone/vendor variants remain TMBI-157/158)*
- [ ] DIM installs without layout errors
- [ ] Post-install CMS probe: `file_and_path`, categories, compat, product row as expected
- [x] Base path strings identical across `ObjectCompatibility/@REF`, defining asset `CompatibilityBase`, and sibling `Compatibility` values (exact-seed writer fixtures)
- [ ] TurboMetaBot Browser: category scan tile + figure-filter behavior + path bind
- [ ] Scene-tab selection of the injected figure/prop resolves to its base and surfaces its materials/presets
- [x] No fabricated DAZ store SKUs
- [x] Field set checked against CDDS writer; consumption checked against Browser SQL
