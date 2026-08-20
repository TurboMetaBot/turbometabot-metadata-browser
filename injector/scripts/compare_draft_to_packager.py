#!/usr/bin/env python3
"""Compare live draft snapshot to fields writeSupportDsx would emit."""

from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path


def g(obj: dict, *keys, default=""):
    for k in keys:
        if k in obj and obj[k] not in (None, ""):
            return obj[k]
    return default


def packager_row(a: dict) -> tuple:
    if g(a, "exclude_from_assets", "excludeFromAssets", default=False):
        return ()
    rel = g(a, "relative_path", "relativePath")
    ct = g(a, "content_type", "contentType") or "Preset"
    base = g(a, "compatibility_base", "compatibilityBase")
    cats = g(a, "categories", default=[]) or []
    if not cats:
        cats = ["/Default"]
    comps = g(a, "compatibilities", default=[]) or []
    return (rel, ct, base, tuple(sorted(cats)), tuple(sorted(comps)))


def draft_row(a: dict) -> tuple:
    rel = g(a, "relative_path", "relativePath")
    ct = g(a, "content_type", "contentType") or ""
    base = g(a, "compatibility_base", "compatibilityBase")
    cats = tuple(sorted(g(a, "categories", default=[]) or []))
    comps = tuple(sorted(g(a, "compatibilities", default=[]) or []))
    return (rel, ct, base, cats, comps)


def compare_draft(draft: dict) -> int:
    assets = draft.get("assets") or []
    pack_rows = [r for a in assets if (r := packager_row(a))]
    draft_by_rel = {draft_row(a)[0]: draft_row(a) for a in assets}
    pack_by_rel = {r[0]: r for r in pack_rows}

    mismatches: list[tuple[str, str]] = []
    for rel, prow in sorted(pack_by_rel.items()):
        drow = draft_by_rel[rel]
        diffs: list[str] = []
        if prow[1] != (drow[1] or "Preset"):
            diffs.append(f"content_type draft={drow[1]!r} pack={prow[1]!r}")
        if prow[2] != drow[2]:
            diffs.append(f"compatibility_base draft={drow[2]!r} pack={prow[2]!r}")
        exp_cats = drow[3] if drow[3] else ("/Default",)
        if prow[3] != exp_cats:
            diffs.append(f"categories draft={drow[3]!r} pack={prow[3]!r}")
        if prow[4] != drow[4]:
            diffs.append(f"compatibilities draft={drow[4]!r} pack={prow[4]!r}")
        if diffs:
            mismatches.append((rel, "; ".join(diffs)))

    ocs = draft.get("object_compatibilities") or draft.get("objectCompatibilities") or []

    print("=== SESSION GROUND TRUTH ===")
    print(
        f"rev={draft.get('revision')} assets={len(assets)} "
        f"pack_eligible={len(pack_rows)} object_compats={len(ocs)}"
    )
    print(
        f"product={g(draft, 'product_name', 'productName')} "
        f"sku={g(draft, 'product_token', 'productToken')}"
    )
    print()
    print("=== DRAFT vs PACKAGER EMIT (writeSupportDsx) ===")
    if not mismatches:
        print("OK: pack-eligible assets match 1:1 — build should write the live draft.")
    else:
        print(f"MISMATCHES: {len(mismatches)}")
        for rel, msg in mismatches:
            print(f"  {rel}: {msg}")

    ct_counts = Counter(g(a, "content_type", "contentType") or "(empty)" for a in assets)
    print()
    print("Content types:", dict(ct_counts))
    bases = sorted(
        {g(a, "compatibility_base", "compatibilityBase") for a in assets if g(a, "compatibility_base", "compatibilityBase")}
    )
    print(f"Assets with CompatibilityBase: {len(bases)}")
    if bases:
        print("Bases:", bases)

    wearables = [
        a
        for a in assets
        if "Wearable" in g(a, "relative_path", "relativePath")
        or g(a, "content_type", "contentType") == "Follower/Accessory/Neck"
    ]
    print(f"\nWearable assets ({len(wearables)}):")
    for a in sorted(wearables, key=lambda x: g(x, "relative_path", "relativePath")):
        rel = g(a, "relative_path", "relativePath")
        print(
            f"  {rel.split('/')[-1]}: ct={g(a, 'content_type', 'contentType')} "
            f"base={g(a, 'compatibility_base', 'compatibilityBase')!r} "
            f"cats={'|'.join(g(a, 'categories', default=[]))}"
        )

    props = [a for a in assets if g(a, "content_type", "contentType") == "Prop/Neck"]
    print(f"\nProp/Neck assets ({len(props)}):")
    for a in sorted(props, key=lambda x: g(x, "relative_path", "relativePath")):
        rel = g(a, "relative_path", "relativePath")
        print(
            f"  {rel.split('/')[-1]}: base={g(a, 'compatibility_base', 'compatibilityBase')!r} "
            f"comps={'|'.join(g(a, 'compatibilities', default=[]))}"
        )

    print("\nObject compatibilities (written verbatim to DSX):")
    for o in ocs:
        print(f"  {o.get('value')} -> {o.get('ref')}")

    return 1 if mismatches else 0


def main() -> int:
    path = Path(__file__).resolve().parents[1] / "testdata" / "baselines" / "sku-170680-edited.latest.json"
    if len(sys.argv) > 1:
        path = Path(sys.argv[1])
    blob = json.loads(path.read_text(encoding="utf-8"))
    draft = blob.get("draft") or blob
    return compare_draft(draft)


if __name__ == "__main__":
    raise SystemExit(main())
