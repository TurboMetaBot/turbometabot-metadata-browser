TurboMetaBot Injector — Architecture
========================================

> **As-built truth (2026-08-13):** Pipeline live through layout normalization, two-phase inference, the hierarchy-aware standalone Scene ID editor, IPC/gallery/review, and trusted clean-stage DIM build. Pack **0.1.21** is the schema-1 classification pack; exact loader/node/parent evidence, loader-specific shared-Scene-ID choices, selected-loader ownership, and context-root resolution are implemented in the shared model/resolver and accepted through TMBI-178. The Scene ID gate fires only on **package-internal** DSF references (TMBI-188), the Scene ID editor persists its window state (TMBI-186), and the plugin never raises missing-CompatibilityBase attention (`compatibility_base_attention_enabled: false`, TMBI-187). ZIP resource limits, session cleanup (**TMBI-141**, extended **TMBI-184** single-session + orphan sweep), persistent artifact publication, and clean staging are complete; the full suite is **11/11**. ContentType remains independent. Live install remains TMBI-68 last.

0) Process boundary (standalone worker vs Daz review plugin)
------------------------------------------------------------

Two processes, one product:

- The **standalone app** performs all filesystem-heavy work, initial inference, and final package emission. It has only a small intake/status UI.
- The **Daz plugin** is the primary metadata review/edit GUI. When invoked, it connects to the already-running standalone app, receives the draft package model, enriches it with live Daz metadata, and sends confirmed edits back.
- TurboMetaBot Metadata Browser remains the separate end-user gallery/filter product. The Injector plugin may reuse proven concepts/code, but it is not the Browser.

```mermaid
flowchart LR
  subgraph standalone [Standalone Injector app]
    Intake[Minimal intake/status UI]
    Files[Extract + layout normalize + inventory]
    Infer[Initial inference]
    Draft[Draft package metadata model]
    Server[Session/IPC server]
    Writers[Final DSX writers + DimPackager]
    Intake --> Files --> Infer --> Draft --> Server
    Server --> Writers
  end
  subgraph daz [Daz Studio]
    Plugin[Injector Review plugin]
    Review[Metadata review/edit GUI]
    Live[AssetMgr + CMS + Scene URI]
    Plugin --> Review
    Plugin --> Live
  end
  Plugin -->|"connects; requests draft"| Server
  Server -->|"draft model + files/status"| Plugin
  Plugin -->|"confirmed metadata edits"| Server
  Writers --> DIM[DIM zip]
```

0.1) Implementation stack and deployment (locked 2026-08-05)
------------------------------------------------------------

| Decision | Value |
|----------|-------|
| **Standalone app** | C++ / **Qt 6.10.3** Widgets executable (`Qt6::Core/Gui/Widgets/Network/Xml`). Does **not** link `dzcore` |
| **Review plugin** | C++ Daz plugin against the **Daz Studio 6.25+ BETA SDK**, same Qt 6.10.3; must add `Qt6::Network` to its link list |
| **Repo / distribution** | **TurboMetaBot monorepo** (`turbocontent-pose-browser`): Injector lives under `injector/`; Browser stays under root `plugin/` / `docs/` / `releases/`. Same toolchain and distribution family; **separate product trees and release artifacts** |
| **Shared code** | `injector/shared/` — `MetadataModel` + IPC envelope compiled **once** and linked by `injector/app` and `injector/plugin` |
| **XML** | `QDomDocument` (`Qt6::Xml`) — satisfies the §4 "real DOM writer with full escaping" rule |
| **JSON** | `QJsonDocument` |
| **Zip / YAML** | **miniz** (Unlicense) under `third_party/miniz/`; **yaml-cpp 0.8.0** (MIT) under `third_party/yaml-cpp/` — both vendored, offline configure |

**Deployment note (verified 2026-08-05):** Daz Studio 6 ships a complete Qt 6.10.3.0 runtime next to `DAZStudio6.exe`, including `Qt6Network.dll`, `Qt6Xml.dll`, `platforms/qwindows.dll`, and `imageformats/qjpeg.dll`. A Qt Widgets app deployed into that directory can therefore run on Studio's own Qt with **no Qt redistribution**, at the cost of requiring elevation to install and coupling to the Studio install. **Current interim:** self-contained `windeployqt` beside the exe (`../scripts/build-injector.bat`). Long-term Studio-dir vs self-contained remains an open product decision (TMBI-85).

0.2) Monorepo layout (locked 2026-08-05)
----------------------------------------

Two products, one Git repo, **no shared colliding paths**:

```
turbocontent-pose-browser/
  plugin/                 Metadata Browser Daz plugin (unchanged)
  docs/                   Browser docs + shared CMS / DAZ Script reference
  scripts/                Browser build scripts
  releases/               Browser release packages
  reference/              Daz Studio SDK (shared by both products' builds)
  resources/

  injector/               Injector product root (this product)
    README.md
    app/                  Standalone Qt Widgets executable
    plugin/               Injector review Daz plugin (not the Browser)
    shared/               Contract library linked by app + plugin
    config/inference/     Default YAML rule pack
    docs/                 Injector-only product law / architecture / tracker
    scripts/              Injector helpers
```

**Hard rules:**

- Never place Injector sources or Injector-named docs under root `plugin/`, root `docs/`, or `releases/`.
- Root `docs/Architecture.md` (etc.) belong to the **Browser**. Injector equivalents are only under `injector/docs/`.
- Shared research that both products need (CMS schema, DAZ Script errata/widgets) lives at **root** `docs/`. Injector docs link to `../docs/…` instead of duplicating those files.
- Browser and Injector ship as **separate** release zips / installers from the same repo.

Paths in Injector docs that say `docs/…` or `config/inference/` are relative to **`injector/`**, not the repo root.

### Standalone Injector app — owns

| Function | Notes |
|----------|--------|
| Minimal intake/status UI | Select zip(s), collect package artifacts, show progress/errors, wait for plugin review, expose **Build DIM package** (+ optional gzip plain DUF/DSF) |
| Package artifacts | Store/vendor, product ID/SKU, product name, author(s), package image, output location |
| Zip intake / batch queue | Creates one processing session per package (today: **one retained session** — `sess-0001`; TMBI-22 queue still backlog) |
| **All file operations** | Extract, copy, move, rename, normalize, stage, compress, cleanup |
| Read in-package Support / Manifest / Supplement | MetadataReader |
| DUF/DSF parse + **InferenceEngine** | Owns initial inference; parses DUF-instantiated nodes and parent hierarchy to propose context roots, bases, and Scene ID mappings independently from ContentType |
| **Scene ID mapping editor** | Standalone-only authoritative hierarchy/evidence editor; candidate promotion, REF changes, add/remove, explicit None, empty confirmation, and verified-set acceptance. Gates only on **package-internal** DSF references (TMBI-188); window state persisted via `scene_id_editor/geometry` (TMBI-186) |
| Initial `Supplement.dsx` | Built from product-level intake artifacts (`ProductName`, install types/tags); per-DUF metadata is **not** Supplement data |
| Draft metadata model | Serialized and exposed to the plugin; may also render a draft Support DSX preview |
| Session/IPC server | Standalone is already running; plugin initiates connection and selects/opens a pending package session |
| Apply confirmed plugin edits | Validate returned model and mark review complete |
| Final emit (now) | Stage Content + Support triad + Manifest/Supplement → persistent DIM zip under `Documents/TurboMetaBot Injector/Packages`; optional gzip plain `.duf`/`.dsf` in staged tree only |
| Final emit (later) | Live DIM install + Browser acceptance (TMBI-68) |
| Dry-run, audit log, working dirs | AppController |

### Daz Injector plugin — owns

| Function | Notes |
|----------|--------|
| Connect to standalone | Plugin initiates connection to a running standalone session |
| Select/open pending package | Receives draft metadata and package inventory; no extraction inside Daz |
| **Primary ordinary metadata review/edit GUI** | Per-asset ContentType, categories, tags/userwords, Compatibilities, and product metadata. CompatibilityBase/Scene ID authoring remains standalone-only; the approved TMBI-181/182 target displays CompatibilityBase as selectable/copyable read-only text outside plugin edit chrome. |
| **Thumbnail gallery** | Browser-style tiled grid of the package's assets rendered from **staged package thumbnails** — required review evidence |
| Bulk-edit tools | Assign ContentType, categories, and ordinary Compatibility paths to selected assets and resolve unknowns; CompatibilityBase is never edited by the plugin and remains app-owned |
| Installed-product lookup | Query live Daz AssetMgr/CMS for existing products and CompatibilityBase paths (critical for addon material/morph/pose packs) |
| Scene selection lookup | `getAssetUri`, `getCompatibilityBaseForNodeUri`, `getCompatibilityBasePathForNode` |
| Review validation | Required fields, conflicts, exact base-path consistency, low-confidence items |
| Submit confirmed model | Sends edits/approvals back to standalone; standalone performs all writes and packaging |

### Explicitly not in the Daz plugin

- Zip extraction/compression, copies, moves, staging, package cleanup
- Bulk DUF/DSF scanning or initial package inference
- Support/Manifest/Supplement file writes or DIM packaging
- CMS **writes**
- Replacing the Metadata Browser product (Injector reuses its gallery *patterns*, not its CMS scan UX)
- Writing to the staging tree (thumbnail reads are **read-only**)

### Connection and session rules

- Standalone starts first and owns **at most one** package session and working directory (`sess-0001` under `%TEMP%\TurboMetaBotInjector\`; **TMBI-184**). New ingest replaces the prior session and sweeps crash orphans on startup/shutdown.
- **TMBI-171:** only one GUI Injector process may own the named pipe; a second launch exits with the owning PID.
- Plugin connects to the running standalone app; standalone does not automate or launch Daz.
- IPC carries **structured metadata and commands**, never extracted package payloads. **Thumbnails cross as absolute local file paths**, not image bytes; the plugin opens them read-only from the staging tree (both processes are on the same machine).
- Plugin edits a versioned draft; submission includes the draft revision to reject stale writes.
- Standalone remains authoritative for filesystem state and the verified Scene ID mapping set; the plugin owns confirmation of ordinary asset metadata edits.
- If the plugin disconnects, the standalone preserves the draft/session and performs no final packaging until review is submitted.

### Review → package handoff (operator flow)

1. Operator edits metadata in the plugin; edits commit only when **Save** is pressed (no autosave).
2. Closing the plugin window **submits** the review for that session (Studio exit does not). Attention uses unresolved hierarchy context-root evidence (with a legacy fallback only for drafts lacking hierarchy data), while preserving conflicts, category checks, ObjectCompat review, and the audited **Exit Anyway** / **Review** soft gate.
3. Operator returns to the standalone app and presses **Build DIM package** (optional: gzip uncompressed DUF/DSF in the staged tree).
4. Standalone stages Content + Support triad + Manifest/Supplement and publishes the DIM zip outside the temporary session tree. The interim default is `Documents/TurboMetaBot Injector/Packages`; TMBI-20 adds operator-selected output. Live install remains TMBI-68.

**Hard rule:** Packaging never mutates the extract working copy. Live DIM install remains last (TMBI-68).

**IPC contract (transport locked 2026-08-05):** versioned JSON over a **Windows named pipe** — `QLocalServer` in the standalone app, `QLocalSocket` in the plugin, both from `Qt6::Network`. Each message is a JSON document behind a 4-byte little-endian length prefix. Minimum operations: list sessions, open session, fetch draft, save working edits, submit review, query packaging status, cancel.

**Why a pipe, not a port:** a named pipe binds no TCP port and is ACL-scoped to the current user (`QLocalServer::UserAccessOption`), which satisfies "local-process scoped; no network exposure" without a bearer-token layer. A loopback HTTP port would be reachable by any other local process — including a web page issuing requests at `127.0.0.1` — to an endpoint that can trigger packaging. The connection is persistent and duplex, so packaging status is **pushed** rather than polled.

The envelope version, handshake, reconnect, and stale-revision semantics remain open.

### A. `AppController`

**Responsibility:** Orchestrates standalone work: intake artifacts/zips, extract, inventory, read metadata, infer, publish the draft session, wait for plugin review, then emit outputs.

**Owns:**

-   lifecycle (`init → select zips → per-package pipeline → report`)

-   session config (working root, dry-run flag, output directory)

-   job state (progress, cancel, per-package status, errors)

**Hard rule:** `AppController` is the only place that triggers Support DSX write and DIM packaging.

* * * * *

### B. `ZipIntake`

**Responsibility:** Accept one or more zip paths; enqueue packages for processing.

**Provides:**

-   package list / queue identity

-   display name hints from zip filename

* * * * *

### C. `Extractor`

**Responsibility:** Unpack each zip into an isolated working directory. Does **not** infer or rearrange hierarchy.

**Provides:**

-   working folder path (`…/extract/`)

-   extraction errors

* * * * *

### C2. `LayoutNormalizer` (InferenceEngine package-level `layout` stage)

**Responsibility:** After extract, apply `config/inference/layout.yaml` rules to physically rearrange the tree into a DIM-shaped `Content/` root (aliases such as `My Library` → `Content`; bare `People`/`Runtime`/`data` moved under `Content/`; single vendor wrappers unwrapped).

**Provides:**

-   absolute `Content/` path

-   move log + layout warnings (conflicts left in place; sidecar junk left beside `Content/`)

**Hard rules:** Inventory and writers consume only the normalized `Content/` tree. Extractor never owns path inference.

* * * * *

### D. `Inventory`

**Responsibility:** Walk the **normalized** `Content/` root; classify user-facing vs support/non-user-facing files; pair assets with their thumbnail sidecars.

**Provides:**

-   relative paths for each file (library-relative under `Content/`)

-   extension / preliminary asset kind

-   **thumbnail pairing:** for each candidate asset, the sidecar image staged beside it (`<preset>.duf.png`, `.tip.png`, `.jpg`), or an explicit "none found" marker so review can flag assets with no visual evidence

* * * * *

### E. `MetadataReader`

**Responsibility:** Detect and parse existing metadata in the package.

**Reads (when present):**

-   Support `ContentDBInstall` `.dsx` under `Runtime/Support/`

-   DIM `Manifest.dsx` / `Supplement.dsx`

-   optional cheap asset-internal hints (e.g. DUF type strings)

**Provides:** structured existing product/asset metadata for the inference trust stack.

* * * * *

### E2. `DazMetadataServices` (plugin)

**Responsibility:** During review, query the running Daz instance for installed products, CompatibilityBase paths, AssetMgr resolution, and Scene URI data that cannot be inferred reliably from the package alone.

**Scope of CMS use (narrow, by design):** the plugin does **not** read CMS to display the package — the gallery and all metadata fields come from the standalone's inference draft. CMS/AssetMgr reads exist for one job: **resolving CompatibilityBase paths that cannot be inferred from the package**, chiefly addon material/morph/pose packs whose target lives in an already-installed product. Secondary use: confirming Scene URI / node→base evidence.

**Sources:** AssetMgr / CMS read APIs available in Daz, `getAssetUri`, node→base APIs, and existing installed metadata visible to Studio.

**Prior art:** the Metadata Browser's compat-base resolution (`tcpfigurefilter`, `tcpcmsdatabasequery` figure-filter SQL) is the closest working implementation of this lookup and **is** worth reusing here — unlike its gallery/thumbnail data path, which cannot serve uninstalled packages (§G). Prefer SDK AssetMgr read APIs over raw SQL where they suffice.

**Provides:** installed-base candidates and live Scene ID evidence directly to the plugin ReviewUi; confirmed selections are returned as ordinary metadata edits in the submitted model.

**Hard rules:** no CMS writes; no extraction or package scanning; CMS is never the source of the package's displayed metadata; the plugin does not send Daz database handles or install-local RecIDs to the standalone model—send canonical path strings and provenance.

* * * * *

### E3. `SessionServer` (standalone) / `SessionClient` (plugin)

**Responsibility:** Versioned local IPC for the review handoff over a named pipe (see §0 connection rules).

**Server owns:** pending package sessions, draft revisions, explicitly saved plugin edits, review state, and packaging status.

**Client owns:** connect/reconnect, fetch draft/inventory, save edits, submit confirmed revision, and display processing/package status.

**Thumbnails:** the draft carries **absolute local paths** to staged sidecar images. Image bytes never cross IPC; the plugin reads those files read-only.

**Hard rules:** plugin initiates connection; metadata JSON only (not extracted payloads); stale revision submissions are rejected; final packaging requires a confirmed revision.

* * * * *

### F. `InferenceEngine` (standalone only)

**Responsibility:** Propose Smart Content fields per asset and product-level identity, with confidence levels and provenance per proposed value. Lives **only** in the standalone app — the Daz plugin reviews/overrides proposals; it does not run inference.

**Model:** Multi-signal feature set → proposal object (not single-key lookup).

-   **Many → one:** combine DUF fields (e.g. `asset_info.type` + `studio/material/uber_iray`) into one ContentType
-   **One / many → many:** emit `Categories[]` and `Compatibilities[]` (assets routinely have several of each)
-   **Define vs reference:** `CompatibilityBase?` only on user-facing context targets; `Compatibilities[]` references stock figures, package bases, and/or installed bases
-   **Scene ID:** propose product-level `ObjectCompatibilities[]` from DUF-instantiated scene roots and exact DSF/node asset URIs—not package-wide mesh counts
-   Trust order and seed tables: `docs/DesignContract.md` §2 · `docs/INFERENCE_MATRIX.md` · Compatibility / Scene ID laws: `docs/METADATA_MODEL.md`

**Rule pack:**

- Criteria are **not hardcoded**. Engine loads `config/inference/` (YAML pack).
- **Schema law:** `docs/INFERENCE_RULE_PACK.md` (`schema_version: 1`)
- **Seed / evidence:** `docs/INFERENCE_MATRIX.md`
- **MVP:** user-editable plain-text pack; **no GUI editor**. Post-MVP GUI uses the same files.
- Plugin never owns or edits the rule pack; it only sees proposal outcomes (+ provenance).

**Pack files:** `pack.yaml`, `layout.yaml`, `exclusions.yaml`, `content_type.yaml`, `categories.yaml`, `compatibility.yaml`, `scene_id.yaml` — pipeline order and matcher/emit vocabulary in the schema doc. Package-level `layout` runs before per-asset stages.

**Current two-phase evaluation (pack 0.1.20 plus hierarchy resolver/editor):**

1. `runInferenceThroughCompat` — exclusions → content_type → compatibility (+ sibling/wearables/parent/cross-figure) → parse DUF scene-node evidence and propose hierarchy-aware context roots/pairs  
2. GUI: `SceneIdEditorDialog` exposes loader hierarchy, every geometry candidate, explicit overrides/None, add/remove, and verified REFs. Headless CLI auto-confirms only safe unambiguous roots and exits `2` with `review_required` otherwise.  
3. `runInferenceAfterSceneGate` — categories + hierarchical Iray mat fan-out → stock ObjectCompats (preserve confirmed product pairs)  
`runInference()` runs both phases back-to-back (CLI / non-interactive).

This flow is current and smoke-accepted through TMBI-178. TMBI-157..160 remain open for broader graph/bone/vendor variants, richer schema/version negotiation, and completing the full target evidence contract; raw counts, ContentType, and flat stem correlation are not authoritative mapping inputs.

**Proposes:**

-   ContentType (usually singular), Categories[], CompatibilityBase?, Compatibilities[]
-   LoadGraphEvidence[] (DUF loaders, instantiated DSF/node Scene IDs, parent/bone relationships)
-   ContextRootProposal[] + ObjectCompatibilities[] (Scene ID ↔ CompatibilityBase REF)
-   product name, artists, store/token strategy for non-DAZ packs
-   package base registry entries (`/<ProductName>/<ItemStem>`) for review mint + sibling assign

**Hard rules:** ContentType does not decide compatibility identity. Never infer mapping cardinality from DUF or DSF counts alone. Independent roots get identities; orchestration presets get none; composite children normally share the main root context. Every base and mapping is fully operator-editable.


* * * * *

### G. `ReviewUi` (Daz plugin)

**Responsibility:** Primary authoring GUI. Connect to the running standalone app, load its draft metadata, let the operator verify/edit proposals using live Daz context and **package thumbnails**, and submit the confirmed model.

**As-built (2026-08-13):** Explorer gallery (tile+list, folder tree, sticky multi-select) + Input fields panel + one-field dirty Save → `save_edits` + userClose → `submit_review`. Shared `ReviewAttention` supplies red/yellow tile chrome, hierarchy-driven context-root reasons (legacy ContentType fallback only when hierarchy evidence is absent), soft Exit Anyway, and skip audit. Missing-CompatibilityBase attention is **disabled in the plugin** (`compatibility_base_attention_enabled: false`, TMBI-187) because base authorship happened at the app's Scene ID gate; only app-side surfaces that keep base policy may enable it. Selection is frozen while dirty; yellow marks the active parent workspace and green the locked field section. CompatibilityBase is deployed as selectable/copyable read-only text with no edit chrome or modal (TMBI-181/182).

**Presentation model (law 2026-08-08 — DesignContract §1.1):** explorer-like review UI — **tile view and list view**, folder tree under `Content/` children, multi-select with sticky selection, Select All/None/Invert on the visible set, **selection frozen while a dirty field is locked**, nested yellow/green mode chrome, and **dirty-field-only** bulk Save. Still not Browser CMS/`DzAssetItemModel`. Injector keeps the **metadata detail/edit panel**.

**Provides:**

- **Asset explorer** of package assets: tile + list modes; list columns include name, path, modified, created, size, DUF File Type, ContentType, CompatibilityBase, and attention/severity. DUF File Type sorting is deployed under TMBI-153 but awaits operator smoke.
- **Folder tree** (subfolders of `Content/`) filtering the gallery; optional include-subfolders
- **Multi-select** with obvious selection chrome; Select All / None / Invert (visible rows); sticky selection across folder changes; frozen while dirty field lock (Save/Discard/Cancel gate)
- **Mode chrome:** yellow outline on explorer (select) vs Input fields parent (editable field locked); green outline on the locked editable field section. CompatibilityBase is excluded by the TMBI-182 target.
- **Metadata detail panel** for the selected asset(s): editable ContentType, Categories[], Compatibilities[], tags/userwords and product fields; CompatibilityBase is confirmed in the app and transitions to selectable/copyable read-only display under TMBI-181; provenance + confidence remain visible
  - Multi-select display: Categories/Compatibilities = union (sorted); ContentType and read-only CompatibilityBase = blank when mixed
  - One field locked at a time; Save writes **only dirty fields** onto the frozen selection
- editable product + asset rows (including **multi** category and compatibility lists)
- connection/session status and pending package selector
- **Compatibility picker:** active-package bases first and source-separated from the installed CMS hierarchy; never show package bases from previous sessions (TMBI-164). It edits ordinary asset `Compatibilities[]`. The prior plugin CompatibilityBase picker is superseded by app-only authoring and TMBI-181 read-only display.
- unknown / low-confidence blockers (per field / per list item) — **TMBI-50:** shared `ReviewAttention` + tile chrome + soft submit skips
- explicit skip recording — **TMBI-50:** `submit_review.skips` + `[TMBI]` / `[TMBI App]` logs
- draft Support DSX / Manifest preview supplied by the standalone service
- Save working edits explicitly; submit confirmed review on window close over IPC

#### Thumbnails (constraint — do **not** reuse the Browser's data path)

The Browser gets tiles from `DzAssetItemModel` after resolving CMS-registered assets via `findAssetsForFile`. **Package assets under review are not installed and have no CMS rows**, so that path cannot render them.

| Concern | Injector plugin approach |
|---------|--------------------------|
| Image source | Sidecar images staged next to the preset (`<preset>.duf.png`, `.tip.png`, `.jpg`); paths supplied by the standalone in the draft |
| Model | Custom `QAbstractListModel` + item delegate — **not** `DzAssetItemModel` |
| Loading | Read image files directly, read-only; cache pixmaps per session |
| No sidecar image | Placeholder tile **plus** a "no visual evidence" flag raising that asset's review priority |

**Reusable from the Browser:** `QListView` IconMode grid configuration and tile sizing, gallery widget container/lifecycle patterns, multi-instance dialog registry, dialog chrome/splitter layout, diagnostics.  
**Not reusable:** CMS SQL discovery/sort/filter, figure-filter compat resolution, `findAssetsForFile` binding, `DzAssetItemModel` thumbnails.

**Why thumbnails are required, not decorative:** for many assets the rendered image is the only practical way an operator can confirm that an inferred ContentType, category, or compatibility is right. Reviewing filenames alone cannot validate the inference engine's choices.

**Hard rule:** Packaging is gated on a submitted, revision-matched review (or recorded skips). The plugin never writes package files and never writes into the staging tree.

* * * * *

### H. `SupportDsxWriter`

**Responsibility:** Emit `Runtime/Support/<Product>.dsx` (`ContentDBInstall`) from the confirmed `MetadataModel` — per-asset fields plus operator-confirmed context-root `ObjectCompatibilities` (Scene ID → `REF`), keeping base path strings identical across `CompatibilityBase`, `Compatibility`, and `REF`.

**As-built:** Implemented inside `app/DimPackager.*` (Support DSX path). Primary validation target for current testing.

**See:** `docs/METADATA_MODEL.md` §A.

* * * * *

### I. `DimPackager`

**Responsibility:** Stage a DIM-installable package (Manifest + Supplement + Content + zip). Optional gzip of plain `.duf`/`.dsf` in the staged Content tree (skip already-gzipped; extract tree untouched).

**As-built:** GUI **Build DIM package** / `--build-package` [`--gzip-assets`] stages under the owned session tree, then safely replaces `Documents/TurboMetaBot Injector/Packages/<CODE><SKU>-<idx>_<Name>.zip`; Manifest/Supplement remain at zip root. Live DIM = TMBI-68 last.

**See:** `docs/METADATA_MODEL.md` §B.

* * * * *

### J. `MetadataModel`

**Responsibility:** Versioned product + asset metadata serialized across IPC and shared by standalone inference/writers and plugin review.

2) Data flow
------------

```text
Standalone:
  IntakeArtifacts + ZipIntake
        → Extractor → LayoutNormalizer (layout.yaml) → Inventory → MetadataReader
              → InferenceEngine per-asset stages
              (content classification independently from compatibility;
               DUF load graph → hierarchy → context-root proposals)
        → standalone hierarchy-aware Scene ID editor (when context evidence exists)
        → verified mapping set + Draft MetadataModel + initial Supplement from product intake artifacts
        → SessionServer (waits for review)

Daz plugin (connects to standalone):
  Fetch draft (+ absolute thumbnail paths)
        → ReviewUi gallery + ordinary asset metadata editor + compatibility pickers
              ↔ DazMetadataServices (installed products / bases / Scene URI)
        → Save edits → close window = submit confirmed MetadataModel

Standalone (operator presses "Build DIM package"):
  Validate draft / review
        → Copy Content → optional gzip plain DUF/DSF (staged only)
        → Support DSX + DSA (+ optional JPG)
        → Manifest + Supplement + DimPackager zip
        → (last) live DIM install
```

3) Cross-cutting concerns
-------------------------

-   **Dry-run:** preview writers without committing output files
-   **Audit log:** inferred vs edited vs skipped vs written
-   **Working dirs:** one isolated tree per input zip
-   **Schema drift:** keep CMS mapping honest via `docs/CMS_DATABASE_SCHEMA.md` + probes after install validation
-   **Sibling browser:** injected packages should become queryable after DIM install

4) Non-goals (architecture)
---------------------------

-   Live PostgreSQL CMS writers (v1)
-   Replacing Metadata Browser gallery/query UX
-   Heavy file processing, initial inference, or DIM packaging inside Daz
-   Standalone-only metadata review UI as the product target
-   Full Injector pipeline inside Daz (Option B pivot means moving more responsibilities only if this split fails)

**Host (locked):** Option C — standalone worker + Daz review/edit plugin. See `docs/SOW.md` §4.1 and Architecture §0.

5) As-built map
---------------

*(Empty — fill when the first vertical slice ships.)*
