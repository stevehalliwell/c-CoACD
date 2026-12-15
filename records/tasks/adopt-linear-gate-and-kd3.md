---
"id": "01a27bfe-6a7d-7693-9f02-c0c7bbd5221d"
"name": "adopt-linear-gate-and-kd3"
"created_at": "2026-12-15T23:16:40.701Z"
"desc": "Switch the default scoring paths and remove the vendored index."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Adopt [local scoring](../decisions/replace-vendored-nanoflann.md). No vendor nearest-neighbor dependency in source or build. Keep original hull backends.

## Technical contract

`deps_min_point_distance(a, b, &distance)` is allocation-free and uses no workspace. Face scoring retains two trees in caller-managed backing. Grow explicit DFS frames only when necessary; no fixed-depth rejection. Preserve strict C99, empty sentinels, score bits, RNG, tie order, and public API. Keep derived-code attribution.

## Acceptance

- Pass frozen ordered-neighbor and score checks in Debug/ReleaseFast. Check dual borrows, fixed capacity, deep work stacks, injected OOM, and reuse.
- Produce exact ordered hulls on frozen cases, including repaired Menger/Voron. Build and exercise installed static, shared C99, and CLI paths.
- Remove retired vendor sources, opt-in targets, and packages. Move historical local build artifacts outside the repo. Keep legal notices and historical context.

## Checks

- Five public controls/body/lid cases and spot holdout match frozen ordered bytes. Full solves, prepared replay, scored cuts, and final-cache checks pass where applicable. Repaired Menger and Voron match across two old/new cold runs each; four private fixtures match frozen references.
- Linux x86-64 install and tetrahedron CLI smoke pass. All 1,196 ordered-neighbor rows match the old Linux build exactly. Frozen digests include the original Linux and Windows results for the non-dyadic case.
- Clean Windows Debug/ReleaseFast install and tests passed (39/39 and 42/42 build steps). Optional ReleaseFast hull tests passed (31/31). Public headers and 14 DLL exports match the pre-change install; CLI tetrahedron OBJ matches the original bytes.
- Gate replay checks exact score bits. Allocation probe reports zero pair-gate requests and no retained payload. Reused 2,000-sample face score: zero new requests, 143,968 B retained, all released at teardown. Injected frame growth failure leaves the output unchanged; an input deeper than 256 levels succeeds with sufficient frames. Cold results are variable; no general speedup claim.
- Moved retired sources, known stale output/cache and comparison artifacts outside the repo to `CoACD-retired-score-evidence` (sibling directory). No retired source, package, or build target remains. Git history and BSD attribution remain.
