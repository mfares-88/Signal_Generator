# Refuter (storage) on plan 14 — no critical
1. MAJOR: bench N0/N1 cannot detect lost invert_mask (set value 0x00 = default; no serial invert cmd). Fix: N0 sets a non-default mask via touchscreen (user's own preference is 0x01).
2. minor: rollback to 6c16d3d then forward strands comp_* keys under schema_ver 3 (COMP or legacy 's' rewrites them; Current never erases). Fix: erase retired keys idempotently on every boot or on Current too.
3. minor: schema_ver read error other than OK/NOT_FOUND has no action; must not map to Stamp. Define: log, touch nothing.
4. minor: Stamp leaves comp_* if present; log says "factory defaults apply" while stored keys load.
5. minor: mig_from=0 indistinguishable from absent key.
6. minor: storedSchema()/migratedFrom() before/after migration on the migrating boot undefined.
Verified: nvs_find_key nvs.h:521, nvs_erase_key :542, nvs_commit :577; begin() in setup before tickRpmDebounce.
