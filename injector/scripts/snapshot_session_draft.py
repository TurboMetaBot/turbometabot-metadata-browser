#!/usr/bin/env python3
"""Capture the live Injector session draft over the named pipe (inference baseline)."""

from __future__ import annotations

import json
import struct
import sys
import time
from pathlib import Path

PIPE = r"\\.\pipe\TurboMetaBotInjector"
OUT_DIR = Path(__file__).resolve().parents[1] / "testdata" / "baselines"


def send(f, obj: dict) -> None:
	payload = json.dumps(obj, separators=(",", ":")).encode("utf-8")
	f.write(struct.pack("<I", len(payload)))
	f.write(payload)
	f.flush()


def recv(f) -> dict:
	hdr = f.read(4)
	if len(hdr) < 4:
		raise RuntimeError("short header / pipe closed")
	(n,) = struct.unpack("<I", hdr)
	data = b""
	while len(data) < n:
		chunk = f.read(n - len(data))
		if not chunk:
			raise RuntimeError("short body")
		data += chunk
	return json.loads(data.decode("utf-8"))


def g(obj: dict, *keys, default=""):
	for k in keys:
		if k in obj and obj[k] not in (None, ""):
			return obj[k]
	return default


def join_list(v) -> str:
	if isinstance(v, list):
		return "|".join(str(x) for x in v)
	return str(v) if v is not None else ""


def main() -> int:
	OUT_DIR.mkdir(parents=True, exist_ok=True)
	stamp = time.strftime("%Y%m%d-%H%M%S")
	# Optional label: inference-baseline (default) | edited | any slug fragment
	label = "inference-baseline"
	if len(sys.argv) > 1:
		arg = sys.argv[1].strip().lstrip("-")
		if arg.startswith("label="):
			label = arg.split("=", 1)[1].strip() or label
		elif arg in ("edited", "edit", "ground-truth", "gt"):
			label = "edited"
		elif arg in ("baseline", "inference", "inference-baseline"):
			label = "inference-baseline"
		elif arg:
			label = arg

	try:
		f = open(PIPE, "r+b", buffering=0)
	except OSError as e:
		print(f"Cannot open pipe {PIPE}: {e}", file=sys.stderr)
		print("Start TurboMetaBotInjector.exe with a session loaded.", file=sys.stderr)
		return 1

	with f:
		send(f, {"op": "hello", "protocol_version": 1, "client": "baseline_snapshot"})
		ack = recv(f)
		if ack.get("op") != "hello_ack" or not ack.get("ok"):
			print("hello failed:", ack, file=sys.stderr)
			return 1

		send(f, {"op": "list_sessions"})
		sessions_msg = recv(f)
		sess_list = sessions_msg.get("sessions") or []
		if not sess_list:
			print("No sessions — load a package in the Injector first.", file=sys.stderr)
			return 1

		row = sess_list[0]
		sid = row.get("session_id") or row.get("id")
		send(f, {"op": "fetch_draft", "session_id": sid})
		draft_msg = recv(f)
		if draft_msg.get("op") != "fetch_draft_result":
			print("fetch_draft failed:", draft_msg, file=sys.stderr)
			return 1
		draft = draft_msg.get("draft") or {}

	product = g(draft, "product_name", "productName", default=row.get("display_name", "unknown"))
	sku = g(draft, "product_token", "productToken", default="unknown")
	slug = f"sku-{sku}".replace(" ", "_")
	# Prefer a stable product slug when known
	display = str(row.get("display_name") or product)
	if "Voula" in display:
		slug = "voula-hair-172407"

	pack_note = (
		"operator-edited ground truth after review"
		if label == "edited"
		else "inference baseline before operator ground-truth edits"
	)
	meta = {
		"captured_at": time.strftime("%Y-%m-%dT%H:%M:%S"),
		"source": "live_ipc_fetch_draft",
		"session_id": sid,
		"list_sessions_row": row,
		"pack_note": pack_note,
		"label": label,
		"product": display,
		"sku": sku,
		"source_zip": row.get("source_zip"),
		"asset_count": len(draft.get("assets") or []),
		"object_compat_count": len(
			draft.get("object_compatibilities") or draft.get("objectCompatibilities") or []
		),
		"revision": draft.get("revision"),
	}

	stem = f"{slug}-{label}"
	raw_path = OUT_DIR / f"{stem}-{stamp}.json"
	tsv_path = OUT_DIR / f"{stem}-{stamp}.tsv"
	meta_path = OUT_DIR / f"{stem}-{stamp}.meta.json"
	latest_json = OUT_DIR / f"{stem}.latest.json"
	latest_tsv = OUT_DIR / f"{stem}.latest.tsv"
	latest_meta = OUT_DIR / f"{stem}.latest.meta.json"

	blob = json.dumps({"meta": meta, "draft": draft}, indent=2)
	raw_path.write_text(blob, encoding="utf-8")
	latest_json.write_text(blob, encoding="utf-8")
	meta_json = json.dumps(meta, indent=2)
	meta_path.write_text(meta_json, encoding="utf-8")
	latest_meta.write_text(meta_json, encoding="utf-8")

	assets = draft.get("assets") or []
	ocs = draft.get("object_compatibilities") or draft.get("objectCompatibilities") or []
	lines = [
		"relative_path\tcontent_type\tcompatibility_base\tcategories\tcompatibilities\tconfidence\tprovenance\tconflicts\tduf_type"
	]
	for a in assets:
		lines.append(
			"\t".join(
				[
					str(g(a, "relative_path", "relativePath")),
					str(g(a, "content_type", "contentType")),
					str(g(a, "compatibility_base", "compatibilityBase")),
					join_list(g(a, "categories", default=[])),
					join_list(g(a, "compatibilities", default=[])),
					str(g(a, "confidence")),
					join_list(g(a, "provenance", default=[])),
					join_list(g(a, "conflicts", default=[])),
					str(g(a, "duf_type", "dufType")),
				]
			)
		)
	lines.append("")
	lines.append("# object_compatibilities")
	lines.append("value\tref\tconfidence\tneeds_review\tprovenance")
	for o in ocs:
		lines.append(
			"\t".join(
				[
					str(g(o, "value")),
					str(g(o, "ref")),
					str(g(o, "confidence")),
					str(g(o, "needs_review", "needsReview")),
					join_list(g(o, "provenance", default=[])),
				]
			)
		)
	text = "\n".join(lines) + "\n"
	tsv_path.write_text(text, encoding="utf-8")
	latest_tsv.write_text(text, encoding="utf-8")

	print(f"session={sid} rev={draft.get('revision')} assets={len(assets)} object_compats={len(ocs)}")
	print(f"wrote {latest_json.name} / {latest_tsv.name}")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
