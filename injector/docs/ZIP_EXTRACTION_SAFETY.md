# ZIP extraction safety limits

**Status (2026-08-12):** Implemented and regression-covered by TMBI-139/140. Session cleanup and clean staging are covered separately by TMBI-141/143 and **TMBI-184** (single `sess-0001`, orphan sweep); race-safe private roots remain TMBI-148.

Vendor archives are untrusted input. Extraction is contained beneath a fresh,
empty session directory and applies the following development defaults before
writing any file:

- Maximum archive entries (files plus directory records): **250,000**
- Maximum expanded size of one file: **8 GiB**
- Maximum total expanded file data: **64 GiB**
- Maximum compression expansion ratio: **1,000×** for files whose expanded
  size is at least **64 MiB**

The 64 MiB ratio floor avoids rejecting harmless small JSON/text files that
compress unusually well. Entry, per-file, and total-size limits still apply to
every file regardless of that floor.

Limits are checked from the central directory before extraction. Output then
uses a bounded streaming callback that enforces the per-file ceiling again,
checks exact writes, and verifies the final expanded byte count. Any violation
or write failure stops the archive, removes partial output, and returns an
actionable error. Extraction refuses a non-empty destination and never
overwrites an existing output path.

These constants are deliberately generous for large Daz packages. Changing
them requires updating boundary tests and documenting evidence from a legitimate
package that needs the larger allowance.
