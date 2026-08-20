# Injector standalone app

Qt 6.10.3 Widgets executable: `TurboMetaBotInjector.exe`.

**Working today:** named-pipe SessionServer; vendor/SKU/name/Artists/image intake (last-run restore); Open vendor zip → extract → inference → draft UI; **Write Support metadata** from current draft (plugin submit optional; DSX/DSA only — **no zip**). Headless: `--ingest-zip` [`--vendor IM`] [`--sku 117187`] [`--product-name "..."`] [`--build-package`].

Working tree: `%TEMP%\TurboMetaBotInjector\sess-0001\` (one session at a time; swept on startup, new ingest, and app exit) — Support stage under `package/dim_root/Content/Runtime/Support/`.

**App log:** `%LOCALAPPDATA%\TurboMetaBot\Injector\logs\tmbi-app-YYYYMMDD.log` — grep `[TMBI App]`.

**Intake defaults:** `%LOCALAPPDATA%\TurboMetaBot\Injector\intake.ini` — vendor/SKU/name/Artists/image text restored on launch. Image URL/path is text-only until **Apply**; zip is never auto-loaded.

Build from `injector/app/` (or any dir — the script resolves its own root):

```cmd
..\scripts\build-injector.bat app
```

Output: `build\injector\output\TurboMetaBotInjector.exe` (+ `config/inference/` beside it)

See `docs/HANDOFF.md` for IPC ops and next steps (first ticket: **TMBI-93**).
