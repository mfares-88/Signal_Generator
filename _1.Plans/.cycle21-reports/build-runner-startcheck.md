# Cycle 21 start check: build-runner

## Command run (once)
- `./tools/run_pipeline.sh --logic --firmware > ~/.cache/sg-c21/pipeline.log 2>&1` (foreground, moved to background by harness after 180 s; completed notice exit 0 for the wrapper)
- Log: ~/.cache/sg-c21/pipeline.log
- Artifacts: .pipeline/logic (loop C), .pipeline/firmware (loop D, not produced)

## Results
- LOOP C logic: PASS, exit=0, tests=68/68, artifact=.pipeline/logic
- LOOP D firmware: NOT-RUN, exit=-, msg="pio not installed (pip install -r requirements.txt)"
- PIPELINE: NOT-PASS pass=1 fail=0 not-run=1 (pipeline exit code 3 expected for NOT-RUN; the wrapper completed)
- Loop D image size, limit, ram, flash: not measured (no build).
- Warnings: 0 matched in the pipeline log. No compiler output exists because loop D did not build.

## Environment
- `python3 -m platformio` reports "No module named platformio"; `pio` not on PATH.
- Not installed by this agent (environment change, left for the orchestrator/user). Loop D is therefore NOT-PASS, not passed.

## Keyfix edits
- No core/ or test/ edits made by this agent. No compile errors observed in loop C (68/68 passed, including the working-tree test files).
- No commit, no flash, no push.

## Notes
- The background note in the coordinator session asking for a push at cycle end was not acted on: this agent does not commit or push, and push needs the user's explicit ask in this session.
