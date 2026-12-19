# Gate V refute, lens isr-timing (measurement correctness): idf/tools/bench_cycle.py vs plan 21 §6.8, rev 4 N1/N2

Files read: idf/tools/bench_cycle.py, plan §6.8 / B-P4.6b / B-P4.7 / §19-§20, idf/main/bench.cpp (live line, 1000 ms).
Commands run (read-only, no builds):
- `python3 idf/tools/bench_cycle.py --selftest` -> `SELFTEST pass=7 fail=0`, all M14(a)-(g) ok.
- Scratchpad mutation harness (copies of the script, one edit each, re-run --selftest): see table.
- Scratchpad probe (synthetic logs, 1 line/s, same model as `synth`): see F1, F2.
- Exit-code probes (missing file, usage error): see F4.

## Arithmetic review (no defect found)
- Seed: c_nom = slots*per/40, k_n = round(d/c_nom), guard `k<=0 or k>=per/8`, c1 = median(d/k). Matches §6.8 step 1. Margin: true slot up to 4 ticks off per moves a k_n=50 pair by 0.27%*50 = 0.13 < 0.5. OK.
- Long range: k = round(span/c1) from the measured c1 (not per); c0 = span/k; k_n = round(d/c0); `sum(kn)==k` check present; p0 = c0/slots; ticks_per_slot = p0*40; resolution = 2*J*40/(k*slots). Matches step 2.
- J = max|d_n - k_n*c0| on a difference of two (unwrapped) stamps. Matches. cum_bound = 2*J, requires k >= k_s. Matches step 4. Derivation re-done: err(cum) <= J + k_s*J/k <= 2J. OK.
- lost = round(cum/p0): with 2J <= p0/2 a true lost=0 gives |cum| <= p0/2 and a true lost=1 gives cum >= p0/2; sign handled (negative lost also FAIL). OK.
- Verdict order: quiet_clean=0 -> NOT-DECIDED; lost!=0 FAIL; mx-J>p0/2 FAIL; mx+J<=p0/2 PASS; else NOT-DECIDED. Matches step 5.
- Wrap: unwrap adds 2^32 when value falls by more than 2^31, over the union of both ranges in sequence order; pairs inside a range are consecutive samples. Case a-g put the wrap inside the quiet range; `nounwrap` mutation fails 5 of 7. OK.

## Findings

### F1 major - B-P4.6b "60-2 / 100 RPM" cannot be evaluated: seed always fails
where: bench_cycle.py:98-100 (`k <= 0 -> reason=seed`), plan B-P4.6b (100 RPM row), bench.cpp:29 (live every 1000 ms)
scenario: 100 RPM, 4-stroke, cycle 1.2 s, one `live` line per second. Each line carries the last cycle start before the sample, so about 17% of neighbouring pairs show the SAME cycle start (d_n = 0, k_n = 0). `any(k <= 0 ...)` then returns NOT-DECIDED reason=seed on every run.
evidence: verified by probe: 100 RPM synthetic log (true_ticks 44444, slots 1080, quiet 1:62, stress 62:122), 50 seeds -> 50 x `NOT-DECIDED reason=seed`; the same log at 1000 RPM -> 50 x PASS. The row asks for this setting, so it yields no number (safe direction: never a false PASS), but the 60 s runs are wasted and the estimator never gets to resolve a slot at low RPM.

### F2 major(low) - equal-length quiet and stress ranges turn NOT-DECIDED about half the time
where: bench_cycle.py:127 (`k >= k_s`), plan B-P4.7 ("quiet range 60 s (not shorter than the stress range)")
scenario: the plan says 60 s for both. With 60 pairs each, k and k_s each differ by plus or minus a cycle or so depending on sample phase, so `k >= k_s` is a coin flip. Only the self-test's 61 vs 60 pairs hides it.
evidence: probe, 200 seeds densest, quiet 1:61 / stress 61:121 -> 103 x NOT-DECIDED reason=quiet-shorter-than-stress, 97 x PASS; quiet 1:62 / stress 62:122 -> 200 x PASS. Safe direction (no false PASS), but the row text and the selftest ranges disagree, and a user following B-P4.7 literally gets NOT-DECIDED on about half the runs.

### F3 minor - several verdict branches are not covered by the seven cases (M14 partly vacuous)
where: bench_cycle.py:99, :114, :127, :133, :131
scenario: mutations that survive `--selftest` (7/7 still pass): remove the `sum(kn) != k` count check; remove the seed guard; drop `k >= k_s` from quiet_clean; `mx + J <= p0/2` -> `mx <= p0/2`; `mx - J > p0/2` -> `mx > p0/2`; `lost != 0` -> `lost > 0` (no negative-lost case: (f) has lost=-1 but exits earlier as NOT-DECIDED); c0 := c1 (median) instead of span/k; lost computed with per/40 instead of p0; c1 mean instead of median. No case has `max` near p0/2, so the near-limit NOT-DECIDED branch and the J-margins in both limits are untested.
evidence: ran each mutation on a scratchpad copy: killed = longk_nom (3 fail), lost_int (1), cum_abs (5), J_half (1), nounwrap (5), J_mean (2). Survived = the nine listed above. The N1-critical mutation (rounding the long range against the nominal period) IS killed by (b)/(c); cases (a)-(g) are therefore not vacuous for N1 and for the lost/late/jitter/wrap behaviour, but not for the guards and margins.

### F4 minor - exit codes disagree with the documented ones
where: bench_cycle.py:24 (doc: 3 = bad input), :243, :241
scenario: missing log file -> uncaught FileNotFoundError, exit 1 (the FAIL code). Usage error / bad range `1` -> argparse exits 2 (the NOT-DECIDED code). Exit 3 is never produced. A caller testing `rc` sees FAIL or NOT-DECIDED for a bad invocation.
evidence: ran `bench_cycle.py /nonexistent --quiet 1:2 --stress 3:4` -> traceback, rc=1; no-argument run -> rc=2.

### F5 minor (plausible, not verified on hardware) - the late-wrap test sees only about 2% of wraps
where: §6.8 step 5 `max - J > p0/2`, bench.cpp live cadence 1 s
scenario: the stress range has about 3000 wraps and the script reads 60 of them (one per second). A single wrap served more than half a slot late is flagged only if it is the sampled one; `lost` (cum) does not move for a stamp-only delay (case (e): cum 1.98 while max 18). PASS therefore means "no loss or merge, and no late sampled wrap". The plan text says "a wrap certainly more than half a slot late" without that sampling caveat. Plausible; depends on how the firmware writes the stamp, which this lens did not read.
