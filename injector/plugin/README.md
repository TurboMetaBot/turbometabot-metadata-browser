# Injector review plugin

Daz Studio 6 plugin `dsp_turbometabot_injector.dll` — **separate** from root `plugin/TurboMetaBotGallery`.

**Working today:** connect → fetch draft → **explorer gallery** (tile+list, folder tree, sticky multi-select; red/yellow attention chrome) + **Input fields** panel (one-field dirty lock; Categories/Compat add+✕; path Browse… + autocomplete) + explicit **Save** (dirty fields onto frozen selection) + **close = submit** with soft attention prompt (Exit Anyway / Review) + skip audit. **Selection freeze** while dirty (TMBI-110). **Nested chrome** (TMBI-111..116): yellow on explorer or Input-fields parent; green on locked field section. Path pickers 117–125 Studio smoke PASS. Categories + ContentType = discovery-seeded stock lists; Compat keeps optional CMS Load.

**Next:** Studio smoke TMBI-126 (ContentType stock rebuild); then DIM zip.

**Telemetry (Daz log, category `TurboMetaBotInjector`):** always-on `[TMBI Lifetime]` + `[TMBI]` (IPC/save/submit/skips); gated `[DiagTrace]` via `IR.DIAG_TRACE_ENABLED` in the launcher. Standalone app log: `%LOCALAPPDATA%\TurboMetaBot\Injector\logs\tmbi-app-YYYYMMDD.log` (`[TMBI App]`).

**Not built yet:** tags field; Package Bases / Scene ID editor (TMBI-49); installed-base CMS lookup beyond Compat Load CMS….

**Attention laws:** `../docs/DesignContract.md` §0 · `config/inference/review_attention.yaml` · shared `tmbi/ReviewAttention` (rules via `hello_ack`).  
**Explorer / bulk-edit laws:** `../docs/DesignContract.md` §1.1.

**Read `../docs/PLUGIN_LIFETIME.md` before changing anything in this folder.**

| File | Role |
|------|------|
| `InjectorReviewDialog.*` | Explorer + Input fields; Save → `save_edits`; selection freeze; yellow parent + green field-section chrome; attention prompt on close; `shutdownReviewWindow()` |
| `InjectorAssetGalleryModel.*` | Custom list model; absolute sidecar thumbnails; attention roles |
| `InjectorAssetGalleryDelegate.*` | Tile painter + red/yellow attention chrome |
| `InjectorTagListEditor.*` | Categories/Compatibilities add + ✕ + Browse… + completer |
| `InjectorCategoryPaths.*` / `InjectorCategoryTreeDialog.*` | Stock Categories.txt browse + completer feed |
| `InjectorCompatibilityPaths.*` / `InjectorCompatibilityTreeDialog.*` | Compat tree (stock/CMS) |
| `InjectorContentTypePaths.*` / `InjectorPathBrowseDialog.*` | ContentType stock list + browse |
| `InjectorGalleryFilterProxy.*` | Folder filter + shared sort |
| `InjectorInstanceRegistry.*` | Host lifetime hooks |
| `TmbiDiagTrace.*` | `[DiagTrace]` log lines |
| `InjectorReview.dsa` | Thin launcher |

Bump `TMBI_INJECTOR_API_REV` in `version.h` when the QtScript surface changes.

```cmd
..\scripts\build-injector-plugin.bat
```

Close Studio before DLL deploy. See `docs/HANDOFF.md`.
