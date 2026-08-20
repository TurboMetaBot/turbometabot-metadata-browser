#!/usr/bin/env python3
"""Summarize Support DSX metadata inside a DIM zip."""

from __future__ import annotations

import sys
import xml.etree.ElementTree as ET
import zipfile
from collections import Counter
from pathlib import Path


def text(el: ET.Element | None) -> str:
    if el is None:
        return ""
    return el.get("VALUE") or el.text or ""


def main() -> int:
    zip_path = Path(sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\swallace\Desktop\RO00170680-01_ClassyCollarforDaz.zip")
    with zipfile.ZipFile(zip_path) as zf:
        dsx_names = [n for n in zf.namelist() if n.lower().endswith(".dsx") and "support" in n.lower()]
        if not dsx_names:
            dsx_names = [n for n in zf.namelist() if n.lower().endswith(".dsx")]
        print(f"zip={zip_path}")
        print(f"dsx_entries={dsx_names}")
        for name in dsx_names:
            root = ET.fromstring(zf.read(name))
            assets = root.findall(".//Asset")
            saved = 0
            ct_counts: Counter[str] = Counter()
            samples: list[tuple[str, str, list[str]]] = []
            for asset in assets:
                rel = text(asset)
                ct = text(asset.find("./ContentType"))
                cats = [text(c) for c in asset.findall("./Categories/Category")]
                ct_counts[ct or "(empty)"] += 1
                if any("/Saved Files/" in c for c in cats):
                    saved += 1
                    if len(samples) < 8:
                        samples.append((rel.split("/")[-1], ct, cats))
            print(f"\n--- {name} ---")
            print(f"assets={len(assets)} saved_files_categories={saved}")
            print("content_types:", dict(ct_counts))
            if samples:
                print("saved_files_samples:")
                for name_only, ct, cats in samples:
                    print(f"  {name_only}: ct={ct!r} cats={cats}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
