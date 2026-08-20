# TurboMetaBot Injector — Inference Rule Pack Format

**Status:** Locked design (schema_version **1**) — 2026-08-05; current shipped pack **0.1.21**. **Runtime:** `RulePackLoader` + `InferenceEngine` load classification policy, while exact hierarchy evidence/context-root resolution is carried by the shared model/resolver pending broader schema work in TMBI-157..160. **TMBI-187** extends `review_attention.yaml` (`compatibility_base_attention_enabled`, exempt prefixes); **TMBI-188** narrows the Scene ID gate to package-internal DSF references.  
**Authority:** This document is the **runtime config schema law** for the standalone `InferenceEngine`.  
**Seed content / evidence:** `docs/INFERENCE_MATRIX.md`  
**Product law:** `docs/DesignContract.md` §2 · Compatibility / Scene ID: `docs/METADATA_MODEL.md`

MVP ships a **user-editable plain-text YAML pack** under `config/inference/`. There is **no GUI rules editor** in MVP; a later GUI must read/write this same format.

---

## 1. Pack location and load rules

| Item | Value |
|------|--------|
| Default path | `config/inference/` (beside the app / in repo for the default pack) |
| Encoding | UTF-8 |
| Format | YAML 1.2; comments allowed |
| Manifest | `pack.yaml` (required) |

**Load behavior:**

1. Read `pack.yaml`. Fail if missing or `schema_version` unsupported.
2. Load each pipeline stage file named in `pipeline` (see §3). Missing required stage file → fail load.
3. Load sibling `review_attention.yaml` (TMBI-91 — **not** a pipeline stage). Fail if missing or `schema_version` ≠ 1.
4. Extra `.yaml` files in the directory that are **not** referenced (pipeline stages + `pack.yaml` + `review_attention.yaml`) → ignore with a warning.
5. Future installers may point at a user-data override path; **schema does not change**.

---

## 2. Pack layout

```text
config/inference/
  pack.yaml              # manifest: version, trust_order, safety, pipeline
  review_attention.yaml  # red/yellow review criteria (TMBI-91; not a pipeline stage)
  layout.yaml            # package-level Content/ root normalization
  exclusions.yaml        # Asset vs skip
  content_type.yaml      # ContentType set / refine / fan-out
  categories.yaml        # base categories + token→append tables
  compatibility.yaml     # stock figures, mint, sibling assign
  scene_id.yaml          # schema-1 legacy/exclusion/safety seeds; exact hierarchy resolution is shared code
```

Category and ContentType **values** are path strings (e.g. `/Default/Poses/By Function/Standing`). Rule **structure** is layered pipelines, not a nested folder tree mirroring those paths.

---

## 3. `pack.yaml` (manifest)

### Required keys

| Key | Type | Meaning |
|-----|------|---------|
| `schema_version` | int | Must be `1` for this document |
| `pack_id` | string | Stable id (e.g. `turbometabot-default`) |
| `pack_version` | string | Semver of this pack’s content |
| `trust_order` | string[] | Source ids, highest trust first |
| `pipeline` | string[] | Stage ids in evaluation order |
| `safety` | object | Non-bypassable floors (§3.1) |
| `defaults` | object | Pack-wide defaults |

### Pipeline stage ids (locked)

| Stage id | File | Scope |
|----------|------|--------|
| `layout` | `layout.yaml` | **Package-level** — once after extract, before inventory |
| `exclusions` | `exclusions.yaml` | Per-asset |
| `content_type` | `content_type.yaml` | Per-asset |
| `categories` | `categories.yaml` | Per-asset |
| `compatibility` | `compatibility.yaml` | Per-asset |
| `scene_id` | `scene_id.yaml` | Product-level after asset pass |

`layout` is an **additive** schema_version **1** stage (2026-08-05): existing packs must list it first in `pipeline`. Missing `layout.yaml` → fail load (same as other required stages).

Default pipeline order (`pack.yaml` 0.1.20+):

```yaml
pipeline:
  - layout
  - exclusions
  - content_type
  - compatibility
  - categories
  - scene_id
```

**Package-level first:** `layout` physically rearranges the extract tree into a DIM-shaped `Content/` root (aliases like `My Library` → `Content`; bare `People`/`Runtime`/`data` moved under `Content/`).  

**Current two-phase evaluation (TMBI-49 gate plus hierarchy implementation accepted through TMBI-178):**

1. **Phase 1** (`runInferenceThroughCompat`): per-asset `exclusions` → `content_type` → `compatibility`, then sibling/wearables/parent/cross-figure post-passes, then DUF scene-node parsing and hierarchy-aware context-root proposals.  
2. **Gate:** `SceneIdEditorDialog` presents loader/object evidence and operator-authoritative REF/None/add/remove choices. **Gate scope (TMBI-188):** only DUFs whose loaded DSF nodes resolve inside the package's own content root gate — external figure/geometry references never gate, and packages with no internal DSF refs skip the gate. Loader-specific base choices remain distinct even when several DUFs share one exact Scene ID; the verified row remains unique and selection assigns its exact owner (TMBI-178). CLI auto-confirms only safe unambiguous roots and returns `review_required` for ambiguous or review evidence.  
3. **Phase 2** (`runInferenceAfterSceneGate`): per-asset `categories` (+ token tables), hierarchical Iray mat category fan-out, then **stock** figure ObjectCompats (preserve confirmed product pairs).

**Remaining target work (TMBI-157..160):** ContentType stays independent. Extend coverage for unresolved graph links, bone/vendor variants, and explicit schema/version negotiation. Flat mesh counts and stem correlation cannot determine cardinality; exact evidence lives in the shared model even while the YAML pack remains schema 1.

### Example

```yaml
schema_version: 1
pack_id: turbometabot-default
pack_version: 0.1.1
trust_order: [support, duf, filename, path, manifest, supplement]
pipeline:
  - layout
  - exclusions
  - content_type
  - categories
  - compatibility
  - scene_id
safety:
  no_invent_pose_by_function_without_token: true
  no_scene_id_without_mesh: true
  no_high_confidence_product_base_from_filename_alone: true
  wearable_weak_default_category: /Default/Wardrobe/Outfits
defaults:
  prefer_category_root: /Default
  token_match:
    case_insensitive: true
    word_boundaries: true
```

### 3.1 Safety floors

The engine **enforces** these even if the user deletes related rules. Keys and meanings:

| Key | Type | Meaning when true / set |
|-----|------|-------------------------|
| `no_invent_pose_by_function_without_token` | bool | Do not append By Function (etc.) categories without a token hit |
| `no_scene_id_without_mesh` | bool | Legacy floor: do not emit ObjectCompat without package geometry; target floor additionally requires DUF-instantiated context-root evidence |
| `no_high_confidence_product_base_from_filename_alone` | bool | Product `CompatibilityBase` from filename alone cannot be `high` |
| `wearable_weak_default_category` | string | Category path used when wearable cues are weak |

### 3.2 `layout.yaml` (package-level)

Runs **once per package** after extract and **before** Inventory. Physically rearranges the working tree so inventory and writers always see a DIM-shaped `Content/` root.

| Key | Type | Meaning |
|-----|------|---------|
| `canonical_content_dir` | string | Always `Content` for DIM staging |
| `content_aliases` | string[] | Top-level folder names treated as Content (case-insensitive), e.g. `My Library` |
| `library_children` | string[] | Top-level dirs that belong under `Content/` (`People`, `Runtime`, `data`, …) |
| `unwrap_single_wrapper` | bool | If extract has a single wrapper folder containing Content/library, hoist one level |
| `merge_bare_library_into_content` | bool | When both `Content/` and bare library dirs exist, merge bare dirs into `Content/` |
| `on_name_conflict` | string | `leave_and_warn` — never overwrite; leave source and record a warning |

**Behaviors:**

1. Rename/move content aliases → canonical `Content/`.
2. If `Content/` is missing and library children are present at extract root, create `Content/` and move those children under it.
3. Non-library junk (`Documentation/`, readmes, loose images) stays **beside** `Content/`; warn, do not invent library paths.
4. Name conflicts: leave conflicting files in place and warn for operator review.

`RulePackLoader` (TMBI-83) maps these keys into `LayoutRules`; `LayoutNormalizer` consumes that struct only — no C++ duplicate of the alias/child lists.

---

## 4. Shared vocabulary

### 4.1 Sources

| Source id | Evidence |
|-----------|----------|
| `support` | Existing in-package Support DSX fields |
| `duf` | Parsed DUF JSON (dotted paths) |
| `filename` | Asset basename (extension stripped for tokens) |
| `path` | Library-relative path under `Content/` |
| `manifest` | DIM Manifest product clues |
| `supplement` | DIM Supplement product clues |
| `prior` | Proposal already built this pass (engine state) |

`prior` is not in `trust_order`; it gates rules on intermediate emits.

### 4.2 Confidence

`high` | `medium` | `low`

### 4.3 Proposal fields (emit targets)

| Field key | Cardinality | Notes |
|-----------|-------------|--------|
| `content_type` | singular | Smart Content ContentType path |
| `categories` | list | Browse categories; prefer `/Default/...` |
| `compatibilities` | list | Compatibility reference paths |
| `compatibility_base` | singular optional | Define path; target model mints only on confirmed/proposed context roots |
| `exclude_from_assets` | bool | Exclusions stage only |

ObjectCompatibilities are produced by the `scene_id` stage (product-level), not per-asset emit keys above.

### 4.4 Matcher composition

A `when` block is either:

- a **leaf predicate**, or
- `{ all: [ ... ] }`, `{ any: [ ... ] }`, or `{ not: <matcher> }`

Nested composition is allowed.

### 4.5 Leaf predicates (MVP locked set)

**Structured field** (`support`, `duf`, `manifest`, `supplement`):

```yaml
{ source: duf, field: asset_info.type, eq: preset_material }
{ source: duf, field: asset_info.type, in: [preset_material, preset_hierarchical_material] }
{ source: duf, field: extras.type, contains: studio/material/uber_iray }
```

- `field` uses dotted paths.
- For DUF, `extras.type` means **any** entry in material/library extras arrays whose `type` matches.
- Exactly one of `eq` | `in` | `contains` per leaf.

**Path segment** (`path`):

```yaml
{ source: path, path_segment: { eq: Hair } }
{ source: path, path_segment: { contains: Clothing } }
```

Case-insensitive segment compare against path parts.

**File extension** (`path` / `filename` evidence; attributed as `filename` trust):

```yaml
{ source: path, extension: { eq: .dsa } }
{ source: path, extension: { in: [.dsa, .dse] } }
```

Case-insensitive. Leading `.` optional in YAML (`.dsa` and `dsa` both match). Used for script assets and similar extension-hard rules.

**Tokens** (`filename` and/or `path`):

```yaml
{ source: filename, tokens: [standing, stand] }
{ source: path, tokens: [expressions, expression] }
```

Word-boundary aware; `_` and `-` are token boundaries. Defaults from `pack.yaml` → `defaults.token_match` unless overridden on a token table’s `match` block.

**Prior proposal:**

```yaml
{ prior: content_type, eq: Preset/Materials }
{ prior: content_type, prefix: Preset/Pose }
{ prior: content_type, in: [Follower/Hair, Preset/Wearables] }
```

`prior` key is the proposal field name; use exactly one of `eq` | `prefix` | `in`.

### 4.6 Emit modes

| Mode | Allowed fields | Behavior |
|------|----------------|----------|
| `set` | `content_type`, `compatibility_base`, `exclude_from_assets` | Replace if this rule wins conflict policy |
| `append` | `categories`, `compatibilities` | Union; de-dupe identical string values |
| `refine` | `content_type` only | Replace only when the new value is a **more specific** refinement of the current value (same prefix / longer path), or when no value set yet |

Emit value object:

```yaml
{ value: Preset/Materials/MDL, confidence: high }
```

List append entries may use `append` as the key synonym for the category/compat path:

```yaml
{ tokens: [standing, stand], append: /Default/Poses/By Function/Standing, confidence: medium }
```

**Provenance:** every accepted emit records `rule.id` (or table entry id) + matched sources. Implicit; not authored in YAML.

### 4.7 Conflict policy (engine law)

1. Higher **source trust** (per `trust_order`) wins for `set` on the same field.
2. Within the same trust tier, **later rule in file order** within a stage, and **later pipeline stage**, wins for `set` / `refine` (family → refine → fan-out).
3. `append` never removes; only adds.
4. If a lower-trust rule disagrees with a kept `set` value, record a **conflict** for the review UI; do not silently drop the losing evidence.
5. Safety floors (§3.1) override user rules when they conflict.

Primary evidence source for a rule = the highest-trust source that contributed to a successful `when` match (excluding `prior`).

---

## 5. `exclusions.yaml`

Marks library files that should **not** become Smart Content Assets.

```yaml
rules:
  - id: excl.ext.meta
    match:
      extensions: [.dsx, .dsa]
      path_contains: [/Runtime/Support/]
    emit:
      set:
        exclude_from_assets: { value: true, confidence: high }
    reason: Support metadata and importer scripts

  - id: excl.data_payloads
    match:
      path_contains: [/data/]
      extensions: [.dsf, .obj]
    emit:
      set:
        exclude_from_assets: { value: true, confidence: high }
    reason: Geometry / UV / morph payloads

  - id: excl.thumbs
    match:
      filename_tokens: [Thumbs]
      extensions: [.db]
    emit:
      set:
        exclude_from_assets: { value: true, confidence: high }
    reason: Explorer thumbnails
```

### Exclusion `match` block (stage-specific convenience)

| Key | Type | Meaning |
|-----|------|---------|
| `extensions` | string[] | Case-insensitive file extension match (include leading `.`) |
| `path_contains` | string[] | Substring match on library-relative path |
| `path_segment` | string[] | Any listed segment equals a path part |
| `filename_tokens` | string[] | Token hit on basename |

**Combination semantics:** values **within** one key are OR (any listed extension/segment/token may hit); different keys **within** one `match` block are AND (all present keys must hit). Split a rule into two rules when you need OR across key kinds.

A rule may use either `when` (shared matchers) **or** `match` (exclusion convenience). If both present, both must succeed (`all`).

`reason` is optional documentation for operators / audit.

---

## 6. `content_type.yaml`

Ordered `rules` list. Each rule: `id` + `when` + `emit` (`set` and/or `refine`).

```yaml
rules:
  - id: ct.duf.preset_pose
    when:
      all:
        - { source: duf, field: asset_info.type, eq: preset_pose }
    emit:
      set:
        content_type: { value: Preset/Pose, confidence: high }

  - id: ct.duf.preset_material
    when:
      all:
        - { source: duf, field: asset_info.type, eq: preset_material }
    emit:
      set:
        content_type: { value: Preset/Materials, confidence: high }

  - id: ct.refine.uber_iray_mdl
    when:
      all:
        - { source: duf, field: asset_info.type, in: [preset_material, preset_hierarchical_material] }
        - { source: duf, field: extras.type, contains: studio/material/uber_iray }
    emit:
      refine:
        content_type: { value: Preset/Materials/MDL, confidence: high }

  - id: ct.wearable.hair
    when:
      all:
        - { source: duf, field: asset_info.type, eq: wearable }
        - { source: path, path_segment: { eq: Hair } }
    emit:
      set:
        content_type: { value: Follower/Hair, confidence: high }
```

Wearable fan-out, path/filename secondary CT, and conflict examples from `INFERENCE_MATRIX` §A all use this shape. Rules are evaluated in list order within the stage.

Optional per-rule `stop: true` — if the rule matches and emits, skip remaining `content_type` rules for this asset.

---

## 7. `categories.yaml`

Two top-level collections:

### 7.1 `base_rules`

Propose initial category list from ContentType / path class.

```yaml
base_rules:
  - id: cat.base.pose_full_body
    when:
      all:
        - { prior: content_type, prefix: Preset/Pose }
        - { not: { source: path, tokens: [expressions, expression] } }
    emit:
      append:
        categories:
          - { value: /Default/Poses/By Region/Full Body, confidence: high }

  - id: cat.base.wearable_outfits_default
    when:
      all:
        - { prior: content_type, in: [Preset/Wearables, Follower/Wardrobe] }
        # weak cues: no strong garment token — simplified gate; expand in full pack
    emit:
      append:
        categories:
          - { value: /Default/Wardrobe/Outfits, confidence: medium }
```

When `safety.wearable_weak_default_category` is set, the engine may also apply that default for wearables with no category emits yet (even if the YAML rule is removed)—operators should keep an explicit base rule for clarity.

### 7.2 `token_tables`

Gated tables: scan sources; **append** subcategory paths **only on token hit**.

```yaml
token_tables:
  - id: cat.pose.by_function
    when:
      all:
        - { prior: content_type, prefix: Preset/Pose }
    match:
      sources: [filename, path]
      case_insensitive: true
      word_boundaries: true
    entries:   # longest / most specific first
      - { tokens: [standing, stand], append: /Default/Poses/By Function/Standing, confidence: medium }
      - { tokens: [sitting, sit, seated], append: /Default/Poses/By Function/Sitting, confidence: medium }
      - { tokens: [kneeling, kneel], append: /Default/Poses/By Function/Kneeling, confidence: medium }
```

| Key | Meaning |
|-----|---------|
| `when` | Gate (usually `prior` ContentType) |
| `match.sources` | Which text sources to scan |
| `match.case_insensitive` / `word_boundaries` | Override pack defaults |
| `entries` | Ordered; first matching entry for a token family wins that append; multiple different entries may all hit |

**No token hit → no append.** Do not invent Standing (etc.). Enforced by safety floor.

---

## 8. `compatibility.yaml`

### 8.1 `stock_figures`

Token/path cues → `append` Compatibility path(s). Multi-compat is normal (union).

```yaml
stock_figures:
  - id: compat.stock.g9
    when:
      any:
        - { source: path, tokens: [genesis 9, g9] }
        - { source: filename, tokens: [genesis 9, g9] }
    emit:
      append:
        compatibilities:
          - { value: /Genesis 9/Base, confidence: high }

  - id: compat.stock.g8f
    when:
      any:
        - { source: path, tokens: [genesis 8 female, g8f] }
        - { source: filename, tokens: [genesis 8 female, g8f] }
    emit:
      append:
        compatibilities:
          - { value: /Genesis 8/Female, confidence: high }
```

Multi-word tokens are matched as contiguous phrases after boundary normalization (spaces/`_`/`-` equivalent).

### 8.2 `mint_rules`

Current schema-1 rules describing which classes may propose `compatibility_base`. These are candidate hints only; under the target model ContentType cannot establish a context root by itself. Template placeholders:

| Placeholder | Resolves to |
|-------------|-------------|
| `{{product_name}}` | Operator / intake product display name |
| `{{file_stem}}` | Asset basename without extension |

```yaml
mint_rules:
  - id: compat.mint.wearable_or_prop
    when:
      any:
        - { prior: content_type, prefix: Follower/ }
        - { prior: content_type, eq: Prop }
        - { prior: content_type, eq: Preset/Wearables }
    emit:
      set:
        compatibility_base:
          value: /{{product_name}}/{{file_stem}}
          confidence: medium
```

Confidence must respect `no_high_confidence_product_base_from_filename_alone` (engine clamps illegal `high` to `medium`).

### 8.3 `sibling_assign`

Heuristics to append **package-minted** bases to sibling mats/morphs/presets.

```yaml
sibling_assign:
  enabled: true
  when_prior_content_type_prefix: [Preset/Materials, Preset/Morph, Preset/Properties]
  correlate:
    same_parent_folder: true
    stem_token_overlap: true
  emit_confidence: medium
```

No free-form scripting. Installed-base lookup for addon packs remains **Daz plugin review**, not rule-pack automation.

---

## 9. `scene_id.yaml`

Schema-1 product-level ObjectCompatibility policy (not per-token tables). `scene_id.yaml` retains legacy/exclusion/safety seeds, while the authoritative runtime resolver consumes exact DUF loader/node/parent evidence and proposes user-facing hierarchy context roots. Remaining graph/bone/vendor breadth and schema negotiation are tracked by TMBI-157..160:

```yaml
enabled: true
include_globs:
  - Content/data/**/*.dsf
exclude_path_segments:
  - Morphs
  - UV Sets
pairing:
  mode: stem_path_correlation   # locked MVP mode
confidence:
  one_mesh_one_base: high
  many_to_many: medium
# VALUE = / + library-relative path (%20 spaces) + # + (primary node id or file stem)
# REF = matching minted CompatibilityBase (byte-identical string)
```

Hard floor: if no mesh survives filters, emit **no** ObjectCompat rows.

### 9.1 Hierarchy-aware schema requirements

The shared model/current resolver already carries the core DUF node evidence and context-root state. A future rule-pack schema revision must make the remaining tunable policy explicit for:

- DUF loader path → instantiated DSF/node Scene IDs
- Parent relationships, including children parented beneath skeleton bones
- Proposed user-facing context roots
- Orchestration presets that load already-identified roots but define no base
- Composite loaders whose child geometries share one main-root context
- Confidence/provenance per root and association

The rule pack may tune proposal heuristics, but it must not prevent the operator from creating, editing, or deleting bases and associations. The shared model—not YAML alone—owns exact load-graph evidence.

---

## 10. Evaluation pipeline

```text
Build feature set (support, duf, filename, path, …)
  → exclusions        (maybe exclude_from_assets; skip further asset inference)
  → content_type      (set / refine)
  → categories        (base_rules then token_tables)
  → compatibility     (stock_figures, mint_rules, sibling_assign)
Context pass:
  → parse DUF-instantiated nodes + parent hierarchy
  → propose context roots + base registry + ObjectCompatibilities[]
  → operator fully reviews/edits mappings
  → Draft MetadataModel + provenance + conflicts
```

---

## 11. Authoring conventions

- Rule `id`s: dotted, stable, unique within the pack (`ct.duf.preset_pose`, `cat.pose.by_function`).
- Prefer comments above non-obvious rules citing `INFERENCE_MATRIX` section ids.
- Keep token `entries` **most specific first**.
- Prefer `/Default/...` category paths (`defaults.prefer_category_root`).
- Do not put engine code or CMS RecIDs in the pack—paths and tokens only.

---

## 12. Versioning and compatibility

- `schema_version` increments on breaking key/enum changes.
- `pack_version` increments when default rule **content** changes.
- Engine must reject packs with unknown `schema_version`.
- Unknown keys inside a known schema version: warn and ignore (forward compatible within v1 where possible).

---

## 12.1 `review_attention.yaml` (TMBI-91 / TMBI-172 / TMBI-187)

Sibling of `pack.yaml` (not listed in `pipeline`). Drives red/yellow review chrome via `tmbi::ReviewAttentionRules`.

| Key | Type | Notes |
|-----|------|-------|
| `schema_version` | int | Must be `1` |
| `required_blank` | string[] | `content_type` / `categories` / `compatibilities` → red when empty |
| `compatibility_base_attention_enabled` | bool | TMBI-187. Ships `false` — the plugin never re-judges base authorship (it already happened at the app's Scene ID gate); non-plugin surfaces that keep base policy may flip it true |
| `compatibility_base_required_when_content_type` | string[] | CT prefixes that require CompatibilityBase (consulted only when the above is true) |
| `compatibility_exempt_duf_types` | string[] | TMBI-172. Raw DUF `asset_info.type` values (`scene` / `scene_subset` / `prop`) that never raise missing-compatibility attention |
| `compatibility_exempt_content_type_prefixes` | string[] | TMBI-172. ContentType roots (`Prop` / `Set` / `Scene`) that never raise missing-compatibility attention |
| `compatibility_exempt_category_prefixes` | string[] | TMBI-187. Category roots (exact-or-under, case-insensitive) that never require a CompatibilityBase; default `/Default/Wardrobe/Outfits` |
| `conflicts_are_red` | bool | |
| `object_compat_needs_review_is_red` | bool | |
| `category_leaf_roots` | string[] | Incomplete root-only categories → yellow |
| `pose` | map | `content_type_prefixes`, `require_region`, `require_function`, `escapes`, `incomplete_poses_root` |

App ships rules on `hello_ack.attention_rules` (JSON). Plugin caches them; falls back to `defaultReviewAttentionRules()` if missing.

---

## 13. Out of scope (this schema)

- GUI editor (post-MVP; same files)
- Formal JSON Schema / CI validator (follow-on at first engine implementation)
- Complete mechanical dump of every `INFERENCE_MATRIX` row (grow the default pack incrementally)

**Skeleton default pack:** `config/inference/` in this repository.
