# Cycle 15 diff refuter: protocol-parity (saved by orchestrator)

Result: 0 critical, 0 major, 2 minor. Compared new code to 1659031 directly.
Byte-identical (checked): CRLF vs bare-LF per reply; 274-B reply buffer sufficient; legacy a,L,n,N,p,P,R,r,s,S,X,c,C; whitelist and letter-by-letter fallback; scanU32 vs newlib %u incl. N1-N8; scanWord vs %7s; parseLong32 vs 32-bit strtol; JSON scanner quirks (decode, truncation 63/2047, typeIs, getId); every ack and drop counting; manager format strings, clamp, NVS saves, ui_update calls, dropdown sync, STAT/ISRCOST; tel fields and defaults; AppHost LOAD oom / not-found; command ordering vs CLI.
1. minor VERIFIED — Dispatch.cpp serialPoll `{` branch: stray 0x7B at a command boundary opens JSON mode and swallows bytes to LF ("{XNR" old replied label/1/rpm, new nothing; "{RPM 1500\n" old OK, new nothing). = plan residual E6 (accepted). S1 script sends no 0x7B.
2. minor (code-read) — app_bus::call undelivered (manager not started / queue full 1 s): LOAD missing → "ERR queue full" (old "ERR no such pattern x"); DELETE → "ERR queue full", file kept; `s` silently skipped; loop() blocked ≤1 s. = plan residuals E1/E1b (accepted; fault-only).
