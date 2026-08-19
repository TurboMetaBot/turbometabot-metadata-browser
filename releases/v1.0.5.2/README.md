# TurboMetaBot Metadata Browser v1.0.5.2

**Public beta** · **File version:** 1.0.5.2 · **API rev:** 159 · **Daz Studio:** 6.x (Windows x64) · **License:** GNU GPL v3

## What this is

**TurboMetaBot Metadata Browser** is a floating window for Daz Studio 6 that lets you browse your installed Smart Content the way you already think about it — by **category**, with **thumbnail tiles**, then load or convert poses and other assets onto the figure in your scene.

It is built for large libraries (tens or hundreds of thousands of assets). Pick a category under **Default**, hit **Scan Category**, and scroll a grid of CMS thumbnails instead of fighting Smart Content’s default page size. You can open more than one browser at once, minimize each to a small floater, filter by the selected figure, sort the gallery, and narrow results by name.

**Platform:** Windows x64 only. This release was developed and tested for **Daz Studio 6 on 64-bit Windows**. macOS is not supported; we have not scoped or tested a Mac build.

## What’s new in 1.0.5.2

- **Remote CMS:** gallery scan can use a PostgreSQL Content database on another host. Leave `PB.CMS_HOST` empty for a normal local Daz CMS. If your CMS is remote, set only the host — port `17237`, database `Content`, and user `dzcms` are already filled in. Daz itself must already be using that same Content database.
- Parses Daz `postgresql://…` DSNs and no longer overwrites a remote DSN port with a leftover local ContentCluster.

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

## Package contents

| File | Purpose |
|------|---------|
| `dsp_turbometabot_metadata.dll` | Daz Studio 6 plugin |
| `TurboMetaBot.dsa` | Launcher script |
| `TurboMetaBot.png` | Content Library icon (keep beside the script) |
| `TurboMetaBot.tip.png` | Content Library tip/thumbnail (keep beside the script) |
| `figure_filter_list.json` | Optional figure list for “Filter to figure list” |

## Install

1. **Close Daz Studio.**
2. Unzip the Windows x64 package (or copy files from this folder).
3. Copy **`dsp_turbometabot_metadata.dll`** to:
   `C:\Program Files\DAZ 3D\DAZStudio6\plugins\`
4. Copy **`TurboMetaBot.dsa`**, **`TurboMetaBot.png`**, **`TurboMetaBot.tip.png`**, and **`figure_filter_list.json`** into My Library, e.g.:
   `Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\`
   (Keep the `.png` files beside the `.dsa` so Daz shows the correct icon and tip image.)
5. Edit **`TurboMetaBot.dsa`**: set **`PB.FIGURE_LIST_JSON_PATH`** to your `figure_filter_list.json` path (forward slashes), or leave empty if unused. For a remote CMS, set **`PB.CMS_HOST`** only — port `17237`, database `Content`, and user `dzcms` are already filled in. Daz must already be using that same Content database.
6. Restart Daz Studio. Run **`TurboMetaBot.dsa`**. Confirm the log shows API rev **159**.

## Build (developers)

```cmd
scripts\build-plugin-release.bat
```

Requires a local Daz Studio 6 SDK and Qt 6 (see `plugin/README.md`). The SDK is **not** redistributed with this project.

Staged output: `releases/v1.0.5.2/`

## License

Copyright (c) 2026 TurboMetaBot contributors. Licensed under the **GNU General Public License v3.0** — see the repository root `LICENSE`.

Daz Studio and the Daz Studio SDK are products of Daz 3D, Inc., and are not covered by this license.
