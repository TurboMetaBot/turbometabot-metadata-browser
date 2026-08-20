# TurboMetaBot Injector — Inference Matrix (Draft v0.6)

**Status:** Draft **v0.6** — sample-derived ContentType/category evidence retained; **§C Compatibility / Scene ID model revised 2026-08-11** around DUF-created scene hierarchy and Filter-by-Context roots. Flat package mesh↔base correlation is superseded.  
**Role:** Seed / product-law reference for the standalone **default YAML rule pack** at `config/inference/`. Runtime schema: **`docs/INFERENCE_RULE_PACK.md`**. Operators edit the YAML pack in MVP (GUI editor post-MVP).  
**Not authoritative for runtime shape:** expand content with more packages and live review. Prefer DUF evidence over this table when they conflict.

**Trust order (product law):**

1. **DUF contents** (gunzip/plain JSON) — most definitive  
2. **Filename** tokens  
3. **File path** segments — lowest  

If sources disagree, keep the higher-priority value and mark lower sources as conflicting in review UI.

**Related:** `docs/METADATA_MODEL.md` · `docs/DesignContract.md` §0 (review attention) · §2 · `docs/INFERENCE_RULE_PACK.md`

---

## Inference model (not single-field lookup)

The InferenceEngine is **not** “one file property → one metadata field.”

| Pattern | Meaning | Example |
|---------|---------|---------|
| **Many → one** | Several datapoints combine to decide a single field | `asset_info.type` = `preset_material` **plus** `extra.type` = `studio/material/uber_iray` → **one** ContentType `Preset/Materials/MDL` |
| **One → many** (already real) | One asset carries multiple values of the same kind | Multiple `<Category>` and multiple `<Compatibility>` on one `.duf` |
| **Many → many** (target architecture) | Sets of clues produce **sets** of categories and compatibilities | Path + filename + DUF → several `/Default/Poses/...` and several figure/prop bases |

**Design implications:**

- Inputs = per-asset feature sets plus **DUF load-graph evidence**; outputs include `ContentType?`, `Categories[]`, `Compatibilities[]`, `CompatibilityBase?`, context-root proposals, and `ObjectCompatibilities[]`, each with confidence + provenance.
- ContentType is usually singular (many→one refinement common). Categories and Compatibilities are **lists** from day one.
- List rates stay material: s2 ~24%/33% multi-cat/compat; **s3 (7478 assets) ~18%/28%** — lists are not edge cases.
- Do not implement as a flat `Map<dufType, contentType>` only.

---

## Sample notes

| | Sample 1 | Sample 2 | Sample 3 |
|--|----------|----------|----------|
| Draw | 20 zips, seed 20260803 | 20 (excl. s1) | **100** (excl. s1+s2), seed 20260803+100 |
| Support `.dsx` | 17/20 | **20/20** | **94/100** |
| With `.duf` | 15/20 | 19/20 | **91/100** |
| Support assets | — | ~978 | **7478** |
| Multi-cat / multi-compat | — | ~24% / ~33% | **~18% / ~28%** |
| Method | Support + ~4 DUF types | + path-diverse DUF + material extras | Stream-only; full Support pass; ≤3 DUFs/pkg |
| Emphasis | Initial CT map | Wearable / MDL / lists | Volume, new CTs, token hit/miss |

Sample 3 no-Support (6): Studio/plugin installers + HDRI map part zips — not content metadata packs.

---

## A. ContentType inference

### A1. DUF `asset_info.type` → ContentType family (primary)

Matched DUF↔Support pairs across samples:

| DUF `type` | → ContentType (from `type` alone) | Confidence | Notes |
|------------|-------------------------------------|------------|-------|
| `preset_pose` | `Preset/Pose` | High | Expressions often still this CT + expression **categories** |
| `preset_hierarchical_pose` | `Preset/Pose/Hierarchical` | High | Outfit/weapon/vehicle hierarchical poses |
| `preset_material` | `Preset/Materials` (+ §A1b) | High family | Subtype not in `type` |
| `preset_hierarchical_material` | `Preset/Materials/Hierarchical` (+ §A1b) | High family | Same |
| `preset_render_settings` | `Preset/Render-Settings` | High | |
| `preset_camera` | `Preset/Camera` | High | Sample 2 Mediterranean Street Kit |
| `preset_light` | `Preset/Light` | High | Same pack |
| `preset_properties` | `Preset/Properties` | High | |
| `preset_layered_image` | `Preset/Layered-Image` | High | s3: 90 Support assets |
| `preset_shader` | `Preset/Shader/MDL` | High | s3: pairs with `uber_iray`; 321 Support assets |
| `preset_simulation_settings` | `Preset/Simulation-Settings` | High | s3: 50 Support assets (dForce packs) |
| `preset_shape` | Morph Apply/Remove* (filename) | Medium | s3 DUF samples; Support morph CTs dominate over bare `Preset/Shape` |
| `character` | `Actor/Character` (sometimes bare `Actor` or `Prop`) | Medium–High | s3: several `character`→`Prop` packages |
| `wearable` | **Fan-out** — see §A1c | Medium | Never one CT from `type` alone |
| `scene_subset` | `Prop` / `Set` / `Scene` / rarely `Actor` | Medium–Low | Path disambiguates |
| `scene` | Render-Settings **or** Scene/Set | Medium | Path decides |

**s3 Support CT volume (top / new):** `Preset/Pose` (2693), `Preset/Materials/MDL` (1730), `Prop` (581), hierarchical mats/poses, **`Preset/Shader/MDL` (321)**, bare `Preset/Materials` (120), **`Preset/Layered-Image` (90)**, **`Preset/Simulation-Settings` (50)**, wardrobe/accessory leaves, `Script/*` on plugin packs.

### A1b. Material shader subtype (many → one with `asset_info.type`)

After family from §A1, scan DUF `material_library` → `extra`:

| DUF clue | Effect on ContentType |
|----------|------------------------|
| Any `extra.type` = `studio/material/uber_iray` | Usually append `/MDL`; s3 still has some Support bare `Preset/Materials` even when sampled DUFs show `uber_iray` |
| Both `uber_iray` and `daz_brick` | Still typically `/MDL` when `uber_iray` present |
| `daz_brick` alone on a **material** preset | **s3:** ≥5 pkgs with brick-only extras still Support-labeled `.../MDL` — **not** a clean anti-MDL rule; prefer review / other signals |
| `daz_brick` on `character` / `wearable` | Does **not** select Materials ContentType |

**Pipeline:** `preset_material` → `Preset/Materials` → if `uber_iray` → `Preset/Materials/MDL` (same for hierarchical). `preset_shader` → `Preset/Shader/MDL`.

This DUF extra outranks path `Materials/Iray`.

**TBD:** map other engines (`studio/material/...`) to `/RSL`, `/OSL`, etc.

### A1c. `wearable` fan-out (collection type — CT + category from path/filename)

DUF `asset_info.type` = `wearable` means a **wearable collection**, not a browse category and not a single ContentType. Infer **both** ContentType subtype and **Categories[]** from filename + path.

**ContentType (path/filename):**

| Path / filename cues | Typical ContentType | Confidence |
|----------------------|---------------------|------------|
| `.../Hair/...` | `Follower/Hair` | High |
| `.../Clothing/...` + garment words (Shirt, Skirt, Footwear, Socks, Dress, Headwear, Pant, …) | `Follower/Wardrobe/<subtype>` | Medium |
| Accessory / neck / torso / ears | `Follower/Accessory/...` | Medium |
| Arms / attachments | `Follower/Attachment/...` | Medium |
| `!` / `Full` / `(All)` outfit preset naming | `Preset/Wearables` | Medium |
| Parent to hand / `Left Hand` / `Right Hand` / parented weapon | `Prop/Arm/Left/Hand` or `Prop/Arm/Right/Hand` | Medium |
| `INFO` / select-parent helper | `Support` | Low — review |

**Categories[] for wearables (path/filename; default when weak):**

| Cues | Propose category | Confidence |
|------|------------------|------------|
| Full outfit / `!Full` / `(All)` / Wearables CT | **`/Default/Wardrobe/Outfits`** | High default (s3: 19 Outfits rows) |
| No strong garment/hair/accessory cue | **`/Default/Wardrobe/Outfits`** (default) | Medium |
| Footwear / Boots / Shoes | `/Default/Wardrobe/Footwear` | High |
| Outerwear / Jacket / Coat / Hoodie | `/Default/Wardrobe/Outerwear/Tops` | Medium (s3) |
| Dress / Dresses | `/Default/Wardrobe/Dresses` | High |
| Skirt / Skirts | `/Default/Wardrobe/Skirts` | High |
| Shirt / Sweater / Top | `/Default/Wardrobe/Shirts` | Medium |
| Pant / Pants / Jeans | `/Default/Wardrobe/Pants` | High |
| Socks | `/Default/Wardrobe/Socks` | High |
| Underwear top/bottom | `/Default/Wardrobe/Underwear/Tops` or `.../Bottoms` | Medium |
| Gloves | `/Default/Wardrobe/Gloves` | High |
| Headwear / Hat | `/Default/Wardrobe/Headwear` | High |
| Armor + region | `/Default/Wardrobe/Armor/...` | Medium |
| Swimwear | `/Default/Wardrobe/Swimwear/Full Body` | Medium |
| Hair + Short / Long / Updo / Face | `/Default/Hair/...` | Medium |
| Ears / EarRings | `/Default/Accessories/Head/Ears` | High |
| Neck / Scarf | `/Default/Accessories/Neck` | High (s3 top accessory) |
| Torso accessory / Shawl | `/Default/Accessories/Torso` | Medium |
| Waist / belt | `/Default/Accessories/Waist` | Medium |
| Eyebrows / Anatomy | `/Default/Anatomy/External` | Medium |

**Rule:** materials on the same product remain separate assets (`preset_material*`). Wearable CT fan-out ≠ Materials CT even if the DUF embeds `uber_iray` extras.

### A2. Filename → ContentType (secondary)

| Filename cues | Suggests | Use with |
|---------------|----------|----------|
| `Pose`, `Poses` | `Preset/Pose` or hierarchical | DUF `preset_*pose` preferred |
| `Expression` | Still often `Preset/Pose` + expression categories | |
| `MAT`, `Material`, `Iray` | Materials family | Refine with §A1b |
| `Apply` / `Remove` (+ `Head`/`Body`/`Complete`) | Morph Apply/Remove* | `preset_shape` |
| `Wearable`, `!(All)`, `Full Preset` | `Preset/Wearables` | `wearable` |
| `Camera` | `Preset/Camera` | |
| `Preload`, environment set names | `Set` / `Scene` | with path |
| `HDR`, `HDRI`, `DTHDR` | Often render-settings / light presets | with path `Light Presets` |

### A2b. Extension-hard ContentType (product rule)

| Extension | → ContentType | → Category | Confidence | Notes |
|-----------|---------------|------------|------------|-------|
| `.dsa`, `.dse` | `Script` | `/Default/Scripts` | High | Extension alone is enough. Support importer `.dsa` under `Runtime/Support/` stay **excluded** from Assets (`exclusions.yaml`); this rule applies to remaining script assets (e.g. Style Randomizers). |

### A3. Path → ContentType (tertiary)

| Path segments | Suggests | Caveats |
|---------------|----------|---------|
| `.../Poses/...` | `Preset/Pose` | Hierarchical may live under Clothing/Props too |
| `.../Materials/...` | Materials family | §A1b for `/MDL` |
| `.../Shapes/...` | Morph family | Filename Apply/Remove |
| `.../Clothing/...` + wearable | Wardrobe / Accessory / Wearables | §A1c |
| `.../Hair/...` + wearable | `Follower/Hair` | |
| `.../Props/...` | `Prop` | `scene_subset` common |
| `.../Environments/...` preload/set | `Set` / `Scene` | |
| `Light Presets/...` or HDR outdoor | `Preset/Render-Settings` (and cameras) | DUF may say `scene` |
| `.../Characters/...` + character duf | `Actor/Character` | |

### A4. Conflict / multi-signal examples

| Signals | Resolution |
|---------|------------|
| Path `Props/`, DUF `preset_hierarchical_pose` | `Preset/Pose/Hierarchical` (DUF wins) |
| DUF `preset_material` + `uber_iray` | `Preset/Materials/MDL` (many→one) |
| DUF `wearable` + path `Hair/` + `uber_iray` extras | CT = `Follower/Hair` (not Materials); mats are sibling assets |
| DUF `scene` + path `Light Presets/Iray HDR...` | `Preset/Render-Settings` (path+product class over literal “scene”) |
| DUF `scene_subset` + `Environments/.../Props/` | `Prop` |
| DUF `scene_subset` + environment root / “Suite” preload | `Set` or `Scene` |

---

## B. Category inference (browse tree) — lists

Always propose **`Categories[]`**. Prefer `/Default/...`.

**Split:**

1. **Base category** — from ContentType / path class (e.g. pose → Full Body region; wearable default → Outfits).  
2. **Subcategories** — usually **not** in DUF JSON; infer from **filename + path tokens** and **add** to the list (many→many).  
3. **No matching token → do not invent** a By Function / style subcategory; keep base only (or mark low-confidence for review).

Vendors often assign Standing/Sitting without those words in the filename — inference is **best-effort when tokens hit**, not full recovery of store metadata.

### B1. Pose — base categories

| Context | Base category (always consider) | Confidence |
|---------|----------------------------------|------------|
| Body / full-figure poses (`preset_pose`, path `.../Poses/...`, not Expressions / Partials) | `/Default/Poses/By Region/Full Body` | High |
| Path/filename `Expressions` / `Expression` | `/Default/Poses/Expressions/Full Face` **and** `/Default/Poses/By Region/Partial Body/Head` | High |
| Path `Partials` / `Partial` + `Upper` (or filename `UP` / `upper`) | `/Default/Poses/By Region/Partial Body/Upper` | High |
| Path `Partials` / `Partial` + `Lower` (or filename `LOW` / `lower`) | `/Default/Poses/By Region/Partial Body/Lower` | High |
| Path/filename suggests hands-only | `/Default/Poses/By Region/Partial Body/Hands` | Medium |
| Path/filename suggests feet-only | `/Default/Poses/By Region/Partial Body/Feet` | Medium |
| Path/filename suggests arms-only (and not Upper) | `/Default/Poses/By Region/Partial Body/Arms` | Medium |
| Path/filename suggests legs-only (and not Lower) | `/Default/Poses/By Region/Partial Body/Legs` | Medium |

**Layout cue:** when pose files live in a parent folder and subfolders under it, those subfolders are usually **mirrors** (no special category) or **partials** (identify Upper/Lower/Hands/… from path + filename). Do **not** also emit Full Body on partials.

**Attention:** Full Body → require By Region **and** By Function leaves. Partial Body → By Region only.
| Prop/furniture/environment pose folders | `/Default/Poses/Props and Accessories` | Medium |
| Reset / Zero (also see tokens below) | `/Default/Poses/Other/Reset` | Medium |

### B2. Pose — subcategory tokens (filename / path → By Function & related)

Match **case-insensitive** against filename and full library path (**not** the Support Category string itself). Treat `_` / `-` as token boundaries (`Sit_01`, `Lie_02`). Prefer longer/more specific tokens first. On hit, **append** the subcategory to `Categories[]` alongside the base.

| Token cues (name or path) | Append subcategory | s3 hit rate (n) / notes |
|---------------------------|--------------------|-------------------------|
| `standing`, `stand` | `/Default/Poses/By Function/Standing` | **~82%** (254) — still many Lookbook-style misses |
| `sitting`, `sit`, `seated` | `/Default/Poses/By Function/Sitting` | **~66%** (203) — need `_` boundaries (`Sit_01`) |
| `kneeling`, `kneel` | `/Default/Poses/By Function/Kneeling` | **~17%** (36) |
| `laying`, `lying`, `lie_` / `lie-` | `/Default/Poses/By Function/Laying` | **0%** on bare `lay` alone in s3; `Lie_*` names common |
| `reclining`, `recline` | `/Default/Poses/By Function/Reclining` | **0%** (7) — often sun-bed poses without token |
| `walking`, `walk` | `/Default/Poses/By Function/Walking` | **100%** (4) when named |
| `running`, `run` | `/Default/Poses/By Function/Running` | |
| `jumping`, `jump` | `/Default/Poses/By Function/Jumping` | **0%** (8) — often only “Action”/“Aiming” in name |
| `crouching`, `crouch` | `/Default/Poses/By Function/Crouching` | |
| `leaning`, `lean` | `/Default/Poses/By Function/Leaning` | **~46%** (13) |
| `action` | `/Default/Poses/By Function/Action` | |
| `combat`, `attacking`, `fight`, `battle` | `/Default/Poses/By Function/Combat` | **~4%** (180) — mostly non-inferable (weapon packs) |
| `riding`, `ride` | `/Default/Poses/By Function/Riding` | **0%** (26) — vehicle packs without “ride” in filename |
| `flying`, `fly`, `floating`, `levitat` | `/Default/Poses/By Function/Flying` | **0%** without `floating` synonym; add **`floating`** |
| `dancing`, `dance` | `/Default/Poses/By Function/Dancing` | |
| `falling`, `fall` | `/Default/Poses/By Function/Falling` | **0%** (2) |
| `scene position`, `sceneposition` | `/Default/Poses/By Function/Scene Position` | **0%** (19) — “Go to Poses” packs; non-inferable |
| `grasp`, `grip`, `LHand`, `RHand`, `Hand Pose`, `L Hand`, `R Hand` | `/Default/Poses/By Function/Grasp` | **~94%** (96) |
| `foot pose`, `feet pose`, `Foot Pose` | `/Default/Poses/By Function/Fits` | **~75%** (4) |
| `expression`, path `.../Expressions/...` | `/Default/Poses/Expressions/Full Face` | |
| `reset`, `zero`, `!Reset` | `/Default/Poses/Other/Reset` | |
| `interacting`, `couple`, `for two` | `/Default/Poses/By Function/Interacting Figures` | **0%** (4) — often non-inferable |

**Hard rule:** if no token matches, emit **base only** (e.g. Full Body). Do **not** default every pose to Standing. s3 confirms large By Function leaves (Combat, Riding, Flying, Scene Position) are frequently **non-inferable** from name/path.

### B3. Wearable categories

See **§A1c**. Default when cues are weak: **`/Default/Wardrobe/Outfits`**.

### B4. Other category seeds

| ContentType / context | Category seeds | Confidence |
|-----------------------|----------------|------------|
| Materials | `/Default/Materials/Iray/...` | Medium |
| Prop | `/Default/Props/...` | Medium |
| Morphs | Character/shape Default paths | Low–Medium |
| `Script` (`.dsa` / `.dse`) | `/Default/Scripts` | High — see §A2b |

### B5. Subcategory discovery process (ongoing)

When expanding the matrix from new DIM samples:

1. Take Support `Category` values under `/Default/...`.  
2. For each subcategory leaf (especially `By Function/*`, Hair styles, Wardrobe leaves), search filename+path for stable tokens.  
3. Document token → subcategory only when evidence repeats; note false friends (`lay` vs `layer`, `stand` inside unrelated words).  
4. Record “Support had X but no token” as **non-inferable** cases (do not overfit).  

---

## C. Compatibility inference — define vs reference (lists)

**Laws (also `docs/METADATA_MODEL.md`):**

- **`CompatibilityBase`** = this asset **defines** a filterable identity (mint product-scoped path).
- **`Compatibilities[]`** = this asset **references** one or more bases (stock figure and/or package product bases).
- Nearly every figure-filterable Asset needs **`Compatibilities[]`**. Mint `CompatibilityBase` only for independently useful context targets. ContentType is not sufficient proof that a target exists.
- **Package-local base registry:** after proposing/minting a base on asset A, offer that path for sibling mats/morphs/presets in the same package.
- Path form: leading `/`, no trailing `/`. Product mint: `/<ProductName>/<ItemStem>` (CDDS Custom Compatibility). ProductName = Supplement/product display name (operator-editable).

Always propose **`Compatibilities[]`** when filterability is in scope, and **`CompatibilityBase?`** when the asset *is* a new target.

### C1. Trust for compat

1. Existing Support metadata (highest)  
2. Package-local minted bases (sibling assign)  
3. DUF-internal figure/node refs (future deeper mine)  
4. Path figure folder + filename figure tokens (**union** → stock list)  
5. DUF-instantiated root + parent hierarchy + product identity → **propose** product base (review required)  
6. Zip/product name alone — weakest  

### C2. By asset class

| Asset class | Propose `CompatibilityBase`? | Propose `Compatibilities[]` |
|-------------|------------------------------|-----------------------------|
| Character morph / skin MAT targeting Genesis | No | Stock figure path(s) from path/filename/DUF |
| Pose / expression | No | Stock figure path(s) |
| Hair / wardrobe / prop DUF that creates an independent context root | **Yes** — propose `/ProductName/Stem` | Stock figure path(s) the piece fits |
| Outfit collection / LoadAll (`Preset/Wearables`) | **Reference** a primary piece base (store GT: Active Wear LoadAll → Leggings); do **not** mint a new LoadAll identity | Stock figure path(s) |
| Materials / morphs / property presets in same package as a minted base | No | **Package base(s)** matching piece (path/name correlation); else low-confidence review |
| Materials / morphs / poses with **no** in-package mintable wearable (addon pack) | No | **Installed** product base(s) selected in the **Daz plugin review UI** using live installed metadata; manual path entry as fallback |
| Hierarchical prop poses | No | Figure bases (prop base only when evidence shows it — often figure-only, e.g. Wicker poses) |
| Outfit preset vs pieces | Each independently loadable piece → piece base; orchestration preset → **no new base** | Preset/mats → matching piece bases |
| Composite root + child geometries | Main user-facing root only, unless a child is intentionally independent | Hierarchical mats/poses → main root base |

**Review enforcement target:** blank CompatibilityBase is red when load-graph evidence identifies an unresolved context root—not merely because ContentType has a geometry-loader prefix. Existing ContentType-only attention is superseded by TMBI-163. **Enforcement surface (TMBI-187):** the review plugin ships with `compatibility_base_attention_enabled: false`, so it never raises this red — base authorship already happened at the app's Scene ID gate; app-side gates enforce it. The Scene ID gate itself fires only on **package-internal** DSF references (TMBI-188).

### C3. Stock figure / path cues

| Cue | Suggest Compatibility VALUE |
|-----|----------------------------|
| Path/filename Genesis 9 / G9 | `/Genesis 9/Base` |
| Genesis 8 Female / G8F | `/Genesis 8/Female` |
| Genesis 8.1 cues | `/Genesis 8.1/Female` (often **with** G8 Female — multi-compat) |
| Genesis 8 Male / G8M | `/Genesis 8/Male` |
| Genesis 3 / Olympia-style legacy | `/Genesis 3/Female` (+ optional `#…` filter suffixes — review) |
| Hierarchical poses with weapons/armor | Figure base **plus** product base for prop/weapon when that base exists in-package or in Support |

### C4. Product-scoped context roots + sibling assign

| Step | Action |
|------|--------|
| 1 | Parse what each DUF instantiates and preserve parent/bone hierarchy. |
| 2 | Identify independently useful Filter-by-Context roots. |
| 3 | Propose `CompatibilityBase` = `/` + ProductName + `/` + context-root label/stem. |
| 4 | Add confirmed paths to the package base registry. |
| 5 | Assign matching bases to materials/morphs/presets targeting each root. |
| 6 | Operator can keep/edit/delete/create every base and mapping. |

### C5. Multi-compat

Union all figure + product cues; do not collapse to one. s2 ~33% and **s3 ~28%** of Support assets had **>1** Compatibility.

### C6. ObjectCompatibilities (Scene ID) — hierarchy-aware proposals

**Scene ID** = `ObjectCompatibility/@VALUE` (selected object's node asset URI). **`REF`** = CompatibilityBase path. Its primary job is to resolve a selected scene object into the compatibility query used by **Filter by Context**. ContentType is independent.

| Step | Action |
|------|--------|
| 1 | Parse each loadable DUF's instantiated nodes, DSF references, and parent/bone hierarchy |
| 2 | Build exact Scene ID VALUE from the context-root node asset URI |
| 3 | Identify user-facing context roots; do not treat every child geometry as a separate target |
| 4 | Pair each confirmed root with its defining asset's CompatibilityBase REF |
| 5 | Preserve existing Support ObjectCompat as highest-trust evidence, while allowing operator edits |

| Situation | Confidence | Action |
|-----------|------------|--------|
| One DUF creates one DSF-backed root | High | Propose one base/mapping |
| Outfit preset loads shirt/pants/shoes that have independent loaders | — | Map the three pieces; no outfit-preset base/mapping |
| One DUF creates main prop + child geometries under root/bones | Medium | Propose one mapping for the main root |
| Child is independently useful for context filtering | Review | Operator promotes child and creates its mapping |
| Geometry exists but no DUF instantiates it as a context root | — | Do not map from inventory alone |
| Existing Support ObjectCompat | Highest | Pass through |

**Hard rule:** do not invent Scene ID from filename, ContentType, or an unreferenced package mesh. Association count follows confirmed context roots, not DUF count or DSF count.

**Operator rule:** show DUF → instantiated scene hierarchy → DSF/node/Scene ID and allow full create/edit/delete of CompatibilityBases and ObjectCompatibility associations. Empty confirmation is valid.

**Why exactness matters:** Browser resolves a Scene-tab selection through the node asset URI → compatibility base, and **follower/prop selections use exact seeds** (no hierarchy walk). `ObjectCompatibility/@REF`, the wearable `CompatibilityBase`, and sibling material `Compatibility` values must be **byte-identical** path strings. See `docs/METADATA_MODEL.md` → Runtime consumption.

---

## D. Quick decision flowchart (per `.duf`)

```
Read DUF (gunzip if 1F 8B)
  → feature set: asset_info.type, material extras[], path, filename tokens
        │
        ├─ material family? → A1 + A1b (uber_iray → /MDL; shader → Preset/Shader/MDL)
        ├─ wearable? → A1c CT fan-out + categories (default /Default/Wardrobe/Outfits)
        ├─ preset_simulation_settings? → Preset/Simulation-Settings
        ├─ scene / scene_subset? → A3 path class
        ├─ other A1? → refine morphs with filename
        ├─ else filename (A2) / path (A3)
        │
        └─ Categories[]:
              base from CT/path class (B1 / B3 / B4)
              + append token subcategories (B2) when filename/path hits
              (no token → do not invent By Function)
           Compatibilities[]: stock figures (C3) + package bases (C4)
           CompatibilityBase?: propose only for a context root (C2/C4)

Product-level (after asset pass):
  LoadGraphEvidence[]: DUF → instantiated nodes/parents/DSF Scene IDs
  ObjectCompatibilities[]: confirmed context roots → Scene ID VALUE + base REF (C6)
```

---

## E. Packages sampled

**Sample 1:** `IM00112919`, `IM00113436`, `IM00107609`, `IM00081967`, `IM00115173`, `IM00107901`*, `IM00070589`*, `IM00115392`, `IM00083810`, `IM00109833`, `IM00069881`, `IM00113370`, `IM00115077`, `IM00084161`*, `IM00113028`, `IM00093656`, `IM00114549`, `IM00112163`, `IM00113216`, `IM00091048`  

\* No Support DSX in zip (HDRI-oriented).

**Sample 2:** `IM00115750`, `IM00090863`, `IM00062627`, `IM00113017`, `IM00112156`, `IM00112791`, `IM00023359`, `IM00093426`, `IM00098160`, `IM00111835`, `IM00110292`, `IM00109574`, `IM00115189`, `IM00110821`, `IM00021848`, `IM00087698`, `IM00113595`, `IM00113358`, `IM00089878`, `IM00114018`

**Sample 3 (100):** `IM00110173`, `IM00093931`, `IM00089232`, `IM00115707`, `IM00024145`, `IM00111754`, `IM00112879`, `IM00113970`, `IM00112692`, `IM00089804`, `IM00099862`, `IM00111622`, `IM00107409`, `IM00093769`, `IM00022307`, `IM00110178`, `IM00112790`, `IM00115515`, `IM00084115`, `IM00093467`, `IM00082740`, `IM00093539`, `IM00112745`, `IM00091990`, `IM00089908`*, `IM00113089`, `IM00114898`, `IM00105666`, `IM00112581`, `IM00086584`*, `IM00115932`, `IM00057041`, `IM00093543`, `IM00114444`, `IM00114120`, `IM00110818`, `IM00101105`, `IM00112295`, `IM00087611`, `IM00107778`*, `IM00089557`, `IM00115682`, `IM00019538`, `IM00112047`, `IM00112288`, `IM00107608`, `IM00113759`, `IM00090298`, `IM00104371`, `IM00110499`, `IM00090127`, `IM00102904`, `IM00107758`*, `IM00101230`, `IM00020291`, `IM00048463`*, `IM00022656`, `IM00112783`, `IM00113387`, `IM00092274`, `IM00114130`, `IM00111382`, `IM00111565`, `IM00090323`, `IM00093217`, `IM00101563`, `IM00113748`, `IM00015843`, `IM00114083`, `IM00114288`, `IM00093663`, `IM00106225`, `IM00111219`, `IM00093883`, `IM00113138`, `IM00081339`, `IM00087199`, `IM00113756`, `IM00111257`, `IM00111958`, `IM00105694`, `IM00092504`, `IM00093546`, `IM00107771`*, `IM00111879`, `IM00113033`, `IM00112640`, `IM00069431`, `IM00111601`, `IM00092165`, `IM00109480`, `IM00113167`, `IM00111326`, `IM00101290`, `IM00070923`, `IM00112638`, `IM00112832`, `IM00115434`, `IM00110648`, `IM00113265`

\* No Support DSX (Studio/plugin installer or HDRI part zip).

---

## F. Next expansions

- [x] Second random 20 with multi-signal DUF extras + list stats  
- [x] Wearable as collection; category default `/Default/Wardrobe/Outfits`; path/filename fan-out  
- [x] Pose filename/path → By Function subcategory token table (best-effort; no invent without token)  
- [x] Sample 3: 100 DIM zips (stream-only) — new CTs (`preset_shader`, `preset_simulation_settings`, `preset_layered_image`); token hit/miss rates; `daz_brick`-alone ≠ anti-MDL  
- [x] Compatibility define vs reference: stock figures + product-scoped mint + package sibling assign (`METADATA_MODEL` + §C)  
- [x] Replace flat `data/**/*.dsf` correlation with hierarchy-aware context-root proposals and full standalone operator editing; preserve loader-specific choices and exact ownership for shared Scene IDs; canonical fixtures and live smokes accepted through TMBI-178  
- [ ] Expand graph/bone/vendor variants and negotiate the next tunable Scene ID rule schema (remaining TMBI-157..160)  
- [x] Rule-pack format locked (`docs/INFERENCE_RULE_PACK.md`); skeleton pack in `config/inference/`  
- [ ] Translate remaining matrix rows into `config/inference/` (skeleton covers a representative slice only)  
- [ ] Tokenizer: treat `_`/`-` as boundaries; add synonyms (`floating`→Flying, `lie_`→Laying)  
- [ ] Map `studio/material/...` beyond `uber_iray` / decide brick-only MDL policy  
- [x] Expand garment vocabulary → Wardrobe/Accessory/Outerwear leaves *(partial: Shirt/Dress/Skirt + existing Pant/Socks/…; more matrix rows still open — TMBI-76)*
- [ ] Deeper DUF figure/node refs for Compatibility  
- [ ] Held-out validation: infer vs Support DSX ground truth accuracy  
