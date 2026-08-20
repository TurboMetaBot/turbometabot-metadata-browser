#!/usr/bin/env python3
"""Stream Support DSX from INFERENCE_MATRIX sample zips; list accessory wearables."""

from __future__ import annotations

import json
import re
import zipfile
from collections import Counter, defaultdict
from pathlib import Path

DIM_ROOT = Path(r"D:\DAZ 3D\InstallManager\Downloads")
MATRIX = Path(__file__).resolve().parents[1] / "docs" / "INFERENCE_MATRIX.md"
OUT_JSON = Path(__file__).resolve().parents[1] / "testdata" / "accessory_sample_analysis.json"
OUT_MD = Path(__file__).resolve().parents[1] / "docs" / "ACCESSORY_SAMPLE_TAXONOMY.md"

SAMPLE1 = [
    "IM00112919", "IM00113436", "IM00107609", "IM00081967", "IM00115173", "IM00107901",
    "IM00070589", "IM00115392", "IM00083810", "IM00109833", "IM00069881", "IM00113370",
    "IM00115077", "IM00084161", "IM00113028", "IM00093656", "IM00114549", "IM00112163",
    "IM00113216", "IM00091048",
]
SAMPLE2 = [
    "IM00115750", "IM00090863", "IM00062627", "IM00113017", "IM00112156", "IM00112791",
    "IM00023359", "IM00093426", "IM00098160", "IM00111835", "IM00110292", "IM00109574",
    "IM00115189", "IM00110821", "IM00021848", "IM00087698", "IM00113595", "IM00113358",
    "IM00089878", "IM00114018",
]
SAMPLE3 = [
    "IM00110173", "IM00093931", "IM00089232", "IM00115707", "IM00024145", "IM00111754",
    "IM00112879", "IM00113970", "IM00112692", "IM00089804", "IM00099862", "IM00111622",
    "IM00107409", "IM00093769", "IM00022307", "IM00110178", "IM00112790", "IM00115515",
    "IM00084115", "IM00093467", "IM00082740", "IM00093539", "IM00112745", "IM00091990",
    "IM00089908", "IM00113089", "IM00114898", "IM00105666", "IM00112581", "IM00086584",
    "IM00115932", "IM00057041", "IM00093543", "IM00114444", "IM00114120", "IM00110818",
    "IM00101105", "IM00112295", "IM00087611", "IM00107778", "IM00089557", "IM00115682",
    "IM00019538", "IM00112047", "IM00112288", "IM00107608", "IM00113759", "IM00090298",
    "IM00104371", "IM00110499", "IM00090127", "IM00102904", "IM00107758", "IM00101230",
    "IM00020291", "IM00048463", "IM00022656", "IM00112783", "IM00113387", "IM00092274",
    "IM00114130", "IM00111382", "IM00111565", "IM00090323", "IM00093217", "IM00101563",
    "IM00113748", "IM00015843", "IM00114083", "IM00114288", "IM00093663", "IM00106225",
    "IM00111219", "IM00093883", "IM00113138", "IM00081339", "IM00087199", "IM00113756",
    "IM00111257", "IM00111958", "IM00105694", "IM00092504", "IM00093546", "IM00107771",
    "IM00111879", "IM00113033", "IM00112640", "IM00069431", "IM00111601", "IM00092165",
    "IM00109480", "IM00113167", "IM00111326", "IM00101290", "IM00070923", "IM00112638",
    "IM00112832", "IM00115434", "IM00110648", "IM00113265",
]

# Token → human kind (first match wins; order = specificity)
KIND_RULES: list[tuple[str, list[str]]] = [
    ("earring / ear jewelry", ["earring", "earrings", "ear ring", "ear jewel", "ear cuff", "earcuff"]),
    ("glasses / eyewear", ["glasses", "eyeglasses", "eyewear", "spectacles", "goggles", "monocle", "sunglasses", "shades"]),
    ("watch / wrist timepiece", ["watch", "watches", "wristwatch", "timepiece"]),
    ("necklace / neck jewelry", ["necklace", "necklaces", "pendant", "pendants", "choker", "chokers", "neck chain", "necklace set"]),
    ("bracelet / wrist band", ["bracelet", "bracelets", "wristband", "wrist band", "bangle", "bangles", "cuff", "armband"]),
    ("ring / finger jewelry", ["ring", "rings", "finger ring"]),
    ("chain / Cuban link necklace", ["cuban", "chain", "neck lace", "necklace"]),
    ("collar (neck accessory)", ["collar", "collars"]),
    ("jewelry set / generic jewelry", ["jewelry", "jewellery"]),
    ("earbud / in-ear audio", ["earbud", "earbuds"]),
    ("veil / face cover", ["veil", "veils"]),
    ("ponytail holder / hair tie", ["ponytail", "tail holder", "hair tie"]),
    ("backpack / bag", ["backpack", "back pack"]),
    ("harness (torso/waist)", ["harness", "halster"]),
    ("armor / guard piece", ["guard", "guards", "gauntlet", "pauldron", "vambrace", "greave", "armor", "armour", "mech suit", "shin", "forearm", "shoulder", "knee", "thigh"]),
    ("patch / badge (torso/leg)", ["patch", "bib", "number"]),
    ("belt / waist", ["belt", "belts", "waist chain", "loincloth", "girdle", "sash"]),
    ("scarf / neck wrap", ["scarf", "scarves", "neckerchief", "shawl", "wrap"]),
    ("tie / necktie", ["necktie", "neck tie", "tie", "bowtie", "bow tie", "cravat"]),
    ("collar (neck accessory)", ["collar", "collars", "neck collar"]),
    ("bag / purse / carry", ["bag", "bags", "purse", "handbag", "backpack", "satchel", "clutch"]),
    ("hair ornament / headpiece", ["hair clip", "hairclip", "hair pin", "hairpin", "headpiece", "head piece", "tiara", "tiaras", "crown", "crowns", "circlet", "headdress", "hair ornament", "barrette", "headband", "head band", "slide", "comb", "hair comb"]),
    ("hat / headwear (accessory folder)", ["hat", "hats", "cap", "caps", "beanie", "beret", "helmet", "headwear", "fedora", "visor"]),
    ("mask / face cover", ["mask", "masks", "veil", "veils", "face cover"]),
    ("nose / septum jewelry", ["nose ring", "nosering", "septum", "nose stud", "nose piercing"]),
    ("lip / mouth jewelry", ["lip ring", "lip stud", "mouth ring", "labret"]),
    ("eyelashes / lashes", ["eyelash", "eyelashes", "lashes", "lash"]),
    ("garter / leg strap", ["garter", "garters", "thigh strap", "leg strap", "anklet", "anklets", "ankle band"]),
    ("brooch / pin (torso)", ["brooch", "brooches", "lapel pin", "badge"]),
]

TOKEN_BOUNDARY = re.compile(r"[^a-z0-9]+")


def tokenize(text: str) -> list[str]:
    return [t for t in TOKEN_BOUNDARY.split(text.lower()) if t]


def phrase_in_tokens(phrases: list[str], hay: str) -> bool:
    toks = tokenize(hay)
    joined = " " + " ".join(toks) + " "
    for phrase in phrases:
        parts = tokenize(phrase)
        if not parts:
            continue
        if len(parts) == 1:
            if parts[0] in toks:
                return True
        else:
            needle = " " + " ".join(parts) + " "
            if needle in joined:
                return True
    return False


def infer_kind(path: str, ct: str, cats: list[str]) -> str:
    stem = Path(path.replace("\\", "/")).stem
    folder = "/".join(Path(path.replace("\\", "/")).parts[:-1])
    # Filename + library path only — not Support CT/category (avoids "Neck" false positives).
    hay = f"{stem} {folder}"
    for kind, phrases in KIND_RULES:
        if phrase_in_tokens(phrases, hay):
            return kind
    # Region fallback from Support CT when filename is opaque (Kabuki arm pieces, etc.)
    ct_region = {
        "Follower/Accessory/Head/Ears": "earring / ear jewelry",
        "Follower/Accessory/Head/Ear/Left": "earring / ear jewelry",
        "Follower/Accessory/Head/Ear/Right": "earring / ear jewelry",
        "Follower/Accessory/Head": "head accessory (unspecified)",
        "Follower/Accessory/Neck": "neck accessory (unspecified)",
        "Follower/Accessory/Torso": "torso accessory (unspecified)",
        "Follower/Accessory/Waist": "waist accessory (unspecified)",
        "Follower/Accessory/Arms/Lower": "arm lower accessory (gauntlet/bracelet)",
        "Follower/Accessory/Arms/Upper": "arm upper accessory (shoulder/bracelet)",
        "Follower/Accessory/Arms/Wrist": "bracelet / wrist band",
        "Follower/Accessory/Arm/Left/Wrist": "bracelet / wrist band",
        "Follower/Accessory/Arm/Right/Wrist": "bracelet / wrist band",
        "Follower/Accessory/Arm/Left/Hand": "ring / finger jewelry",
        "Follower/Accessory/Arm/Right/Hand": "ring / finger jewelry",
        "Follower/Accessory/Legs/Upper": "leg upper accessory (thigh/garter/patch)",
        "Follower/Accessory/Legs/Lower": "leg lower accessory (knee/shin guard)",
        "Follower/Accessory/Legs/Ankles": "anklet / ankle jewelry",
        "Follower/Accessory/Leg/Left/Lower": "leg lower accessory (shin guard)",
        "Follower/Accessory/Leg/Right/Lower": "leg lower accessory (shin guard)",
        "Follower/Accessory/Leg/Left/Upper": "leg upper accessory",
        "Follower/Accessory/Leg/Right/Upper": "leg upper accessory (garter/thigh)",
        "Follower/Accessory/Arm/Left/Upper": "arm upper accessory (sleeve/guard)",
        "Follower/Accessory/Arm/Right/Upper": "arm upper accessory (sleeve/guard)",
    }
    if ct in ct_region:
        return ct_region[ct]
    leaf = ct.split("/")[-1] if ct else "?"
    return f"unknown region ({ct})"


def find_zip(token: str) -> Path | None:
    matches = sorted(DIM_ROOT.glob(f"{token}*.zip"))
    return matches[0] if matches else None


def parse_asset_blocks(xml: str) -> list[dict]:
    assets = []
    for m in re.finditer(r"(?s)<Asset\b[^>]*>.*?</Asset>", xml, re.I):
        block = m.group(0)
        asset_path = re.search(r'<Asset\b[^>]*VALUE="([^"]+)"', block, re.I)
        if not asset_path:
            continue
        ct_m = re.search(r'<ContentType\b[^>]*VALUE="([^"]+)"', block, re.I)
        ct = ct_m.group(1) if ct_m else ""
        cats = re.findall(r'<Category\b[^>]*VALUE="([^"]+)"', block, re.I)
        if not ct.startswith("Follower/Accessory"):
            continue
        path = asset_path.group(1).replace("\\", "/")
        if path.lower().startswith("content/"):
            path = path[8:]
        assets.append({"path": path, "content_type": ct, "categories": cats})
    return assets


def scan_package(token: str, sample: str) -> list[dict]:
    zp = find_zip(token)
    if not zp:
        return []
    rows = []
    try:
        with zipfile.ZipFile(zp) as zf:
            for name in zf.namelist():
                if not re.search(r"Content/Runtime/Support/[^/]+\.dsx$", name, re.I):
                    continue
                try:
                    xml = zf.read(name).decode("utf-8", errors="replace")
                except Exception:
                    continue
                for a in parse_asset_blocks(xml):
                    a["package"] = token
                    a["sample"] = sample
                    a["zip"] = zp.name
                    a["inferred_kind"] = infer_kind(a["path"], a["content_type"], a["categories"])
                    rows.append(a)
    except zipfile.BadZipFile:
        pass
    return rows


def main() -> None:
    all_tokens = [(t, "s1") for t in SAMPLE1] + [(t, "s2") for t in SAMPLE2] + [(t, "s3") for t in SAMPLE3]
    rows: list[dict] = []
    missing = []
    for token, sample in all_tokens:
        found = scan_package(token, sample)
        if not found and find_zip(token) is None:
            missing.append(token)
        rows.extend(found)

    kind_counts = Counter(r["inferred_kind"] for r in rows)
    ct_counts = Counter(r["content_type"] for r in rows)
    cat_counts = Counter(c for r in rows for c in r["categories"])

    # Group exemplars per kind (dedupe by basename)
    by_kind: dict[str, list[dict]] = defaultdict(list)
    seen: set[str] = set()
    for r in sorted(rows, key=lambda x: x["path"].lower()):
        key = (r["inferred_kind"], Path(r["path"]).name.lower())
        if key in seen:
            continue
        seen.add(key)
        by_kind[r["inferred_kind"]].append(r)

    summary = {
        "packages_scanned": len(all_tokens) - len(missing),
        "packages_missing": missing,
        "accessory_asset_count": len(rows),
        "kind_counts": kind_counts.most_common(),
        "content_type_counts": ct_counts.most_common(),
        "category_counts": cat_counts.most_common(40),
        "rows": rows,
    }
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(summary, indent=2), encoding="utf-8")

    lines = [
        "# Accessory sample taxonomy (INFERENCE_MATRIX samples 1–3)",
        "",
        f"Generated from **{len(all_tokens) - len(missing)}** DIM zips ({len(rows)} Support assets with `Follower/Accessory*` CT).",
        "",
        "## Counts by inferred kind",
        "",
        "| Inferred kind | n |",
        "|---|---:|",
    ]
    for kind, n in kind_counts.most_common():
        lines.append(f"| {kind} | {n} |")

    lines += [
        "",
        "## Support ContentType distribution",
        "",
        "| ContentType | n |",
        "|---|---:|",
    ]
    for ct, n in ct_counts.most_common():
        lines.append(f"| `{ct}` | {n} |")

    lines += [
        "",
        "## Top Support categories",
        "",
        "| Category | n |",
        "|---|---:|",
    ]
    for cat, n in cat_counts.most_common(25):
        lines.append(f"| `{cat}` | {n} |")

    lines += [
        "",
        "## Exemplars by kind (filename → Support CT / category)",
        "",
    ]
    for kind, n in kind_counts.most_common():
        lines.append(f"### {kind} ({n})")
        lines.append("")
        for ex in by_kind[kind][:8]:
            fname = Path(ex["path"]).name
            cat = ex["categories"][0] if ex["categories"] else "—"
            lines.append(
                f"- `{fname}` → `{ex['content_type']}` · `{cat}` · _{ex['path']}_"
            )
        if len(by_kind[kind]) > 8:
            lines.append(f"- _…and {len(by_kind[kind]) - 8} more unique names_")
        lines.append("")

    OUT_MD.write_text("\n".join(lines), encoding="utf-8")
    print(f"accessory assets: {len(rows)}")
    print(f"written: {OUT_MD}")
    print(f"written: {OUT_JSON}")
    print("top kinds:")
    for kind, n in kind_counts.most_common(15):
        print(f"  {n:4d}  {kind}")


if __name__ == "__main__":
    main()
