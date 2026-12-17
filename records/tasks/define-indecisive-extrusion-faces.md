---
"id": "01a281ec-422a-7006-bb38-51c78e878a74"
"name": "define-indecisive-extrusion-faces"
"created_at": "2026-12-17T02:54:34.026Z"
"desc": "Skip extrusion faces with no decisive first-hull point; preserve ordered output for defined cases."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/arena-back-remaining-solver-stages"]
---
## Outcome

Define an extrusion overlap face with no decisive first-hull point as ineligible. Continue to later faces in order.

## Technical contract

Use existing `1e-8` classifier and FP grouping. Preserve point, face, pair and output publication order on defined inputs. No API, extrusion margin, rebuild or broader degeneracy policy change.

## Acceptance

- A thin box with an indecisive first face still extrudes on a later separating face. An all-indecisive mesh stays unchanged.
- Existing ordered extrusion and combined finalization dumps match `0787436` on defined inputs. Do not use undefined old output as an oracle.

## Checks

- Windows ReleaseFast/`znver4`: both new cases pass. Existing ordered extrusion dump matches the prior library byte-for-byte (21,038 B). Active finalization digest matches `104a10564a2fc4a1`. The prior optimized library also happened to pass both new cases; its result is not the oracle for undefined behavior. Evidence: `build/bench/post-arena-correctness/extrusion-windows.log`.
- Linux `x86_64-linux-gnu.2.36` / `znver4`, targeted extrusion UBSan at `-O1`: passes both new cases and matches the prior 518-line ordered dump (`linux-ubsan.log`).
- Combined active finalization digest `104a10564a2fc4a1` matches on both platforms. Windows CLI extrusion OBJ and WRL match (`build/bench/post-arena-correctness/cli/`).
