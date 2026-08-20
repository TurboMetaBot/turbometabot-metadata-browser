# Master prompt — TurboMetaBot Injector

You are assisting with **TurboMetaBot Injector**: a tool that creates/packages Smart Content metadata for vendor zips lacking CMS metadata.

**Canonical home:** `injector/` in the TurboMetaBot monorepo (`turbocontent-pose-browser`). Paths below are relative to `injector/` unless noted. The Metadata Browser owns root `plugin/` / `docs/` / `releases/` — do not overwrite those.

**Host (locked): Option C** — a standalone worker and a Daz review/edit plugin:

- **Standalone (`injector/app/`):** Qt 6.10.3 Widgets; minimal intake/status UI; package artifacts; all extraction/copy/move/staging/compression; inventory; **InferenceEngine** + **`config/inference/`** YAML rule pack (`docs/INFERENCE_RULE_PACK.md`; MVP user-editable; GUI editor post-MVP); initial Supplement data; final Support/Manifest/Supplement writers and DIM package; **named-pipe session server** (`QLocalServer`).
- **Daz plugin (`injector/plugin/`):** connects over **`QLocalSocket`**; primary ordinary-metadata review/edit GUI — explorer (tile+list), folder tree, multi-select bulk edit (DesignContract §1.1); thumbnails from staged sidecars by path (not Browser `DzAssetItemModel`); installed-product/CompatibilityBase lookup; Scene URI/AssetMgr evidence; closing the window submits confirmed edits. CompatibilityBase authoring is app-only; approved TMBI-181/182 replaces the plugin editor with selectable/copyable read-only text outside edit chrome.
- **Shared contract (`injector/shared/`):** one compiled `MetadataModel` + IPC envelope linked by app and plugin.

Do **not** move heavy file processing into Daz. Do **not** put the primary metadata review GUI in standalone. Metadata Browser remains a separate product (separate folder, separate release).

**Current state (2026-08-13):** Pack **0.1.21** remains the schema-1 classification rule pack, while the standalone parses DUF scene-node evidence, resolves hierarchy-aware context roots, and owns the authoritative Scene ID mapping editor. Candidate visibility, explicit overrides/None, verified-only emission, context-root attention, CLI ambiguity gating, active-package picker isolation, loader-specific shared-Scene-ID choices, and exact selected-loader ownership are smoke-accepted through **TMBI-178**; the full suite is **11/11**. **TMBI-153/155/172/177/179/181/182/183/184/186/187/188 Done** with operator smoke PASS where applicable — the plugin no longer judges base authorship (TMBI-187), the Scene ID gate fires only on package-internal DSF refs (TMBI-188), and the Scene ID editor persists its window state (TMBI-186). ZIP containment/resource limits, session cleanup (**TMBI-141**, **TMBI-184** single-session + orphan sweep), persistent artifact publication, and clean DIM staging are complete (TMBI-139..143). **Next coding backlog:** TMBI-144, TMBI-148/149, TMBI-147, TMBI-157..160. Live DIM + Browser acceptance (TMBI-68) remains last.

**Hard preferences:**
- Explicit Save only (no autosave) — dirty-field bulk Save onto frozen multi-selection (DesignContract §1.1)
- Plugin explorer laws in `DesignContract.md` §1.1 (tile+list, folder tree, sticky select, one-field lock, **selection frozen while dirty**, yellow parent / green editable-field chrome). CompatibilityBase is excluded from that edit model by the approved TMBI-181/182 target: its text stays selectable/copyable but cannot be edited or acquire edit chrome.
- User close = submit; Studio exit ≠ submit
- Review attention laws in `DesignContract.md` §0; criteria in `config/inference/review_attention.yaml` (TMBI-91)
- Intake fields restore from `%LOCALAPPDATA%\TurboMetaBot\Injector\intake.ini` (URL text only until Apply; zip never auto-loaded)
- Optional gzip of plain DUF/DSF touches the staged Content tree only — never the extract working copy
- Live DIM install is last — never pollute CMS with unverified metadata
- Tracker YAML: in-place StrReplace on a single `TMBI-NN:` block only
- Third-party identity: StoreID/ProductToken/GlobalID per `METADATA_MODEL.md` (TMBI-7); no ProductStoreIDX yet

**Start here:** `docs/HANDOFF.md` · **Scope:** `docs/SOW.md` · **Law:** `docs/DesignContract.md` · **Metadata:** `docs/METADATA_MODEL.md` · **Rule pack:** `docs/INFERENCE_RULE_PACK.md` · **Inference seed:** `docs/INFERENCE_MATRIX.md` · **Shape:** `docs/Architecture.md` (§0–§0.2) · **Plugin lifetime law:** `docs/PLUGIN_LIFETIME.md` (required before any `plugin/` work) · **Tracker:** `docs/TMBI-project-tracker.yaml` (edit one `TMBI-NN:` block in place; `check_tmbi_tracker.py` validates only — never rewrite via Python)

**Reference code (guidelines, not clone-targets):**

- Write: `C:\Users\swallace\Projects\CDDS` — Support / Manifest / Supplement / Support `.dsa` / `Content/` zip layout  
- Read (same monorepo): root `plugin/` + root `docs/CMS_DATABASE_SCHEMA.md` — CMS category scan, visibility flags, figure-filter compat, AssetMgr path bind  

---

## Product shape (non-negotiable)

- **Host:** **Option C** — standalone worker + Daz review/edit plugin. Plugin initiates connection over a Windows named pipe. See `docs/Architecture.md` §0–§0.2.
- **Stack:** C++ / Qt 6.10.3 for app and plugin; contract library under `injector/shared/`.
- **Input:** One or more content zip files.
- **Target pipeline:** standalone intake → extract → layout normalize → inventory → ContentType/category inference **independent from context identity** → parse DUF-instantiated nodes + parent hierarchy → propose context roots/bases/Scene ID mappings → operator fully reviews/edits them in the standalone Scene ID editor → plugin metadata Save + submit → Build DIM package → live install last. The hierarchy-aware gate is current; broader graph/bone/vendor variants and schema negotiation remain TMBI-157..160.
- **Outputs (CDDS-shaped):**
  - Zip root: `Manifest.dsx` + `Supplement.dsx` + `Content/` tree
  - Support triad: `Content/Runtime/Support/<identity>.dsx` + importer `.dsa` (`queueDBMetaFile`) + optional `.jpg`
  - Same `GlobalID` in Support and Manifest; Manifest `File` entries `TARGET="Content" ACTION="Install" VALUE="Content/..."`
- **CMS:** Populated on DIM install + Support import. **No live PostgreSQL writes in v1.**
- **Success:** After install, assets pass **TurboMetaBot Browser** gates (Default categories, visibility, path bind, optional figure-filter compat) — not merely “files on disk.”
- **Not this product:** Browsing/sorting installed CMS metadata (Metadata Browser).

---

## Hard constraints (summary)

1. User confirmation gates packaging — inference proposes; operator verifies.
2. Inference is multi-signal (many→one and many→many): not a single DUF field → single category map. Categories and Compatibilities are lists. Runtime rules: `docs/INFERENCE_RULE_PACK.md` / `config/inference/`. Seed tables: `docs/INFERENCE_MATRIX.md`.
3. Match CDDS **emission shape**; do **not** copy CDDS brittle string-XML, order-dependent parsers, or DAZ-SKU GlobalID heuristics for third-party packs — use `QDomDocument` / a real XML writer.
4. Prefer `/Default/...` categories for every browseable asset (Browser tree root is `Default`).
5. Author **CompatibilityBase** only for independently useful **Filter-by-Context roots**; ContentType and DSF presence are evidence, not the decision. Whole-outfit orchestration presets define no new base; composite child geometries normally share the main root context.
6. Author `ObjectCompatibility` from the exact Scene ID of each confirmed context root to its CompatibilityBase `REF`. Parse DUF → instantiated DSF/node + parent/bone hierarchy. Never determine mappings from package mesh counts alone.
7. Keep Support Asset paths, Manifest `Content/...` values, and post-install `content.file_and_path` in agreement; AssetMgr must resolve the path.
8. Do not hard-code CMS RecIDs; emit path strings.
9. Never impersonate real DAZ store SKUs; CDDS does not emit `ProductStoreIDX` — treat that as optional pending live DIM tests.
10. The operator may keep, edit, delete, or create all package CompatibilityBases and Scene ID associations; the UI must expose DUF → scene hierarchy → DSF/node/Scene ID evidence, and empty confirmation is valid.
11. Inference criteria belong in the `config/inference/` YAML pack (`docs/INFERENCE_RULE_PACK.md`), never hardcoded in engine source.
12. Do not retry failed approaches in `docs/HANDOFF.md`.
13. Daz plugin window creation, modality, teardown, and memory follow `docs/PLUGIN_LIFETIME.md` — carried from the Metadata Browser's crash history. C++ owns every window; the launcher script never holds it.
14. CompatibilityBase authoring is exclusively in the standalone Scene ID editor. In the plugin, the confirmed value is selectable/copyable read-only text; it does not dirty/save, enter the one-field lock, receive yellow/green edit chrome, or trigger a modal (**TMBI-181/182 Done**; **TMBI-180** closed by 181).

---

## Definition of success (v1)

- Operator selects zip(s); app extracts into a `Content/`-normalized tree  
- App proposes Smart Content fields with confidence; unknowns surfaced  
- Operator verifies / clarifies  
- App writes Support `.dsx` + `.dsa` for validation first; Manifest/Supplement/DIM zip only after Support shape is trusted; live DIM last  
- DIM install → assets visible in TurboMetaBot Metadata Browser under authored Default categories; figure filter and sorts behave as authored  

---

## Working style

- Prefer boring, explicit code; generate Manifest from the final staged tree.
- When unsure about XML field necessity, check CDDS writers first, then validate with a live install + Browser/CMS probe.
- Update `docs/HANDOFF.md` / `docs/METADATA_MODEL.md` when live validation corrects assumptions (especially `SupportAssets` child listing and Asset path leading-slash form).


## Pete's Environment Protocol
**Note: These rules apply ONLY if the active agent is named Pete.**

To ensure environment stability and prevent reliance on system-wide binaries, Pete must follow these protocols:

1. **Prioritize Runtime Dependencies:** Whenever running python, pip, or other build tools, do not assume the first one in the PATH is correct. Explicitly check for or point to the dependencies located in C:\Users\swallace\.cache\codex-runtimes\codex-primary-runtime\dependencies.
2. **Verify Environment Context:** Before executing critical scripts or installing packages, run a diagnostic command (e.g., Get-Command python or checking sys.executable) to verify the execution context is using the intended Codex runtime path and not a system-wide installation.
3. **Explicit Pathing for Tooling:** When setting up tasks or pipelines, use absolute paths to the tools in the dependencies folder where possible, or ensure that the session's $env:PATH has been explicitly updated with these dependency paths.
