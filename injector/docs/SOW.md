# TurboMetaBot Injector — Scope of Work

**Status:** Implementation in progress under `injector/` (2026-08-13). **Option C** host; **C++/Qt 6.10.3** stack; named-pipe IPC; explorer/bulk edit and full DIM build live. The standalone hierarchy-aware Filter-by-Context resolver/editor, loader-specific shared-Scene-ID choices, and selected-loader ownership are smoke-accepted through TMBI-178; pack **0.1.21** remains schema 1 and broader graph/bone/vendor coverage remains under TMBI-157..160. ZIP/session/staging safety is complete through TMBI-143; **11/11 tests pass**. CompatibilityBase authoring is app-only; TMBI-181/182 completes the plugin's selectable read-only presentation; **TMBI-186/187/188 Done** (Scene ID editor window-state persistence, plugin-side base attention disabled, package-internal-only Scene ID gate). **Live DIM install is last**.  
**Platform / host:** **Option C — standalone processing/packaging app + Daz review/edit plugin.** The plugin connects over a Windows named pipe. Option A (standalone-only review) is a fallback and out of scope now; Option B (move the full pipeline into Daz) is a pivot contingency.  
**Product:** Create Smart Content metadata (and eventually DIM-installable packages) for vendor content that ships without CMS metadata (e.g. Renderosity, RenderHub).  
**Repo layout:** Injector = `injector/`; Metadata Browser = root `plugin/` / `docs/` / `releases/` (Architecture §0.2).

**Authoritative docs (under `injector/`):** `docs/HANDOFF.md` · `docs/DesignContract.md` · `docs/Architecture.md` · `docs/METADATA_MODEL.md` · `docs/INFERENCE_RULE_PACK.md` · `docs/MasterPrompt.md` · `docs/PLUGIN_LIFETIME.md` · `docs/TMBI-project-tracker.yaml`

**Reference code:**

| Project | Path | Role |
|---------|------|------|
| CDDS (DIM Creator) | `C:\Users\swallace\Projects\CDDS` | Proven Support / Manifest / Supplement / zip emission |
| TurboMetaBot Metadata Browser | This monorepo — root `plugin/` + root `docs/` | Proven CMS consumption (category scan, figure filter, AssetMgr bind) |

---

## 1. Product definition

| Item | Value |
|------|--------|
| **User-facing name** | TurboMetaBot Injector |
| **Host** | **Option C:** standalone worker owns files/inference/package; Daz plugin owns metadata review/edit GUI and live installed-metadata lookup |
| **Stack** | C++ / Qt 6.10.3 Widgets app + Daz SDK plugin; shared contract library at `injector/shared/` |
| **IPC** | Windows named pipe, length-prefixed JSON (`QLocalServer` ↔ `QLocalSocket`) |
| **Monorepo path** | `injector/` in `turbocontent-pose-browser` (separate product tree from the Browser) |
| **Primary inputs** | One or more content zip files |
| **Primary outputs (now)** | Persistent DIM zip under `Documents/TurboMetaBot Injector/Packages`, with root `Manifest.dsx`, `Supplement.dsx`, and `Content/` including Support triad |
| **Primary outputs (later)** | Live DIM install and Browser/CMS acceptance workflow |
| **CMS write path (v1)** | Indirect — metadata lands in CMS when the user installs via DIM / Support import |
| **Consumer proof** | After install, assets pass TurboMetaBot Browser inclusion gates (see success criteria) |

---

## 2. Objectives

Deliver a **zip-driven** workflow that:

- Accepts one zip or a batch of zips from vendors that do not ship Smart Content metadata
- Extracts packages, inventories files, and reads any existing metadata / clues
- Infers appropriate Smart Content fields (content type, categories, compatibility, product identity)
- Requires the user to **verify** proposals and resolve unknowns before packaging *(TMBI-50: soft attention gate with audited skips)*
- Emits packages whose **shape matches working CDDS output** and whose **CMS result is usable by TurboMetaBot Metadata Browser**

Injector **authors** metadata; CDDS is the packaging template; the Browser is the acceptance consumer.

---

## 3. In scope (v1 definition)

### Standalone intake / processing experience

- [x] Minimal UI: select one or more zip files and output location *(single-zip Open + `--ingest-zip` today; batch UX later)*
- [x] Collect package artifacts: source store/vendor, product ID/SKU, product name, author(s), package image *(TMBI-21 Done; last-run restore; GlobalID TMBI-7; ProductStoreIDX omitted)*
- [x] Extract each zip into an isolated working directory; normalize to a `Content/`-rooted library tree
- [x] Perform **all** copies, moves, renames, staging, compression, and cleanup outside Daz *(full clean-stage DIM zip is live; bounded staged gzip is the next safety slice, TMBI-144; live DIM install remains last)*
- [x] **Build DIM package** action writes staged Content + Support + Manifest/Supplement + zip; review submission remains optional for iteration
- [x] Write Manifest/Supplement, stage Content, and DIM package zip (TMBI-63/66); optional staged DUF/DSF gzip
- [ ] Live DIM install + Browser acceptance *(TMBI-68 — last)*
- [x] Explicit **Save** of edits to the standalone draft; **closing the plugin window submits** the review *(TMBI-50 attention prompt in code; Studio exit does not submit)*
- [x] Inventory files; classify Smart Content **Assets** vs excluded support/technical files
- [x] Detect existing Support / DIM metadata when present
- [x] Infer initial per-DUF metadata with confidence/provenance
- [x] Parse DUF-instantiated DSF/node relationships and parent/bone hierarchy into reviewable load-graph evidence for the canonical cases; broader graph/bone/vendor variants remain TMBI-157/158
- [x] Load inference criteria from the shipped **`config/inference/` YAML rule pack** (`docs/INFERENCE_RULE_PACK.md`); no hardcoded criteria, no GUI editor in MVP
- [x] Build product-level `Supplement.dsx` from intake artifacts and the confirmed draft; `DimPackager` emits it in the persistent full DIM zip
- [x] Pair each candidate asset with its staged thumbnail sidecar (or mark "no image") and expose absolute paths in the draft
- [x] Expose pending package sessions to the plugin and show processing/review/package status *(sessions + draft; packaging status push not wired)*

### Daz plugin review experience

- [x] Plugin connects to an already-running standalone app
- [x] Select/open a pending package session and receive its inventory + inferred draft *(auto-loads latest session)*
- [x] **Browser-style thumbnail gallery** of package assets rendered from staged sidecar images (`<preset>.duf.png` / `.tip.png` / `.jpg`) — required to validate inference choices visually *(Studio smoke PASS 2026-08-06)*
- [x] **Explorer + multi-select bulk edit** (tile+list, Content/ folder tree, sticky select, dirty-field Save) — DesignContract §1.1 / TMBI-93+ *(Studio smoke PASS)*
- [x] Metadata detail panel beside the gallery (ContentType, categories, compatibility, confidence/provenance; tags still open)
- [x] Primary GUI: resolve unknowns and low-confidence proposals (TMBI-50) — **Studio smoke PASS 2026-08-07** (Urban Pop clean submit); YAML pack = **TMBI-91 Done**
- [ ] Query live Daz installed metadata for existing products / CompatibilityBase targets (addon packs)
- [ ] Use scene selection / AssetMgr for Scene URI and node→base evidence when needed
- [x] Bulk-assign categories and compatibility paths *(TMBI-96)*
- [x] Replace the flat App Scene ID pair confirm with the authoritative standalone hierarchy-aware context mapping workspace: show DUF → objects → DSF/node Scene IDs; create/edit/delete associations; optional candidate promotion; explicit None; valid empty confirmation; distinct loader choices and exact ownership when Scene IDs are shared *(smoke-accepted through TMBI-178; broader TMBI-157..160 scope remains)*. The gate fires only on **package-internal** DSF refs (TMBI-188); the editor persists its window state (TMBI-186)
- [ ] Preview draft Support/Manifest data without writing package files in Daz
- [x] Explicit **Save** of edits (no autosave); **closing the plugin window submits** the review *(TMBI-50 attention prompt in code; Studio exit does not submit)*

### Packaging (CDDS-aligned)

- [x] Support file at `Content/Runtime/Support/<identity>.dsx` (`ContentDBInstall VERSION="1.0"`) — **active validation path**
- [x] Companion `Content/Runtime/Support/<identity>.dsa` that queues `queueDBMetaFile` (CDDS import-trigger convention)
- [x] Optional Support preview image `.jpg` when present / generated *(TMBI-21 product image → Runtime/Support/<stem>.jpg; optional for end user)*
- [x] Stage `package-root/{Manifest.dsx, Supplement.dsx, Content/...}` then zip — **Build DIM package** (TMBI-63/129 trusted; optional staged gzip)
- [x] `Manifest.dsx` / `Supplement.dsx` writers with full Content stage
- [ ] Live DIM install + Browser acceptance (TMBI-68 — **last**)

### Metadata quality (Browser-aligned)

- [ ] Every browseable asset gets one or more **`/Default/...`-style category paths** that import into categories under Browser’s `Default` root
- [ ] CompatibilityBase (define) and/or Compatibilities (reference) sufficient for figure-filter use cases the operator declares — including product-scoped bases on hair/wardrobe/props and sibling mat assignment (see `docs/METADATA_MODEL.md`)
- [x] ObjectCompatibility (Scene ID → REF) authored per confirmed user-facing context root so selecting that object drives Filter by Context; never derive association count from package DSF count *(writer fixtures and Elegant Bedroom smoke accepted)*
- [x] Canonical cases covered: independent wardrobe pieces + no outfit-preset identity; one composite root + no child identities; operator-promoted independent child
- [x] Product identity (name, artists, GlobalID, token/store strategy) so CMS `product` rows support Browser Product/Artist/date sorts *(TMBI-7 locked; ProductStoreIDX deferred)*
- [ ] Paths consistent across Support Asset values, Manifest `Content/...` entries, and post-install `content.file_and_path` / AssetMgr bind

---

## 4. Out of scope (v1)

- Direct PostgreSQL / live CMS writes
- Cloning CDDS WinForms UX, string-concat XML writers, MD5 GlobalID scheme, or Poser conversion pipelines wholesale
- Package split / multi-part DIM archives (unless later scoped)
- Full Content DB Editor parity outside package CompatibilityBase / Scene ID authoring; **full control over package bases and associations is in scope**
- Replacing Metadata Browser gallery/query UX
- DAZ Store publishing / account integration
- Full extraction/inference/packaging pipeline inside Daz (Option B remains a pivot contingency only)
- Pure standalone with **no** installed-metadata lookup (Option A) — fallback only; **out of scope for current delivery**
- Live/destructive CMS **writes** (read-only lookup through the Daz review plugin is **in scope**)
- **User-facing inference rules GUI editor** (post-MVP). **In MVP:** ship **`config/inference/`** YAML pack (`docs/INFERENCE_RULE_PACK.md`); user-editable plain text; criteria not hardcoded. Same files are the future GUI’s backing store.

---

## 4.1 Host determination (locked)

**Decision (refined 2026-08-05):** Ship **Option C** as two cooperating processes: a standalone worker/packager plus a Daz metadata review plugin. The plugin initiates the connection to a running standalone app. Option A means moving review into a standalone GUI (fallback, out of scope). Option B means moving the heavy pipeline into Daz (pivot contingency).

**Why this split:** File extraction, scanning, copies, staging, and compression are poor fits for Studio’s process/UI thread. Metadata review benefits from being inside Daz because the operator can query installed products and scene objects while correcting the standalone’s assumptions.

### Needs vs live Daz / CMS

| Function | Standalone app | Daz plugin |
|----------|----------------|------------|
| File operations / extraction / compression | **Owns** | Never |
| Package artifact intake | **Owns (minimal GUI)** | May edit metadata copy during review |
| Initial DUF/DSF inference | **Owns** parsing/load-graph proposal and the authoritative hierarchy/base/mapping editor (`InferenceEngine` + shared resolver + `SceneIdEditorDialog`) | Displays the resulting per-asset metadata; does not duplicate Scene ID mapping CRUD |
| Metadata review/edit GUI | Status only | **Owns** |
| Installed-product / Compatibility lookup | Supplies inferred draft only | **Owns via live Daz** |
| Scene selection / AssetMgr evidence | No | **Owns** |
| Final DSX/Manifest/Supplement writes | **Owns** | Never |
| DIM package creation | **Owns after review** | Never |
| CMS writes | Never | Never |

Sibling **Metadata Browser** remains the separate end-user gallery/filter product.

### Option C — Standalone worker + Daz review plugin (**chosen**)

Standalone does intake/extract/infer/emit. Plugin connects, provides the review GUI and live Daz context, then returns confirmed edits.

**Pros:** Heavy work stays out of Daz; review happens where installed products and scene nodes are visible; one clear authoring GUI; batch processing remains practical.  
**Cons:** Requires both processes for normal review; IPC/session/versioning complexity; plugin and standalone releases must remain compatible.

**Connection target:** versioned length-prefixed JSON over a **Windows named pipe** (`QLocalServer` ↔ `QLocalSocket`). The plugin is the client; standalone is the local session server. Data crossing the boundary is inventory + metadata only, never package payloads.

### Process split (standalone vs Daz review plugin)

Authoritative detail: `docs/Architecture.md` §0.

| Standalone Injector app | Daz Injector plugin |
|-------------------------|---------------------|
| Intake artifacts + all filesystem operations | Connect/open package session |
| Initial inference + draft/load-graph model; **authoritative Package Bases / Context Mapping editor** | **Full ordinary asset-metadata review/edit GUI**; no Scene ID mapping editor |
| Thumbnail sidecar pairing + paths in draft | Renders those images read-only as review evidence |
| Supplement + Support/Manifest/DIM emit | Live installed-product / compat / Scene URI evidence |
| Build DIM package from confirmed draft | Close window = submit confirmed edits; explicit Save |
| Local named-pipe session server (`QLocalServer`) | Named-pipe IPC client (`QLocalSocket`) |

**Not the plugin:** TurboMetaBot Metadata Browser stays a separate end-user product (gallery / figure filter after install).

### Option A — Standalone only (**fallback; out of scope now**)

Standalone would also host the full metadata review/edit GUI. Installed metadata would require direct CMS/disk querying or manual entry outside Daz.

**Pros:** One process; no IPC/plugin compatibility; matches CDDS.  
**Cons:** Review loses live scene/AssetMgr context; duplicates Daz-facing UI outside Daz. Use only if plugin review proves impractical and we explicitly re-scope.

### Option B — Daz Studio plugin (**pivot contingency**)

Full Injector UI/pipeline inside Studio.

**Pros:** Best live AssetMgr/CMS/Scene ID access; same channel as Browser.  
**Cons:** Heavy extraction/scanning/compression inside Studio; SDK matrix; weak batch UX; UI-freeze risk. **Pivot here only if the two-process session model is untenable.**

### Comparison

| Criterion | A Standalone only | B Plugin | C Hybrid (**chosen**) |
|-----------|-------------------|----------|------------------------|
| Match CDDS / no CMS writes | Best | OK | Best |
| Batch zip authoring | Best | Weak | Best |
| Addon pack → existing CompatibilityBase | CMS/disk/manual | Best | **Lookup via review plugin; author/confirm in app** |
| Live Scene ID / AssetMgr | None | Best | **Best in plugin** |
| SDK / version risk | Low | High | Medium |
| Time-to-first-ship | Fastest | Slowest | Medium |
| Current delivery scope | Fallback only | Contingency | **In scope** |

### Decision criteria (filled)

| Criterion | Weight | Outcome |
|-----------|--------|---------|
| Tooling / SDK cost | High | Standalone core — avoid Studio SDK unless pivoting to B |
| Installed-base lookup for addon packs | **Required** | Daz plugin owns live lookup during review |
| Batch UX (many vendor zips) | High | Standalone packaging host |
| Distribution | High | Desktop app + review plugin; Browser stays separate |
| Sibling Browser relationship | Medium | Injector plugin may reuse lookup patterns; Browser remains consumer after install |
| Pivot trigger | — | Move to A if plugin review fails; move to B if IPC/session split fails |

## 5. Success criteria

For a typical vendor zip lacking Smart Content metadata:

1. Operator selects the zip(s) and enters package artifacts in the standalone app; it extracts/inventories under normalized `Content/`
2. Standalone proposes content types/categories independently and builds DUF load-graph/context-root compatibility evidence
3. Operator invokes the Daz plugin to review ordinary asset metadata; CompatibilityBase ↔ Scene ID mapping authoring remains exclusively in the standalone app, while the plugin displays the confirmed base as selectable/copyable read-only text
4. Plugin submits confirmed metadata; standalone writes the complete DIM zip. Live install remains last.
5. After DIM install + metadata import, for each intended browseable asset:
   - Appears under the expected **Default** category tree in TurboMetaBot Metadata Browser (category membership + `user_facing` / installed / not hidden)
   - With figure filter on, appears for declared compatibility bases and not for undeclared ones (when compat was required)
   - Selecting each declared context root resolves to its authored base and compatible assets; outfit presets and composite children do not create unwanted context identities
   - AssetMgr resolves the CMS `file_and_path` to a gallery tile
   - Product / artist / date sort modes have usable metadata when those fields were authored

---

## 6. Dependencies & references

- **CDDS** — `src/CDDS/DIM_Creator/Form1.cs` (Support/Manifest/Supplement writers), `src/DCPUtilities/` (`CanAdd`, GlobalID helpers, Manifest/Metadata fixers)
- **TurboMetaBot Metadata Browser** — `plugin/TurboMetaBotGallery/tcpcmsdatabasequery.cpp` (inclusion filters), gallery/figure-filter bind path; `docs/CMS_DATABASE_SCHEMA.md`
- Metadata layers & CMS mapping: `docs/METADATA_MODEL.md`
- Product law: `docs/DesignContract.md`
- Official DIM / metadata docs: Package Manifest, Package Supplement, Metadata Support File (`ContentDBInstall`)
