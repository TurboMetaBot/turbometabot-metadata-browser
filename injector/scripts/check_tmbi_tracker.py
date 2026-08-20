"""Sanity-check docs/TMBI-project-tracker.yaml: key numbering, references, cycles, epic coverage."""
from __future__ import annotations

import sys
from pathlib import Path

import yaml

YAML = Path(__file__).resolve().parents[1] / "docs" / "TMBI-project-tracker.yaml"

VALID_TYPES = {"Epic", "Story", "Task", "Bug", "Sub-task"}
VALID_STATUS = {"Backlog", "ToDo", "In Progress", "Under Review", "Blocked", "On Hold", "Done"}
VALID_PRIORITY = {"Highest", "High", "Medium", "Low", "Lowest"}


def deps(ticket: dict) -> list[str]:
	raw = ticket.get("dependencies") or []
	if isinstance(raw, str):
		return [d.strip() for d in raw.split(",") if d.strip()]
	return [str(d).strip() for d in raw if str(d).strip()]


def main() -> int:
	doc = yaml.safe_load(YAML.read_text(encoding="utf-8"))
	if not isinstance(doc, dict) or "tickets" not in doc:
		print("ERROR: tracker YAML missing top-level tickets map")
		return 1
	if doc.get("schema_version") != 1:
		print(f"ERROR: unsupported schema_version {doc.get('schema_version')!r} (want 1)")
		return 1

	tickets: dict = doc["tickets"]
	if not isinstance(tickets, dict):
		print("ERROR: tickets must be a map keyed by Issue key")
		return 1

	keys = list(tickets.keys())
	kset = set(keys)
	problems: list[str] = []

	if len(keys) != len(kset):
		problems.append("duplicate issue keys present")

	nums = sorted(int(k.split("-")[1]) for k in kset)
	if nums != list(range(1, len(nums) + 1)):
		gaps = [n for n in range(1, max(nums) + 1) if n not in set(nums)]
		problems.append(f"non-contiguous key numbering; gaps: {gaps}")

	for key, t in tickets.items():
		if not isinstance(t, dict):
			problems.append(f"{key}: ticket must be a mapping")
			continue
		itype = t.get("type") or ""
		status = t.get("status") or ""
		priority = t.get("priority") or ""
		summary = (t.get("summary") or "").strip()
		ac = (t.get("acceptance_criteria") or "").strip()
		parent = (t.get("parent") or "").strip()
		resolution = (t.get("resolution") or "").strip()

		if itype not in VALID_TYPES:
			problems.append(f"{key}: bad type {itype!r}")
		if status not in VALID_STATUS:
			problems.append(f"{key}: bad status {status!r}")
		if priority not in VALID_PRIORITY:
			problems.append(f"{key}: bad priority {priority!r}")
		if not summary:
			problems.append(f"{key}: empty summary")
		if not ac:
			problems.append(f"{key}: empty acceptance_criteria")
		if parent and parent not in kset:
			problems.append(f"{key}: unknown parent {parent}")
		if itype != "Epic" and not parent:
			problems.append(f"{key}: non-epic without a parent epic")
		if itype == "Epic" and parent:
			problems.append(f"{key}: epic should not have a parent")
		if (status == "Done") != bool(resolution):
			problems.append(f"{key}: status/resolution mismatch")
		for d in deps(t):
			if d not in kset:
				problems.append(f"{key}: unknown dependency {d}")
			if d == key:
				problems.append(f"{key}: depends on itself")

	# Dependency cycles
	graph = {k: deps(t) for k, t in tickets.items()}
	state: dict[str, int] = {}
	cycles: list[list[str]] = []

	def visit(node: str, stack: list[str]) -> None:
		if state.get(node) == 1:
			cycles.append(stack[stack.index(node) :] + [node])
			return
		if state.get(node) == 2:
			return
		state[node] = 1
		for nxt in graph.get(node, []):
			visit(nxt, stack + [node])
		state[node] = 2

	for node in graph:
		visit(node, [])
	for cycle in cycles:
		problems.append("dependency cycle: " + " -> ".join(cycle))

	# A Done ticket must not depend on unfinished work
	for key, t in tickets.items():
		if t.get("status") == "Done":
			for d in deps(t):
				if tickets.get(d, {}).get("status") != "Done":
					problems.append(f"{key}: Done but depends on unfinished {d}")

	child_count: dict[str, int] = {}
	for key, t in tickets.items():
		parent = (t.get("parent") or "").strip()
		if parent:
			child_count[parent] = child_count.get(parent, 0) + 1
	for key, t in tickets.items():
		if t.get("type") == "Epic" and key not in child_count:
			problems.append(f"{key}: epic has no children")

	print(f"{len(tickets)} tickets, {len(kset)} unique keys (schema {doc.get('schema_version')})")
	# Print epics in key order
	for key in sorted(tickets.keys(), key=lambda k: int(k.split("-")[1])):
		t = tickets[key]
		if t.get("type") == "Epic":
			n = child_count.get(key, 0)
			print(f"  {key:<8} {t.get('status', ''):<12} {n:>2} children  {t.get('summary', '')}")

	if problems:
		print("\nPROBLEMS:")
		for p in problems:
			print(" -", p)
		return 1
	print("\nOK: no structural problems found")
	return 0


if __name__ == "__main__":
	sys.exit(main())
