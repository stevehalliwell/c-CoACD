---
"id": "01a27b75-d436-729c-b86f-4ffebc47f297"
"name": "compare-double-precision-trial-hulls"
"created_at": "2026-12-15T20:47:29.334Z"
"desc": "Compare Qhull and convhull_3d trial replacements with Bullet or Qhull final held fixed."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Compared float QuickHull, double Qhull, and double-coordinate `convhull_3d` in the MCTS trial slot with Qhull and Bullet finals. Result: [retain QuickHull and Bullet](../decisions/retain-original-hull-backends.md).

## Technical contract

Use the opt-in benchmark on cube, L-prism, torus, and teapot body. Freeze the final backend per grid and keep trial fallback enabled. Export valid hulls, label by library and zero-delta fit grade against the original QuickHull/Bullet reference, and verify ordered hashes. Measure teapot cold solve with diagnostics off in fresh serial processes. Leave defaults and `c-asset-proc` untouched.

## Checks

- 24 exports reproduced ordered hashes; all passed closure and collision probes. Eight QuickHull control outputs match original grid. Both trial replacements with Qhull final produced the same ordered hull bytes on all four fixtures. With Bullet final, the two replacements differ on torus and body.
- Teapot body, Qhull final, three rotated-order blocks: QuickHull median **4.128 s** (4.038–4.248); Qhull **11.454 s** (10.800–11.680); `convhull_3d` **19.749 s** (19.536–20.215). All nine outputs match their diagnostic run. No broader speed or fit claim.
- Each teapot run used 11,079 trial requests, 5,974 clips, 31 cut searches, and 31 applied splits. With Qhull final, Qhull trial had no declines and `convhull_3d` had 599. Both raised missed p95 from 0.211% to 0.227% of source bounds diagonal versus the QuickHull/Qhull result, and reduced excess p95 from 6.410% to 6.288%. All three fail the original zero-delta gate on body.
- Native Box3D 0.2.0 probe: all six teapot exports built 8-child static compounds and attached 8 convex hulls to a dynamic body. Mouth stayed clear and bottom blocked. Reused Box3D objects from the consumer pin without rebuilding the consumer.
- Local artifacts: `build/bench/hull-trial-visuals/{qhull-final,bullet-final}/` (Blender scene, PNG, OBJ, TSV, ordered hashes); clean TSVs under `qhull-final/clean/`; native probe log `box3d-teapot-probes.log`.
