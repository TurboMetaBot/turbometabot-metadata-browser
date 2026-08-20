# Plugin lifetime law — TurboMetaBot Injector

**Status:** product law for `injector/plugin/`. Applies to every window, model, and SDK object the Daz plugin creates.

The plugin's review dialog and ordinary Compatibility picker dialogs are subject to this law. The authoritative CompatibilityBase / Package Bases / Scene ID mapping editor is standalone-app-only (TMBI-159); do not reintroduce a duplicate plugin editor. TMBI-181/182 makes the plugin's confirmed CompatibilityBase display selectable/copyable but read-only and outside edit chrome. Never show a modal merely because that display receives focus or selection: the repeating focus/modal failure is TMBI-180, and direct workaround work is paused in favor of removing the edit interaction.

These rules are **carried from the TurboMetaBot Metadata Browser**, which paid for them with roughly fifty API revisions of crash-to-desktop, orphan-window, and use-after-free fixes (Browser API rev 13 → 158). They are not theory. Do not relitigate a rule without reading the Browser evidence first.

**Evidence (repo root, Browser-owned — read, do not duplicate):**

- `../docs/DAZ_SCRIPT_API_ERRATA.md` §13 — native plugin patterns (§13.1 plugin-only UI, §13.3 shutdown vs user close, §13.7 refcount container lifecycle)
- `../docs/HANDOFF.md` — "Failed approaches" G7–G21 / S1–S2, "Resolved (rev 102–105) — do not reintroduce", "Safe rules for new features"
- `../docs/DesignContract.md` §8.5 — no global host-state mutation

---

## 1) Creation

| # | Rule | Why (Browser evidence) |
|---|------|------------------------|
| 1.1 | **C++ creates and owns every window.** The launcher `.dsa` calls a static entry (`InjectorReviewDialog.launchReviewDialog()`); it never stores the dialog on `App.*`. | Script-owned dialogs were GC'd out from under the plugin, and re-running the launcher spawned duplicates. Browser removed the script UI path at rev 109 and added `launchPrimaryBrowser()`. |
| 1.2 | **Provide an instance fallback** (`openReviewDialog()`) beside every static `Q_INVOKABLE`. | DS6 QtScript does not reliably expose static `Q_INVOKABLE` on custom plugin classes (Browser rev 110). |
| 1.3 | **A throwaway dialog disposes of itself.** `openReviewDialog()` shuts itself down when another window is already open. | Browser's probe path left empty dialogs alive until `deleteAtShutdown` — still an open "known leftover" over there. |
| 1.4 | **Parent to `DzMainWindow`.** Resolve via `dzApp->getInterface()`; never construct top-level with `parent=nullptr`. | `parent=nullptr` + `Qt::Window` left the Injector review dialog on screen after Studio's main window closed, and delayed process exit (2026-08-05). |
| 1.5 | **Register with `InjectorInstanceRegistry` in the constructor** and call `DzApp::deleteAtShutdown(this)`. | Registry is the only thing that knows what to tear down; `deleteAtShutdown` is belt-and-suspenders for paths the registry misses. |
| 1.6 | **Expose an API revision** (`getPluginApiRevision()`) and have the launcher gate on it. Prefer the **instance** method — DS6 QtScript does not expose static `Q_INVOKABLE` on custom plugin classes. | 2026-08-06 smoke: `productApiRevision()` static returned nothing → launcher logged `API rev -1`. Same lesson as Browser rev 110. |

## 2) Modality and window flags

| # | Rule | Why |
|---|------|-----|
| 2.1 | **Never modal.** `setModal(false)`; never `exec()`, never `Qt::ApplicationModal`, never `WA_ShowModal`. | The operator reviews metadata *while* using Studio (scene selection drives compatibility evidence). A modal window deadlocks that workflow. |
| 2.2 | **`Qt::WA_QuitOnClose = false`.** | A plugin window must never be the window whose close decides host exit. |
| 2.3 | **Use `Qt::Window` with explicit hints**, including `WindowMinimizeButtonHint` and `WindowMaximizeButtonHint`. Do not use `Qt::Tool`. | `Qt::Tool` title bars on Windows omit minimize. Browser used `Qt::Tool` at rev 13 for focus and had to replace it. |
| 2.4 | **Set a `minimumSize`.** | Browser rev 124–125: an unconstrained gallery could be dragged narrower than one tile and the toolbar collapsed instead of clipping. |

## 3) Teardown

**The host reaches plugins through four unordered paths.** Hook all of them, funnel into one idempotent routine:

| Path | Connection |
|------|------------|
| `dzApp::closing()` | Direct → mark flag; Queued → run teardown |
| `QCoreApplication::aboutToQuit` | Direct → mark flag; Queued → run teardown |
| `DzMainWindow` `destroyed()` | Direct → mark flag; Queued → run teardown |
| `DzMainWindow` `QEvent::Close` (event filter) | synchronous mark + teardown |

| # | Rule | Why |
|---|------|-----|
| 3.1 | **One `m_shuttingDown` guard, checked first in every slot, handler, and drain loop.** | Re-entrant socket/teardown callbacks crashed both products. Injector already hit this: `onSocketDisconnected` fired during teardown. |
| 3.2 | **Distinguish user close from application exit.** User close → `hide()` + `setParent(nullptr)` + `deleteLater()`. Application exit → `setParent(nullptr)` then synchronous `delete` by the registry, **never** `deleteLater()`. | At exit the event loop may never run another pass, so deferred deletes never execute — orphan windows and hung process exit. |
| 3.2b | **`closing()` / `aboutToQuit` teardown must be `Qt::DirectConnection` (synchronous).** Do not QueuedConnection-finish and hope the event loop turns before Plugin Manager unload. | 2026-08-06 smoke: Studio runs cleanup synchronously through "Shutting down Plugin Manager" before "Deleting Main Window". A queued finish can run after the DLL is gone. |
| 3.2c | **Registry owns destruction — do not also call `DzApp::deleteAtShutdown(this)`.** Competing owners produce dangling deletes during Plugin Manager / Main Window teardown. | 2026-08-06 smoke: `QObject::disconnect: Unexpected nullptr parameter` ×2 at "Deleting Main Window" + ~10s exit hang with both owners registered. |
| 3.3 | **`closeEvent` ignores the event and routes to `requestReviewClose()`** — except during application shutdown, where it accepts. | Gives one place for "close = submit confirmed edits" and keeps the destroy decision in C++. Browser `closeEvent` does exactly this. |
| 3.4 | **Never call `close()` from a destructor.** Destructors only release resources (socket, registration). | `close()` dispatches `closeEvent` during destruction and can queue a second delete via `deleteLater()`. |
| 3.5 | **Never run native cleanup from script close handlers.** Unwire in C++ before Qt destroys the main window. | Browser S1/S2 and G12: script namespaces are already gone at exit → `TypeError`, `QObject::disconnect: Unexpected nullptr parameter`. |
| 3.6 | **Disconnect each named signal** (`disconnect(socket, &QLocalSocket::readyRead, this, &…)`). Do not call `socket->disconnect(this)` / `(signal=nullptr)` overloads during teardown. | The `(signal=nullptr)` form is exactly what logs `QObject::disconnect: Unexpected nullptr parameter`. |
| 3.7 | **Tear down every registered window, visible or not.** | A hidden window still holds a pipe socket and still delays process exit. |
| 3.8 | **Wait for in-flight work before destroying** (registry re-posts `finishApplicationShutdown` while a job is active). | Browser rev 136: destroying mid-scan crashed exit. Injector equivalent: an in-flight submit or thumbnail load. |

## 4) Memory management

| # | Rule | Why |
|---|------|-----|
| 4.1 | **`QPointer` for any non-owning handle to a QObject you keep across event-loop turns.** The registry stores `QList<QPointer<InjectorReviewDialog>>`. | Browser G20 / rev 153–156: raw pointers to objects destroyed by someone else's unref → use-after-free CTD, and a rollback holding a raw container pointer. |
| 4.2 | **Null a raw pointer before releasing the last reference.** Release can destroy the object synchronously and re-enter your code. | Browser rev 153. |
| 4.3 | **Owned members: value or `unique_ptr`, not raw `new`/`delete` pairs.** `Framing` is a value member. | Every manual `delete` in a destructor is a leak or double-free waiting on the next refactor. |
| 4.4 | **Release models before the containers/data they reference.** | Browser rev 154 / G21: models hold counted refs; releasing containers first left them retained. |
| 4.5 | **Release synchronously, and log it.** No idle timers, no batched deferred cleanup. | Browser rev 150–151 (rejected): deferred cleanup froze the UI on close and made lifecycle bugs undiagnosable. |
| 4.6 | **When Daz SDK objects appear in this plugin** (`DzAsset`, compatibility lookups), re-read errata §13.2 and §13.7 before storing them. Use `DzAssetHandle`, never raw `DzAsset*` in a `DzAssetList`; release SDK containers via `setContainer(null)` + `deleteIfNotReferenced()`, never `delete` / `deleteLater()` / `setParent(nullptr)`. | Browser G11, G14–G16, G18. |

## 5) Garbage collection / script boundary

| # | Rule | Why |
|---|------|-----|
| 5.1 | **Nothing the plugin needs may live only in QtScript.** No `App.<key> = dialog` handles. | Injector's first launcher needed `App.tmbiInjectorReviewDialog` precisely because the dialog was script-created; C++ ownership removes the whole class of bug. |
| 5.2 | **The launcher script is a thin entry point** — plugin-missing message, API-rev gate, one call. No UI construction, no fallback UI. | Browser rev 109 deleted its script UI fallback; the dual path was a permanent source of orphan windows and divergent behavior. |
| 5.3 | **`.dsa` comments use `//`.** `#` is invalid in DAZ Script. | Already cost this project a debugging cycle. |

## 6) Code hygiene

| # | Rule | Why |
|---|------|-----|
| 6.1 | **Always-on `[TMBI Lifetime]`** for create / register / shutdown / model swap. **Always-on `[TMBI]`** for IPC product events (connect, save begin/ok/fail, disconnect, parse errors). **Gated `[DiagTrace]`** for verbose detail (`IR.DIAG_TRACE_ENABLED`). Standalone app writes a durable file log (`[TMBI App]`) under `%LOCALAPPDATA%\\…\\TurboMetaBot\\Injector\\logs\\`; gated plugin diagnostics mirror privacy-safe correlated Save events into the same bounded local folder. See `DIAGNOSTIC_LOGGING.md`. | Save crashes left no trail when only UI labels existed; Browser taught the same lesson with `[PoseBrowser]` + `[DiagTrace]`. |
| 6.2 | **Never block Studio's UI thread.** No `waitForConnected` / `waitForReadyRead` / `waitForBytesWritten` in the plugin; async signals only. | DAZ Script and the host UI are single-threaded (errata §6.1). Heavy work belongs in the standalone app by product design. |
| 6.3 | **Never call `processEvents()` while a view is bound to a model being mutated.** | Browser rev 103: `processEvents()` during asset resolve repainted live tiles → CTD. This is the single most likely trap for the coming review gallery. |
| 6.4 | **Swap, don't mutate in place.** For the review gallery, build a new model/container, swap it onto the view, then release the old one. | Browser G18 / rev 102–105: clearing a live bound container crashed on 600+ tiles. |
| 6.5 | **Metadata edits commit only on explicit Save** (no autosave). Debounce (~250 ms) applies to other UI reactions (e.g. window-state), not to draft writes. | Operator requirement 2026-08-06; mid-edit autosave + gallery swap CTD'd. Supports future multi-select commit. |
| 6.6 | **No global host-state mutation.** No `AssetMgr` setters; treat CMS and AssetMgr as read-only from this plugin. | `../docs/DesignContract.md` §8.5. The Injector writes metadata through packages, not by mutating the running host. |
| 6.7 | **Record failed approaches in `docs/HANDOFF.md` the day they fail.** | The only reason these rules exist in usable form. |

---

## As-built map (`injector/plugin/`)

| File | Role |
|------|------|
| `InjectorInstanceRegistry.*` | Host lifetime hooks; `QPointer` registry; single idempotent shutdown; focus-existing-window |
| `InjectorReviewDialog.*` | Modeless review window; one `shutdownReviewWindow()` path; static + instance launch entries; `Framing` by value; gallery model swap |
| `InjectorAssetGalleryModel.*` | Custom list model; sidecar thumbnails by absolute path (not `DzAssetItemModel`) |
| `InjectorAssetGalleryDelegate.*` | IconMode tile painter (thumbnail / “no image”, ContentType badge) |
| `InjectorTagListEditor.*` | Categories/Compat Add + ✕ + Browse… + QCompleter |
| `InjectorCategoryPaths.*` / `InjectorCategoryTreeDialog.*` | Stock Categories.txt tree + cache (no CMS) |
| `InjectorCompatibilityPaths.*` / `InjectorCompatibilityTreeDialog.*` | Compat hierarchy (stock/CMS) + cache |
| `InjectorContentTypePaths.*` / `InjectorPathBrowseDialog.*` | Stock ContentTypes.txt + generic path browse |
| `TmbiDiagTrace.*` | Always-on `[TMBI]` product/IPC + gated `[DiagTrace]`; category `TurboMetaBotInjector` |
| `InjectorReview.dsa` | Thin launcher: plugin check, API-rev gate, `launchReviewDialog()` |

## Smoke checks (run after any lifetime / gallery change)

1. Run `InjectorReview.dsa` → dialog opens; log shows `API rev 3` (not `-1`) and `[TMBI Lifetime] dialog.created`.
2. Run it again → the **same** window is focused, no second window.
3. Close the dialog with the title-bar X → if attention items remain, soft prompt (**Exit Anyway** / **Review**); on submit sends `submit_review` (optional `skips`) when connected, then window is gone; run the launcher again → a fresh window opens. Closing **Studio** with the dialog open must **not** submit (`reason=appExit`).
4. Open the dialog, connect to the app (with a session loaded) → gallery tiles appear; log may show `gallery.model.swap` / `gallery.model.release`.
5. Open the dialog, connect to the app, then close **Daz Studio** → log shows `[TMBI Lifetime] registry.mainWindow.event | Close` then `shutdown.begin | reason=appExit` then `registry.shutdown.done` **before** `Closing main window` / Plugin Manager unload. App must show no new submit.
6. Open the dialog and close Studio **without** connecting → same early teardown sequence.
7. Kill `TurboMetaBotInjector.exe` while connected → dialog reports disconnect and stays usable; then close Studio cleanly.

**Accepted host baseline (not Injector):** After `registry.shutdown.done`, Studio may still log `QObject::disconnect: Unexpected nullptr parameter` twice at `Deleting Main Window`, and may take ~10s between `Deleting Application Settings Manager` and process exit. Both appear after our dialog is already destroyed; do not chase them as Injector lifetime bugs.
