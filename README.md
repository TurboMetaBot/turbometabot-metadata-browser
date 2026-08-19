# TurboMetaBot

This repository hosts **two separate products** under one Git history and one C++/Qt 6.10.3 toolchain:

| Product | Location | What it is |
|---------|----------|------------|
| **Metadata Browser** | Root `plugin/`, `docs/`, `scripts/`, `releases/` | Daz Studio gallery for installed Smart Content (shipping) |
| **Injector** | [`injector/`](injector/) | Creates Smart Content metadata + DIM packages for third-party zips (App Scene ID gate; live DIM install still last — see `injector/docs/HANDOFF.md`) |

They share the Daz SDK under `reference/` and shared research docs under root `docs/` (CMS schema, DAZ Script notes). They do **not** share colliding paths: Injector files never go under root `plugin/`, root `docs/` product law, or `releases/`. Releases remain **separate** zip artifacts.

---

# TurboMetaBot Metadata Browser

**First public beta** · **File version:** 1.0.5.2 · **Daz Studio:** 6.x (Windows x64) · **License:** [GNU GPL v3](LICENSE)

## What this is

**TurboMetaBot Metadata Browser** is a floating window for Daz Studio 6 that lets you browse your installed Smart Content the way you already think about it — by **category**, with **thumbnail tiles**, then load or convert poses and other assets onto the figure in your scene.

It is built for large libraries (tens or hundreds of thousands of assets). Pick a category under **Default**, hit **Scan Category**, and scroll a grid of CMS thumbnails instead of fighting Smart Content’s default page size. You can open more than one browser at once, minimize each to a small floater, filter by the selected figure, sort the gallery, and narrow results by name.

**Platform:** Windows x64 only. This release was developed and tested for **Daz Studio 6 on 64-bit Windows**. macOS is not supported; we have not scoped or tested a Mac build.

## Highlights

- **Category tree from Default** — same Smart Content category hierarchy you know; expand and scan the branch you care about
- **Scrollable thumbnail gallery** — labeled tiles in one continuous view, sized for big categories
- **Filter to your figure** — by default, scans prefer assets compatible with the selected scene figure (optional figure list too)
- **Sort on scan** — choose how the gallery is ordered when you scan (name, dates, product info, and so on)
- **Filter by name…** — after a scan, type to narrow tiles; use `&&` for AND and `||` for OR
- **Load / Convert & Apply** — load from the footer or double-click; Convert & Apply and Content Library browse from the tile right-click menu (Convert needs Premier / Pose Convertor as usual)
- **Multiple windows** — **New Instance** for a second browser; name each instance; minimize to a compact floater that stays with Daz
- **Easy relaunch** — run **`TurboMetaBot.dsa`** again to bring the main window forward instead of opening a duplicate

## Demo

Watch a short walkthrough: [TurboMetaBot Metadata Browser demo](https://www.youtube.com/watch?v=akKh8KvJqkc)

## Download

Download the ready-to-install Windows x64 package (no build required):

**[TurboMetaBot-Metadata-Browser-v1.0.5.2-win64.zip](https://github.com/TurboMetaBot/turbometabot-metadata-browser/releases/download/v1.0.5.2/TurboMetaBot-Metadata-Browser-v1.0.5.2-win64.zip)**

It includes:

| File | Purpose |
|------|---------|
| `dsp_turbometabot_metadata.dll` | Daz Studio 6 plugin |
| `TurboMetaBot.dsa` | Launcher script |
| `TurboMetaBot.png` | Content Library icon (keep beside the script) |
| `TurboMetaBot.tip.png` | Content Library tip/thumbnail (keep beside the script) |
| `figure_filter_list.json` | Optional figure list for “Filter to figure list” |
| `README.md` | Install notes |

Same package is also listed on the [Releases](https://github.com/TurboMetaBot/turbometabot-metadata-browser/releases/latest) page.

## Install

1. **Close Daz Studio.**
2. Unzip the download package.
3. Copy **`dsp_turbometabot_metadata.dll`** to:
   `C:\Program Files\DAZ 3D\DAZStudio6\plugins\`
4. Copy **`TurboMetaBot.dsa`**, **`TurboMetaBot.png`**, **`TurboMetaBot.tip.png`**, and **`figure_filter_list.json`** into My Library, e.g.:
   `Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\`
   (Keep the `.png` files beside the `.dsa` so Daz shows the correct icon and tip image.)
5. Edit **`TurboMetaBot.dsa`**: set **`PB.FIGURE_LIST_JSON_PATH`** to your `figure_filter_list.json` path (forward slashes), or leave empty if unused. For a remote CMS, set **`PB.CMS_HOST`** only — port `17237`, database `Content`, and user `dzcms` are already filled in. Daz must already use that same Content database.
6. Restart Daz Studio. Run **`TurboMetaBot.dsa`**.

## Build (developers)

**Metadata Browser plugin:**

```cmd
scripts\build-plugin-release.bat
```

Requires a local Daz Studio 6 SDK and Qt 6 (see [`plugin/README.md`](plugin/README.md)). The SDK is **not** redistributed with this project.

**Injector** (separate product under [`injector/`](injector/)):

```cmd
scripts\build-injector.bat
```

Builds `TurboMetaBotInjector.exe`. The Injector review plugin builds when the Daz SDK is present under `reference/` (same requirement as the Browser).

## License

Copyright (c) 2026 TurboMetaBot contributors. Licensed under the **GNU General Public License v3.0** — see [`LICENSE`](LICENSE).

Daz Studio and the Daz Studio SDK are products of Daz 3D, Inc., and are not covered by this license.
