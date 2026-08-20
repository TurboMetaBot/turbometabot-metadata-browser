"""HISTORICAL ONLY — initial CSV scaffolder for the TMBI backlog.

SUPERSEDED: `docs/TMBI-project-tracker.yaml` is the source of truth.
Do not re-run this script. Validate with `check_tmbi_tracker.py`.
"""
from __future__ import annotations

import sys

if __name__ == "__main__":
	print(
		"gen_tmbi_tracker.py is retired. Edit docs/TMBI-project-tracker.yaml in place.\n"
		"Validate with: python injector/scripts/check_tmbi_tracker.py",
		file=sys.stderr,
	)
	sys.exit(2)
