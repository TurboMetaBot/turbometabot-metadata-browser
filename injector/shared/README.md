# Injector shared contract library

Static library `tmbi_shared` linked by both `injector/app` and `injector/plugin`:

- `tmbi/IpcConstants.h` — pipe name + protocol version + op names
- `tmbi/Framing` — 4-byte little-endian length-prefixed messages
- `tmbi/MetadataModel` — versioned product + asset draft JSON (ContentType, categories, compat, ObjectCompats, thumbnail paths, revision)
- `tmbi/ReviewAttention` — red/yellow review attention evaluator (TMBI-50/91; YAML-driven rules + defaults; Full Body requires By Function, Partial Body does not)

See `docs/HANDOFF.md` and `docs/DesignContract.md` (§0 attention, §1.1 explorer/bulk-edit).
