---
"id": "01a27b5e-88b3-7c0a-a0a2-959dfbbc435d"
"name": "export-hull-backend-comparisons"
"created_at": "2026-12-15T20:22:02.675Z"
"desc": "Export grouped OBJ and visual comparison for baseline, Box3D final and Qhull final."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Make baseline, Box3D final, and Qhull final hull sets inspectable on the same public meshes without changing consumers or defaults.

## Technical contract

- Use the opt-in benchmark. Keep MCTS trials on QuickHull with legacy Bullet fallback. Vary only partition/final/merge hull backend.
- `--hull-obj-dir NEW_DIR` exports valid cold hulls as one full-precision grouped OBJ per case. Export outside the solve timer. Reject existing destination. Keep valid meshes that fail fit; label quality grade and preserve the failing result status. Do not export invalid geometry.
- Compare cube, L-prism, torus, and teapot body. Use frozen references and zero-delta fit gate. Create a local Blender scene and a common-camera PNG with shared placement and scale per mesh. OBJ coordinates stay unchanged.

## Acceptance

- Round-trip all OBJ sets to the benchmark's ordered binary format and match each report hash.
- Show backend and fit grade. Colors identify hulls within a result, not correspondence across results.
- Leave public API, production defaults and `c-asset-proc` unchanged.

## Checks

- Four public fixtures × three backends: 12 grouped OBJ files, 54 hulls. All ordered hashes round-tripped; a tampered export was rejected. No output directory overwrite; default bench help does not expose experimental flags.
- Both candidates passed the fit gate on cube and L-prism and failed it on torus. Box3D matched the teapot body fit gate; Qhull did not. All 12 results passed closed outward geometry and fixture probes.
- Blender 4.5.11 rendered the shared-camera contact sheet. Local artifacts: `build/bench/hull-visuals/{comparison.png,comparison.blend,verified.json}`. OBJ geometry is not rescaled or rotated.
- Review this comparison before exporting the next round with Bullet fixed and trial backend varied.
