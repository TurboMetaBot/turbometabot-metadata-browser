#!/usr/bin/env python3
"""Contrast vendor extract Support DSX vs live draft (what build will write)."""

from __future__ import annotations

import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def text(el: ET.Element | None) -> str:
    if el is None:
        return ""
    return el.get("VALUE") or el.text or ""


def load_extract_assets(path: Path) -> dict[str, dict]:
    root = ET.parse(path).getroot()
    out: dict[str, dict] = {}
    for asset in root.findall(".//Asset"):
        rel = text(asset)
        cats = [text(c) for c in asset.findall("./Categories/Category")]
        comps = [text(c) for c in asset.findall("./Compatibilities/Compatibility")]
        base_el = asset.find("./CompatibilityBase")
        out[rel] = {
            "content_type": text(asset.find("./ContentType")),
            "compatibility_base": text(base_el),
            "categories": cats,
            "compatibilities": comps,
        }
    return out


def g(obj: dict, *keys, default=""):
    for k in keys:
        if k in obj and obj[k] not in (None, ""):
            return obj[k]
    return default


def main() -> int:
    baseline = Path(__file__).resolve().parents[1] / "testdata" / "baselines" / "sku-170680-edited.latest.json"
    extract_dsx = Path(
        r"C:\Users\swallace\AppData\Local\Temp\TurboMetaBotInjector\sess-0001\extract\Content\Runtime\Support\LOCAL_USER_Classy_Collar.dsx"
    )
    if len(sys.argv) >= 3:
        extract_dsx = Path(sys.argv[1])
        baseline = Path(sys.argv[2])

    blob = json.loads(baseline.read_text(encoding="utf-8"))
    draft_assets = {
        g(a, "relative_path", "relativePath"): a for a in blob["draft"].get("assets") or []
    }
    extract = load_extract_assets(extract_dsx)

    samples = [
        "People/Genesis 9/Accessories/Kananav/Classy Collar/Base Feminine/Classy Collar Prime G9F Wearable.duf",
        "Props/Kananav/Classy Collar/Classy Collar Prime Prop.duf",
        "People/Genesis 9/Accessories/Kananav/Classy Collar/Base Feminine/Materials/!Default Classy Collar Material.duf",
    ]

    print("=== EXTRACT Support DSX vs LIVE DRAFT (build output) ===")
    print(f"extract: {extract_dsx.name}")
    print(f"draft rev={blob['draft'].get('revision')} assets={len(draft_assets)}")
    print()
    for rel in samples:
        ex = extract.get(rel, {})
        da = draft_assets.get(rel, {})
        print(rel.split("/")[-1])
        print(f"  EXTRACT  ct={ex.get('content_type')!r} cats={ex.get('categories')} comps={ex.get('compatibilities')} base={ex.get('compatibility_base')!r}")
        print(
            f"  DRAFT    ct={g(da,'content_type','contentType')!r} "
            f"cats={g(da,'categories',default=[])} "
            f"comps={g(da,'compatibilities',default=[])} "
            f"base={g(da,'compatibility_base','compatibilityBase')!r}"
        )
        print()

    saved_files = sum(1 for v in extract.values() if any("/Saved Files/" in c for c in v.get("categories", [])))
    draft_saved = sum(
        1
        for a in draft_assets.values()
        if any("/Saved Files/" in c for c in (g(a, "categories", default=[]) or []))
    )
    print(f"Extract assets with /Saved Files/ categories: {saved_files}")
    print(f"Draft assets with /Saved Files/ categories: {draft_saved}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
