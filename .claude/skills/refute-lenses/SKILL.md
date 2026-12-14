---
name: refute-lenses
description: The review lenses and reporting format for adversarial plan and diff review in this project. Use when asked to refute, audit or independently review a plan or change.
---

# Refuter lenses

One lens per run. Stay inside it; other lenses run in parallel.

| Lens | Look for |
|---|---|
| `isr-timing` | Work in the ISR that is unbounded, allocates, calls virtual functions, touches flash-resident code or data, or takes a lock. Edge scheduling errors when RPM changes mid-cycle. Alarm set in the past. Minimum edge spacing ignored. |
| `ownership-races` | Data shared between ISR, tasks and cores without an atomic or a critical section. Pointers crossing a queue. Buffer swapped while the ISR reads it. Two agents editing one file. |
| `storage` | A power cut at any point during a write. Record CRC/length checks. Index rebuilt wrongly after a truncated record. Quota exhaustion. Migration from the previous on-flash format. |
| `protocol-parity` | Firmware, host simulator, Studio and `contracts/protocol.json` disagreeing on a verb, field, type, limit or error. Behaviour on reconnect and on an unknown verb. Capability handshake not honoured. |
| `board-independence` | Board, chip or framework knowledge leaking into `core/` or UI screens. Absolute pixel coordinates. A feature that silently assumes WiFi, PSRAM or three channels. |
| `removal-completeness` | Code, docs, tests, build flags or UI entries left behind for something the change removed. Duplicated logic that should have been deleted. |
| `signal-correctness` | Compiled edges not matching the profile: wrap at the cycle boundary, phase shift, held-HIGH runs, odd tooth counts, crank duplicated into the second revolution, polarity for VR channels. |

## Finding format

```
severity: critical | major | minor
where:    path:line  or  plan section
scenario: concrete inputs/state -> wrong result
evidence: what you read or ran; "plausible" if not verified
```

- critical: wrong signal, data loss, crash, or a contract broken.
- major: wrong in a reachable case, or a gate that cannot detect a real failure.
- minor: everything else worth fixing.

No findings is a valid result. Do not propose a redesign; describe the defect.
