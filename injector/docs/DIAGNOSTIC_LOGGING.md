# Diagnostic logging and privacy

TurboMetaBot Injector writes bounded, local-only diagnostics under:

`%LOCALAPPDATA%/TurboMetaBot/Injector/logs/`

The standalone writes `tmbi-app-YYYYMMDD.log`. Plugin diagnostic trace remains
enabled in `InjectorReview.dsa` (`IR.DIAG_TRACE_ENABLED = true`) throughout
development and acceptance, so the plugin also writes `tmbi-plugin-YYYYMMDD.log`.
It may be reduced only when the product owner declares the build ready to ship.
No special build is required. The app's **Open
diagnostic logs** button opens the shared folder.

## Retention

Each process rolls its active log at 2 MiB and retains at most seven matching
files. Rotation and logging are best effort: a write or cleanup failure never
blocks or rejects a metadata edit.

## Correlation

Every plugin Save creates a request ID, edit-batch ID, and save-attempt ID. The
same values cross the named-pipe boundary, appear in the standalone log, and are
echoed in the authoritative acknowledgement. Save events also include session,
revision, field name, intended/updated counts, stable redacted asset IDs,
validation result, and final UI outcome. A success event is emitted only after
the app accepts the expected draft revision.

## Privacy policy

- Metadata values and asset/local source paths in edit telemetry are never
  written verbatim. They are represented by character count plus a truncated
  SHA-256 digest, or by a stable typed digest such as `asset:<digest>`.
- Counts, field names, protocol/schema versions, revisions, process/thread IDs,
  correlation IDs, and enumerated result/reason codes may be written directly.
- Package file contents, credentials, IPC capabilities, images, and archive
  payloads are never logged.
- Baseline operational app events may name Injector-owned log/output locations
  so the operator can find generated artifacts. They must not copy source file
  contents or metadata values into the log.
- Logs remain on the local machine and are never uploaded automatically.
