# profile_records fixture

`profile_records.json` holds the golden encodings of the 13 golden profiles (`records`) and 52
CRC-valid or deliberately damaged records with the status the decoder must return
(`negative_records`), for the profile record format of
`contracts/profile_record/README.md` (plan 13, sections 6.8 to 6.10). It is produced only by the
reference model `contracts/signal_model/reference_model.py`; no C++ program can write it.

## Format

ASCII, LF line endings, written and read in binary mode, 77 lines, 20,714 bytes. One record per
line: `records` carry `name`, `length`, `record_hex`; `negative_records` carry `name`, `status`
(the numeric `Status` of section 6.1) and `record_hex`. Every negative record has a valid CRC
unless its name says otherwise, so each reaches the decoder check it is meant for.

SHA-256: `ffd48202976ae293332677c8b46df8e409fcfd91f1ddb4f2ee40bf3429216e31`.

## Emit and check

From the repository root:

```
python3 -I -S contracts/signal_model/reference_model.py --emit profile_records > contracts/fixtures/profile_records/profile_records.json
python3 -I -S contracts/signal_model/reference_model.py --check-fixtures
```

`--check-fixtures` and `test/test_sig_codec.cpp` / `test/test_sig_codec_fuzz.cpp` are loop C
entries.

## Rule

A change to this fixture is a contract change. The `architect` changes the reference model,
`firmware-core` re-lands the output. If the C++ result disagrees with the fixture, stop and
report; do not edit the fixture, the reference or the expected value.
