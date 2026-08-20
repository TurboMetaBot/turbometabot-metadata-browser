# Inference baselines

Snapshots of draft metadata for soak / ground-truth rule work.

## ALO Voula Hair (RO 172407)

| File | Role |
|------|------|
| `voula-hair-172407-inference-baseline.latest.*` | **Inference-only** baseline (rev 2, before edits) |
| `voula-hair-172407-edited.latest.*` | **Operator-edited** ground truth (after Save) |

Timestamped copies sit beside the `.latest.*` files.

**Workflow:** edit in the plugin → Save → snapshot edited → diff vs inference baseline → rule-pack / engine fixes.

**Capture** (Injector must be running with the session loaded):

```powershell
# After edits — writes timestamped files; rename/copy to *-edited.latest.* as needed
python injector/scripts/snapshot_session_draft.py
```

Do **not** overwrite the inference `.latest` files with an edited session; keep both sides for diff.
