# Gate V3 refute, lens isr-timing (measurement correctness, test strength): idf/tools/bench_cycle.py vs plan 21 §24

Files read: idf/tools/bench_cycle.py (working tree, 368 lines), plan §6.8, §24, B-P4.6b/B-P4.7 cells, platform-esp-bench24.md, diff-refute-V2-bench.md.
No builds, no board. Scratch: ~/.cache/sg-c21/v3-mut/ (base.py = copy, mut.py = 40-mutant harness, probe.py).

## Commands and results
- `python3 bench_cycle.py --selftest` -> `SELFTEST pass=20 fail=0`, rc=0 (a-t all ok; reasons printed and checked).
- Exit codes: `/nonexistent --quiet 1:2 --stress 3:4` rc=3, one stderr line, no CYCLE line; no arguments rc=3; `x --quiet 5:5 --stress 6:7` rc=3; `--quiet 1` rc=3. Matches §24.5. A log with one live line missing -> `NOT-DECIDED reason=gap(n=70)`.
- 40 own mutants, one edit each on a scratch copy, each run through `--selftest` (first run had a harness bug: three patterns also occur in the docstring and `replace(..., 1)` hit the docstring; fixed to last occurrence and re-run; the table is the corrected run).

## §24 as written: implemented
- cycle-ge-line: `seed_step` checks `k_n <= 0` first, then `k_n >= per/8` (reason=seed). Yes (L86-91); case l kills removal (M04), case k kills seed-guard removal (M02).
- stall: `any(kk<=0 for kk in ks)` -> FAIL reason=stall, after step 3 and before quiet_clean (L152). Yes. Case q kills removal (M17) and `<=0`->`<0` (M18).
- cum_bound = J x (1 + k_s/k); quiet_clean = J<=p0/4 and cum_bound<=p0/2; reason quiet if J>p0/4 else cum-bound; CYCLE line prints cycles_quiet/cycles_stress immediately before verdict= (L149-159, L169-180). Yes.
- Row text: B-P4.6b crank-only 120-slot 60-2 with 170-line 100 RPM range is exercised by case m (PASS, resolution 0.0047, k_n in {1,2}); case l covers the 720-degree limit. The plan's in-place cells (L623, L624, §6.8 steps 4-5) are not rewritten; §24 header says it supersedes them (see F3).
- F4/F5 wording and docstring: done.
No defect found in §24 conformance and none in the arithmetic (cum_bound derivation re-done: error of cum <= J + k_s x J/k).

## Mutants (killed = `--selftest` exit 1)
| # | Mutant | Result | Killing case |
|---|---|---|---|
| M01 | `sum(kn) != k` check removed | KILLED | j |
| M02 | seed guard `k>=per/8` removed | KILLED | k |
| M03 | seed guard `>=` -> `>` | SURVIVED | none; equivalent (per/8 = 92.6 is not an integer; `k_n` integer) |
| M04 | `k_n <= 0` seed guard removed | KILLED | l (exception) |
| M05 | restore `k >= k_s` in quiet_clean | KILLED | h |
| M06 | `cum_bound` = 2J | KILLED | i |
| M07 | cum_bound clause dropped | KILLED | i |
| M08 | `mx + J <= p0/2` -> `mx <= p0/2` | KILLED | n |
| M09 | `mx - J > p0/2` -> `mx > p0/2` | KILLED | o |
| M10 | `lost != 0` -> `lost > 0` | KILLED | p |
| M11 | c0 := c1 | KILLED | r |
| M12 | lost from per/40 | KILLED | t |
| M13 | median -> mean | KILLED | j, s |
| M14 | `J <= p0/4` -> `J <= p0/2` | **SURVIVED** | none in the 20; killed by a probe: jitter +-3, quiet 1:62, stress 62:72 (10 pairs): base NOT-DECIDED quiet, mutant NOT-DECIDED near-limit with quiet_clean=1 |
| M15 | `J <= p0/4` -> `p0/3` | SURVIVED | none |
| M16 | `J <= p0/4` -> `p0/8` (tighten) | SURVIVED | none (healthy J=2.0 vs p0/8=2.3: also a margin of 0.3 us) |
| M17 | stall rule removed | KILLED | q |
| M18 | stall `kk<=0` -> `kk<0` | KILLED | q |
| M19 | stall check moved after quiet_clean | **SURVIVED** | none; probe: jitter +-3 with a repeated stamp in stress: base FAIL stall, mutant NOT-DECIDED quiet |
| M20 | cum_bound ratio inverted (k/k_s) | KILLED | i |
| M21 | `cum_bound <= p0/2` -> `<` | SURVIVED | equivalent (float equality) |
| M22 | lost round -> int | KILLED | d, p |
| M23 | resolution_ticks loses the factor 2 | **SURVIVED** | none; case m only checks `res_le`, an upper bound, so an underestimate passes; probe: value halves (4.9e-5 -> 2.5e-5) |
| M24 | unwrap disabled | KILLED | 18 cases |
| M25 | `mx = max(x)` without abs | SURVIVED | none (negative-residual wraps untested; case p exits as lost=-1 first) |
| M26 | stress k_n rounded against nominal c_nom instead of c0 | SURVIVED | equivalent at the real settings (needs k_n >~ 185 at 0.27 % error; real k_n is 50 per pair, 1-2 at 100 RPM) |
| M27 | reason condition `J > p0/4` -> `J > p0/2` | KILLED | g |
| M28 | dead guard `k <= 0` after seed removed | SURVIVED | equivalent: unreachable once the seed step passed (dead code) |
| M29 | J = mean instead of max | KILLED | f, g, o |
| M30 | k_s = sum(ks)+1 | SURVIVED | none (cycles_stress print not asserted except in precondition h/i inequalities) |
| M32 | cum = sum of abs(r) | KILLED | 10 cases |
| M33 | gap check removed | SURVIVED | none: branch not in the 20 cases (without it: KeyError traceback, rc=1 = the FAIL code) |
| M34 | slots-consistency check removed | SURVIVED | none (untested branch) |
| M35 | no-per check removed | SURVIVED | none (untested branch) |
| M36 | late check removed | KILLED | e |
| M37 | exit map FAIL/NOT-DECIDED swapped | SURVIVED | none (selftest never checks rc of a CLI run; §24.5 acceptance commands cover only rc=3) |
| M38 | seed pairs truncated by one | KILLED | 16 cases |
| M39 | TIMER_MHZ 40 -> 39 | KILLED | h only (single killer) |
| M40 | p0 = c0/(slots-1) | KILLED | a, b, c, m |

Count: 39 mutants in the table (M31 was a no-op and is dropped); 24 killed, 15 survived: 4 equivalent or dead code (M03, M21, M26, M28) and 11 real test gaps (M14, M15, M16, M19, M23, M25, M30, M33, M34, M35, M37; M37 is a CLI-level gap rather than a selftest one).
The 9 earlier survivors (V2 F3): all nine are now killed (count check j; seed guard k; k>=k_s h; mx+J n; mx-J o; lost>0 p; c0:=c1 r; per/40 t; mean s/j). The platform-esp "reason checking removed from harness" mutant cannot be run alone (no effect on correct code); I confirmed the six reason-label swaps' purpose via M27 (killed by g, which only fails because reason is compared).
`J <= p0/4` -> `p0/2` (the worker's extra survivor): confirmed SURVIVED.

## Findings

### F1 minor - the p0/4 quiet-jitter limit is untested, and so are the stall-before-quiet ordering and the resolution value
where: bench_cycle.py:156 (`J <= p0/4`), :152 vs :156 (stall order), :137 (resolution), selftest cases f/g/q/m
scenario: (a) With k_s >= k the clause `cum_bound <= p0/2` already implies `J <= p0/4`, so every case with equal-length ranges is blind to the constant; changing it to p0/2, p0/3 or p0/8 passes 20/20. It matters only for a stress range shorter than the quiet range, which no case has. (b) Case q uses +-1 us jitter, so quiet is clean and the §24.2 rule "stall is checked before quiet_clean" is not exercised: moving the stall check after quiet_clean passes 20/20; with +-3 us jitter and a frozen stamp the mutant returns NOT-DECIDED where the spec says FAIL. (c) Case m only asserts `resolution_ticks <= 0.01`, so a wrong formula that gives a smaller number passes; B-P4.6b's statement "S3 value 2 holds" uses `resolution_ticks <= 0.1` (margin 20x at 100 RPM, 2000x at densest, so a factor-2 slip would not change a verdict today).
evidence: ran M14/M15/M16/M19/M23 (table); probes in ~/.cache/sg-c21/v3-mut/probe.py and the inline run (base vs mm14 / mm19 / mm23). Fix is a test addition (short-stress case at jitter 3; q with jitter 3; an equality check on resolution), not a script change.

### F2 minor - three input-validation branches and the CLI exit mapping have no selftest case
where: bench_cycle.py:103-110 (gap, no-per, slots), :364 (exit map)
scenario: removing the gap check turns a log with a missing line into a KeyError traceback, exit 1 = FAIL; removing the exit map swap passes selftest. A user who loses one serial line gets FAIL instead of NOT-DECIDED if the guard regresses.
evidence: M33, M34, M35, M37 survive; with the guard intact the CLI gives `NOT-DECIDED reason=gap(n=70)` (ran on a log with line 70 deleted). §24.6 fixes the 20 cases, so this is outside the ruling; reported for completeness.

### F3 minor - plan text still contradicts the script in three places (architect/plan owner)
where: plan L623 (B-P4.6b Step cell: "60-2 / 100 RPM", no crank-only/120-slot/170-line wording), L624 and §6.8 steps 4-5 (`k >= k_s` required), §24.6 cases n/o ("jitter 0")
scenario: the §24 header says it supersedes those cells, so a reader of §24 is right, but an operator working from the B-P4.6b row alone selects the 720-degree 60-2 at 100 RPM and gets `cycle-ge-line` (the F1 trap again). Separately, §24.6 says cases n/o use "jitter 0"; the script uses +-1 us (worker deviation). 
evidence: grep of the plan. Jitter-0 probe: seed 2, late 9 -> `PASS` (J = 0.0 exactly, max 9.0 <= 9.26); late 10 -> `FAIL reason=late`; the near-limit branch is unreachable at J = 0 because 20007 us is an integer (741 ticks x 1080 / 40) so every stamp difference is exact. Thus the worker's +-1 us jitter is **justified**, and the plan text should say so.

### F4 minor - cosmetic: a stall FAIL prints `quiet_clean=0` (and only the stall)
where: bench_cycle.py:152 returns before quiet_clean is computed; field keeps its default 0. Case q's printed line shows `quiet_clean=0 ... verdict=FAIL reason=stall` although the quiet range was clean (J=2.03). Anyone reading the line as "quiet range was dirty" is misled; the verdict is right. evidence: --selftest output of (q).

## Cases n/o jitter justification
Justified (F3). Further, with +-1 us jitter and seed 2 the n/o windows are narrow: a 100-seed scan shows late=9 gives near-limit 95 %, PASS 5 %; late=10 gives near-limit 86 %, FAIL 14 %. The fixed seed plus the precondition assertion means the selftest is deterministic and cannot silently drift (precondition failure is WRONG). Python's `random.Random(seed)` stream for `random()/uniform/randint` is stable across 3.x, so no portability risk found.

## Not covered / hardware-deferred
Real-board stamp behaviour (A-R6-1 stall field in bench/stat, late stamp writes, 1000 ms live cadence) is hardware-deferred and was not read in firmware by this lens.
