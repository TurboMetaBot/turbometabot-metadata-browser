# TurboMetaBot Metadata Browser — Native Plugin

C++ Daz Studio 6 SDK plugin: scrollable CMS thumbnail grid, category scan, sort, and filters without mutating global `AssetMgr` settings.

**Product UI:** `TurboMetaBotBrowserDialog` (API rev **159**, file **v1.0.5.2**)

**Shipped DLL:** `dsp_turbometabot_metadata.dll`

## Script API (QtScript)

```javascript
// Launcher (TurboMetaBot.dsa) — preferred entry point
TurboMetaBotBrowserDialog.launchPrimaryBrowser(figureListConfigPath);

// Or from probes / dev:
var browser = new TurboMetaBotBrowserDialog();
browser.showBrowser();
```

Widget: `TurboMetaBotGalleryWidget` (low-level; prefer the dialog)

**GUIDs (unchanged):** Gallery `A7B3C901-…` · Dialog `B8C4D012-…`

## Build

Release (product):

```cmd
scripts\build-plugin-release.bat
```

Output: `releases/v1.0.5.2/dsp_turbometabot_metadata.dll`  
CMake target: `turbometabot_metadata`

Dev probe build: `scripts/build-plugin.bat`

Source: `plugin/TurboMetaBotGallery/`

## Behavior (v1.0.5.2)

- Category tree: **`Default`** and all descendant CMS paths; only **`Default`** expanded on open
- Window title: **TurboMetaBot Metadata Browser**
- All scans: Tier B SQL (`CategoryContent` scope)
- Gallery sort reorder: CMS SQL; temp table when path count >30K (PostgreSQL bind limit)
- Text filter: debounced tile labels; **`&&`** AND, **`||`** OR; cleared on Scan Category
- Multi-instance: **New Instance** + editable instance labels on compact floaters
- Gallery rebind uses container swap (no in-place clear on live bound containers)
- Container teardown uses refcount-correct synchronous release (`setContainer(null)` + `deleteIfNotReferenced()` — see `docs/DAZ_SCRIPT_API_ERRATA.md` §13.7)
- Launcher: **`TurboMetaBot.dsa`** calls **`launchPrimaryBrowser()`**; re-run focuses existing window
- Optional remote CMS: stock `PB.CMS_PORT`/`PB.CMS_DATABASE`/`PB.CMS_USER` ship as `17237` / `Content` / `dzcms`. Leave **`PB.CMS_HOST` empty** for a normal local install; set only the host for a remote CMS (API rev **159**)
- Application exit: registry closes all browser windows when Daz shuts down
- Main-window minimize: registry hides/restores all instances with saved geometry
- Compact floaters: always-on-top above Daz while our process owns OS foreground; all instances drop behind other apps when not
- Narrow window: gallery shrinks to one tile column; toolbar clips horizontally
- Tile right-click: **Convert & Apply**, **Show Asset in Content Library**

See `docs/HANDOFF.md` and `docs/SOW.md`.

## License

GNU GPL v3 — see [`LICENSE`](../LICENSE) at the repository root.
