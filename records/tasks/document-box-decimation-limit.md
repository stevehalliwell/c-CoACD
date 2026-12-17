---
"id": "01a281ec-422a-7432-a4fe-1a7a632036a2"
"name": "document-box-decimation-limit"
"created_at": "2026-12-17T02:54:34.026Z"
"desc": "Document the eight rows emitted by box rebuilds and preserve existing sub-eight target behavior."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/arena-back-remaining-solver-stages"]
---
## Outcome

Document why box mode emits eight vertex rows even when the decimation target is lower.

## Technical contract

Document the current CLI and C/C++ contracts. Preserve accepted requests and ordered results. Do not clamp, reject, change approximation mode, or harden unrelated vertex targets.

## Acceptance

- CLI docs and installed API comments distinguish the collapse target from the eight emitted rows.
- Directed box outputs below eight and at eight retain eight rows; lower targets can change box bounds. Existing C context settings stay accepted.

## Checks

- Existing decimation tests confirm different bounds at targets four and five. New C context checks retain eight rows at targets four and eight. Windows ReleaseFast test/install/bench/build-bench 102/102 and Debug 82/82; Linux ReleaseFast install/build-bench 20/20 and installed strict C99 shared test passed.
- Installed header edits are comments only; all 14 Windows export names and ordinals matched. Default, box, restricted budget and extrusion CLI OBJ/WRL matched. Evidence: `build/bench/post-arena-correctness/`.
