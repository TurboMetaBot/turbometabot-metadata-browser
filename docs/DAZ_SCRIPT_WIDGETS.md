DAZ Script Widget Reference
===========================

**Purpose:** Catalog of UI widgets available to DAZ Studio `.dsa` scripts — primarily for **dev probes** and historical reference. Product launcher (`TurboMetaBot.dsa`) is plugin-only (rev 109+).

**Product UI:** End users run **`TurboMetaBotBrowserDialog`** (native C++). Do not use this catalog to rebuild the product browser in script.

**Last updated:** 2026-07-29 (probe/historical catalog; product = native plugin)  
**Target runtime:** Daz Studio 6 (QtScript) — availability may differ by build; always probe before relying on a class.

**Related docs:**

- `docs/DesignContract.md` §§1–7 / §3 — **QtScript probe / historical** UI rules (not product law; product = §0 / §8.5)
- `docs/DAZ_SCRIPT_API_ERRATA.md` §4, §11 — observed Qt/UI failures and signal wiring
- `docs/HANDOFF.md` — plugin patterns; product launcher is plugin-only

**Sources in this repo:**

| Source | Path |
|--------|------|
| DAZ Script API Object Index | https://docs.daz3d.com/public/software/dazstudio/4/referenceguide/scripting/api_reference/object_index/start |
| SDK Interface Widget Classes | `reference/Daz Studio 6.25+ BETA SDK/docs/group___Widgets.html` |
| SDK Interface Components | `reference/Daz Studio 6.25+ BETA SDK/docs/group___Interface.html` |

---

## Critical rule: three widget layers

| Layer | Prefix | Script use |
|-------|--------|------------|
| **DAZ Script wrappers** | `Dz*` (Qt wrappers) | Primary API for `.dsa` UI — documented in DAZ Script Object Index |
| **DAZ-native C++ widgets** | `Dz*` (custom) | Documented in SDK; **may or may not** be constructable in script |
| **Raw Qt classes** | `Q*` | Partially exposed; version-dependent |

**SDK presence ≠ script availability.** Probe with:

```javascript
function probeClass(name) {
    try { return typeof eval(name) !== "undefined"; } catch (e) { return false; }
}
```

Do **not** assume Qt C++/PyQt parity. Methods like `setLayout` and `setWindowTitle` are often missing or behave differently.

---

## Tier 1 — Proven safe in probes (not used by product launcher)

Validated in **`scripts/probes/`** and aligned with `DesignContract.md` §3.2 (**probe/historical**). The product launcher does not construct script UI.

| Class | Purpose |
|-------|---------|
| `DzDialog` | Top-level modal/modeless window |
| `DzBasicDialog` | Dialog with Accept/Cancel/Apply/Help + vertical content area |
| `DzGroupBox` | Bordered group container |
| `DzLabel` | Text label; supports pixmap via `setPixmap` |
| `DzLineEdit` | Single-line text field |
| `DzPushButton` | Standard push/toggle button |
| `DzCheckBox` | Checkbox toggle |
| `DzComboBox` | Dropdown selection |
| `DzHBoxLayout` | Horizontal box layout |
| `DzVBoxLayout` | Vertical box layout |
| `DzGridLayout` | Grid layout |
| `DzCallBack` | Persistent signal handler (required for modeless dialogs in DS6) |
| `DzListView` | Multi-column scrollable list | **Dev fallback only** — list UX **not acceptable** as product gallery (DesignContract §8.5) |
| `DzListViewItem` | Row in `DzListView` | Used only when AssetView init fails |
| `DzAssetView` | CMS asset tile grid | **Historical / probes only** — requires global `AssetMgr` mutation; removed from product (rev 109) |

**Signal wiring (DS6):** Use `DzCallBack` via `App.getCallBackMgr()` — not `.connect()` JS slots — for button/combo actions that must survive after the launching script returns. See `docs/DAZ_SCRIPT_API_ERRATA.md` §11.

**ListView pattern (dev fallback only — not product UX):**

```javascript
var lv = new DzListView(dlg);
lv.addColumn("");                          // column 0 — thumbnail
lv.setColumnWidth(0, THUMB_SIZE + 8);
lv.addColumn("Pose");                      // column 1 — label
lv.header().visible = false;

var item = new DzListViewItem(lv);
item.setPixmap(0, pixmap);
item.setText(1, caption);
item.addDataItem("poseIdx", index);

// DzCallBack (not .connect):
//   clicked(DzListViewItem*)  → select
//   doubleClicked(DzListViewItem*,const QPoint&,int) → apply
```

---

## Tier 2 — Used successfully; probe first

| Class | Purpose | Project notes |
|-------|---------|---------------|
| `DzStyledImageLabel` | Label that auto-resizes an image | Paged-grid fallback cells only; SDK-native, not in DS4 script index |
| `DzScrollArea` | DAZ wrapper scroll area | Probed; manual scroll grids **failed** — do not use for primary gallery |
| `QScrollArea` | Scrollable viewport | **Failed** for manual thumbnail cell pools — unreliable in DS6 |
| `QScrollBar` | Manual scroll fallback | Legacy fallback path only |
| `DzTabWidget` | Tabbed container | Official script API |
| `DzTextEdit` | Multi-line text editor | Official script API |
| `DzTextBrowser` | Read-only HTML/rich text | Official script API |
| `DzColorWgt` | Color display/selection | Used in DAZ official UI samples |
| `DzMessageBox` | Information/question dialog | Official script API |
| `DzFileDialog` | File open/save dialog | Official script API |
| `DzColorDialog` | Color picker dialog | Official script API |
| `DzTimer` | Deferred UI updates | Probed in gallery widget probe list |

---

## Tier 3 — Avoid unless validated in target build

| Class / pattern | Risk |
|-----------------|------|
| `DzSpinBox` | Documented as missing in some DS6 builds (`DAZ_SCRIPT_API_ERRATA.md` §4.1) |
| `DzTreeView` | Not in official DAZ Script Object Index |
| `DzHBoxLayout` / `DzVBoxLayout` with wrong ctor args | Throws *Illegal argument(s) handed to constructor* |
| `setLayout`, `setWindowTitle` | Often missing on script widgets |
| Raw `QListWidget` / `QListView` + Qt models | **Failed** in DS6 — text soup, missing icons/scroll; use `DzListView` instead |
| Manual thumbnail grid + scroll container | **Failed** — use `DzListView` for scrollable pose lists |
| Pane/docking classes (`DzPane`, `DzDockWindow`, etc.) | C++ plugin infrastructure; unlikely usable from simple scripts |
| Property editor widgets (`Dz*PropertyWgt`) | Tied to `DzProperty` objects; finicky in script |

---

## DAZ Script widgets (official Object Index)

All inherit from `DzWidget` unless noted. Full alphabetical index: [Object Index](https://docs.daz3d.com/public/software/dazstudio/4/referenceguide/scripting/api_reference/object_index/start).

### Base classes

| Class | Purpose |
|-------|---------|
| `DzWidget` | Abstract base for all script widgets |
| `DzLayout` | Abstract layout base |
| `DzBoxLayout` | Horizontal/vertical box layout base |
| `DzHBoxLayout` | Horizontal box layout |
| `DzVBoxLayout` | Vertical box layout |
| `DzGridLayout` | Grid layout |

### Dialogs & message boxes

| Class | Purpose |
|-------|---------|
| `DzDialog` | Top-level modal/modeless window |
| `DzBasicDialog` | Dialog with built-in action buttons + content layout |
| `DzColorDialog` | Color picker dialog |
| `DzFileDialog` | File open/save dialog |
| `DzMessageBox` | Information/question message box |

### Buttons & toggles

| Class | Purpose |
|-------|---------|
| `DzButton` | Abstract button base |
| `DzPushButton` | Standard push/toggle button |
| `DzCheckBox` | Checkbox toggle |
| `DzRadioButton` | Radio button |
| `DzButtonGroup` | Mutual exclusion group for radio buttons |

### Text input & selection

| Class | Purpose |
|-------|---------|
| `DzLineEdit` | Single-line text field |
| `DzTextEdit` | Multi-line text editor |
| `DzComboBox` | Dropdown selection |
| `DzComboEdit` | Line edit + button + menu compound |
| `DzDateEdit` | Date picker |
| `DzDateTimeEdit` | Date/time picker |
| `DzTimeEdit` | Time picker |
| `DzListBox` | Simple list box |
| `DzListView` | Multi-column/icon list view |
| `DzListViewItem` | Item in a `DzListView` |
| `DzCheckListItem` | Checkable list item |

### Labels & display

| Class | Purpose |
|-------|---------|
| `DzLabel` | Text label |
| `DzLCDNumber` | LCD-style numeric display |
| `DzHeader` | Section header |
| `DzTextBrowser` | Read-only HTML/rich text browser |
| `DzInfoDivider` | Labeled divider line |

### Sliders & dials

| Class | Purpose |
|-------|---------|
| `DzSlider` | Base slider/spinner with editable text |
| `DzIntSlider` | Integer infinite slider |
| `DzFloatSlider` | Float infinite slider |
| `DzEnumSlider` | Slider showing string labels instead of numbers |
| `DzDial` | Rotary dial control |

### Containers & navigation

| Class | Purpose |
|-------|---------|
| `DzGroupBox` | Bordered group container |
| `DzHGroupBox` | Horizontal group box variant |
| `DzVGroupBox` | Vertical group box variant |
| `DzTabWidget` | Tabbed container |
| `DzScrollArea` | Scrollable viewport for a child widget |
| `DzScrollView` | *(deprecated)* older scroll container |
| `DzSplitter` | Resizable split pane |
| `DzDynamicDividerWgt` | Auto-resizing divider bar |

### Menus

| Class | Purpose |
|-------|---------|
| `DzMenu` | Menu bar / context menu |
| `DzPopupMenu` | Popup menu |
| `DzPersistentMenu` | Persistent menu base |

### DAZ-specific script widgets

| Class | Purpose |
|-------|---------|
| `DzColorWgt` | Color display/selection/adjustment |
| `DzNodeSelectionComboBox` | Scene node picker (combo style) |
| `DzPathComboBox` | File/directory path combo |
| `DzPropertySelectionComboBox` | Property picker combo |
| `DzPropertyGroupTree` | Property group tree view |
| `DzUIPopUpWgt` | Popup widget container |
| `DzUiWidget` | Generic UI widget wrapper |
| `DzDesktopWidget` | Desktop/multi-screen widget |
| `Dz3DViewport` | 3D viewport widget |
| `DzGuidePage` | Guide/help page widget |
| `DzInfoTabs` | Info tab container |

### Supporting types (not widgets, used with UI)

| Class / type | Purpose |
|--------------|---------|
| `DzCallBack` | Persistent signal handler |
| `DzStyle` | Style metrics via `App.getStyle()` |
| `DzTimer` | Timer for deferred updates |
| `Pixmap`, `Color`, `Font`, `Point`, `Size`, `Rect`, `Palette`, `Image` | Value types for widget properties |

### `DzWidget` direct subclasses (from script API)

Per [DzWidget docs](https://docs.daz3d.com/public/software/dazstudio/4/referenceguide/scripting/api_reference/object_index/widget_dz):

`DzButton`, `DzColorWgt`, `DzComboBox`, `DzComboEdit`, `DzDateTimeEdit`, `DzDial`, `DzDialog`, `DzDynamicDividerWgt`, `DzEnumSlider`, `DzFloatSlider`, `DzGroupBox`, `DzHeader`, `DzIntSlider`, `DzLabel`, `DzLCDNumber`, `DzLineEdit`, `DzNodeSelectionComboBox`, `DzPathComboBox`, `DzPopupMenu`, `DzPropertySelectionComboBox`, `DzScrollArea`, `DzScrollView` (deprecated), `DzSplitter`, `DzTabWidget`, `DzTextEdit`, `DzUiWidget`

`DzButton` is inherited by: `DzCheckBox`, `DzPushButton`, `DzRadioButton`

---

## SDK Interface Widget Classes (C++ DAZ-native)

From `reference/Daz Studio 6.25+ BETA SDK/docs/group___Widgets.html`. Custom DAZ widgets — construct in script only after probing.

| Class | Description |
|-------|-------------|
| `DzBoolButton` | Push button with on/off state |
| `DzBusyButton` | Button with busy animation |
| `DzCollapsibleGroupBox` | Checkable group box that shows/hides children |
| `DzColorWgt` | Color display/select/adjust |
| `DzComboEdit` | LineEdit + PushButton + Menu compound |
| `DzElidedLabel` | Label with text elision |
| `DzEnumSlider` | String-labeled integer slider |
| `DzFileComboBox` | File path list combo |
| `DzFileIOPresetWidget` | File I/O preset selector |
| `DzFloatSlider` | Infinite float slider with nudge arrows |
| `DzImageMenuButton` | Image selection/loading button |
| `DzIntSlider` | Infinite int slider with nudge arrows |
| `DzMappedDirectoryComboEdit` | Mapped content directory combo |
| `DzMouseButton` | Button that tracks mouse moves |
| `DzNodeBtn` | Scene node selection button |
| `DzNodeMenu` | Node selection combo |
| `DzNodeSelectionInterface` | Node selection interface |
| `DzOptionsBtn` | Small options-menu button |
| `DzPopIconButton` | Multi-mode icon button |
| `DzPopUpWidget` | Popup widget display |
| `DzSimpleColorWgt` | Simple color display/select |
| `DzSlider` | Base slider/spinner widget |
| `DzStaticBrowser` | HTML text browser |
| `DzStyledButton` | Styled push button (four button styles) |
| `DzStyledImageLabel` | Label that auto-resizes an image |
| `DzStyledLabel` | Styled label |
| `DzStyledWidget` | Generic styled widget base |
| `IDzAffectedListSupplier` | Interface (not a widget) |

---

## SDK Interface Components (additional widget-like classes)

From `reference/Daz Studio 6.25+ BETA SDK/docs/group___Interface.html`. Mostly internal pane/plugin UI; probe before use in scripts.

### Buttons & bars

`DzBarButton`, `DzButtonBar`, `DzDropButton`, `DzIconPushBtn`, `DzMenuButton`, `DzDividerBar`, `DzFilterNavigationBar`

### Dialogs

`DzAdvancedNodePropertyEditorDlg`, `DzCreateNewItemDlg`, `DzNodeDlg`, `DzButtonMessageBox`

### Tabs

`DzTabBar`, `DzStyledTabBar`, `DzExtendedTabWidget`

### Lists & trees

`DzNodeListView`, `DzPropertyListView`, `DzPathItemModel`

### Property editor widgets

`DzBasicPropertyWgt`, `DzBoolPropertyWgt`, `DzColorPropertyWgt`, `DzEnumPropertyWgt`, `DzFloatPropertyWgt`, `DzIntPropertyWgt`, `DzNumericPropertyWgt`, `DzStringPropertyWgt`, `DzFilePropertyWgt`, `DzImagePropertyWgt`, `DzNodePropertyWgt`, `DzSkeletonPropertyWgt`, `DzNumericNodePropertyWgt`

Styled variants: `DzStyledBoolPropertyWgt`, `DzStyledColorPropertyWgt`, `DzStyledEnumPropertyWgt`, `DzStyledFilePropertyWgt`, `DzStyledFloatPropertyWgt`, `DzStyledFloat2PropertyWgt`, `DzStyledFloat3PropertyWgt`, `DzStyledFloatCardPropertyWgt`, `DzStyledFloatColorPropertyWgt`, `DzStyledImagePropertyWgt`, `DzStyledIntPropertyWgt`, `DzStyledInt2PropertyWgt`, `DzStyledNodePropertyWgt`, `DzStyledNumericPropertyWgt`, `DzStyledNumericNodePropertyWgt`, `DzStyledPropertyWgt`, `DzStyledSkeletonPropertyWgt`, `DzStyledStringPropertyWgt`

### Panes & docking

`DzPane`, `DzPagedPane`, `DzSubPane`, `DzWidgetSubPane`, `DzPaneGroup`, `DzDockArea`, `DzDockAreaColumn`, `DzDockBar`, `DzDockWindow`, `DzMainWindow`

### Presets & misc

`DzPresetWidget`, `DzOptionsFrame`, `DzTipPage`, `DzStoreTab`, `DzFileMetaTab`, `DzRenderView`, `DzRHIRenderProgress`

---

## Raw Qt classes (partial script exposure)

Probed in `scripts/phase2/pose_browser.dsa` (`PB.probeGalleryWidgets`).

| Class | DS6 project status |
|-------|-------------------|
| `QScrollArea` | Available — thumbnail gallery scrolling |
| `QScrollBar` | Available — manual scroll fallback |
| `QListWidget` | Probed; availability varies |
| `QListWidgetItem` | Probed; availability varies |
| `QListView` | Probed |
| `QIcon` | Probed |
| `QSize` | Probed |
| `QTimer` | Probed |

**Not in official script index (often missing):** `DzSpinBox`, `DzTreeView`, and many standard Qt widget methods.

---

## Layout patterns (DAZ-safe)

From `DesignContract.md` §3.3 (**probe/historical**) and DAZ Script API:

1. Create layout with the **exact constructor signature** DAZ supports (parent widget or parent layout).
2. Add widgets via `addWidget()` / `addLayout()` on the layout object.
3. Do **not** call `setLayout()` on widgets unless verified — often absent in script bindings.
4. For `DzBasicDialog`, use `addWidget()` / `addLayout()` on the dialog itself; use `getWidget()` for geometry/size hints.
5. Manual geometry via `setGeometry(x, y, w, h)` is reliable for modeless dialogs (used extensively in pose browser).

**Example (vertical dialog content):**

```javascript
var dlg = new DzBasicDialog();
var wgt = new DzLineEdit(dlg);
dlg.addWidget(wgt);
dlg.caption = "Input";
if (dlg.exec()) { /* read wgt.text */ }
```

---

## Widget probe snippet (run in DAZ Script IDE)

Use to build a version-specific availability matrix:

```javascript
(function () {
    var names = [
        // Tier 1
        "DzDialog", "DzBasicDialog", "DzGroupBox", "DzLabel", "DzLineEdit",
        "DzPushButton", "DzCheckBox", "DzComboBox", "DzHBoxLayout", "DzVBoxLayout",
        "DzGridLayout", "DzCallBack",
        // Tier 2
        "DzStyledImageLabel", "DzScrollArea", "DzListView", "DzTabWidget",
        "DzTextEdit", "DzTextBrowser", "DzColorWgt", "DzMessageBox",
        // Tier 3 / Qt
        "DzSpinBox", "DzTreeView", "QScrollArea", "QScrollBar",
        "QListWidget", "QListWidgetItem", "QListView", "QTimer"
    ];
    var ok = [], missing = [];
    for (var i = 0; i < names.length; i++) {
        try {
            if (typeof eval(names[i]) !== "undefined") ok.push(names[i]);
            else missing.push(names[i]);
        } catch (e) { missing.push(names[i]); }
    }
    print("Available: " + ok.join(", "));
    print("Missing: " + missing.join(", "));
})();
```

---

## Widgets used in legacy script UI (removed from product rev 109)

Historical reference — pre-rev 109 `pose_browser.dsa` built a modeless `DzDialog`. Current launcher is plugin-only.

| Widget | Role |
|--------|------|
| `TurboMetaBotBrowserDialog` | **Product** metadata browser (native plugin — not a DzWidget) |
| `DzDialog` | Legacy modeless browser window (pre-rev 109) |
| `DzLabel` | Status line, gallery footer info (`lblGalleryInfo`) |
| `DzPushButton` | Actions; paged-grid thumb overlays (probe only) |
| `DzLineEdit` | Category filter text (legacy script UI) |
| `DzCheckBox` | Subcats / match-figure toggles (legacy script UI) |
| `DzComboBox` | Category selection (legacy script UI) |
| `DzGroupBox` | **Category Search** section (legacy script UI) |
| `DzAssetView` | Tiled CMS gallery — **legacy script UI only** (probes / pre-rev 109) |
| `DzListView` | Dev fallback only when AssetView unavailable — list UX not product |
| `DzListViewItem` | List fallback rows |
| `DzStyledImageLabel` | Paged-grid fallback thumbnail cells |
| `Pixmap` | Thumbnail images for list rows (`makePixmapForPose`) |
| `DzCallBack` | All button/combo/list-view signal wiring |

**Not used for primary gallery (failed or superseded):** `QScrollArea`, `QListWidget`, raw `QListView`, manual scroll + cell pool.
