# Hull backend discovery journal

## 2026-12-15 — Frame

- Question: Which libraries can replace or supplement CoACD's 3D point-cloud hull builders, and what would change? Prioritize C implementations and Box3D.
- Mode: orientation for an experimental shortlist, not an adoption decision. No solver changes, install, benchmark claim, or ABI promises. Baseline: Bullet quantization and float QuickHull at `b270f7a`.
- Lenses: (1) point-cloud construction versus convex-shape validation or collision only; (2) C implementation versus a C ABI over C++, license and build footprint; (3) output indexing, coordinate/tolerance behavior, degeneracy and input limits; (4) consequences for trial hull scores, coverage and ordered output.
- Source boundary: upstream source, documentation and license first. Prefer versioned or pinned evidence where possible. Up to 16 discovered URLs. Treat current implementation availability as a snapshot, not a claim of ongoing maintenance.
- Sufficient for orientation: confirm Box3D's actual implementation and at least two other plausible candidates from primary sources; include caveats or rejected lookalikes. Differences in CoACD latency and quality require later measurement.
- Guides selected: current data for upstream availability/version snapshot; AI-assisted research for independent discovery and primary-source verification.
- Artifacts: `discovery/D-001/source-candidates.csv`, `first-blush/answer-analyst.md`, this journal.

## D-001 — Bounded source discovery

- Applied requested first-pass override: 12 URLs max, primary sources only, no delegation or analyst file. Identity, implementation language, point-to-facet path, and limits drive retention.
- Queried `Erin Catto Box3D GitHub hull b3ComputeHull`, `Qhull reentrant C qh_new_qhull Qt facets qhull`, and `3D convex hull C implementation point cloud libccd collision CGAL convex_hull_3 GitHub`. Followed upstream repositories instead of retaining search summaries. Rejected Box2D `b2ComputeHull`: 2D, not a 3D polytope builder.
- Resolved `erincatto/box3d` HEAD to `acf14675405ef8071bdbfbf054b4d7ebb5a5bd1a`. README credits Erin Catto; MIT text names him; `src/hull.c` credits Dirk Gregorius for portions. The search suggestion `b3ComputeHull` is not the constructor at this pin. Public `collision.h` declares `b3CreateHull` and `b3DestroyHull`; `src/hull.c` implements construction in C, not a C wrapper over C++. Source includes Box3D internal headers, so a standalone extraction is not established.
- Followed Box3D accessors to `types.h` and limits to `constants.h`. `b3GetHullFaces`, `b3GetHullEdges`, and `b3GetHullPoints` expose polygon loops: start at `face.edge`, follow `next` CCW, use `origin` to index packed points, then triangulate for CoACD. Limits are 128 each for vertices, faces, and undirected edges (256 half-edges), not 128 input points. Header rejects fewer than four points, coplanarity, and thickness below the larger of `B3_LINEAR_SLOP` and 0.1% of largest extent. `b3HullBuilder_Construct` shifts float input by the first point and stops adding conflict vertices when its budget expires; success alone does not establish full point-cloud coverage. Check containment explicitly.
- Followed Qhull to `v8.0.2` (peeled commit `613debeaea72ee66626dace9ba1a2eff11b5d37d`). Raw paths at the annotated tag object returned 404; release-tag paths worked. Pinned `qh-optq.htm` replaced the live manual URL after a local TLS error. `user_eg_r.c` shows the actual C `libqhull_r` path: `qh_new_qhull` with a `qhT` context, status check, facet traversal, cleanup. `libqhull_r.h` exposes facet vertices and `qh_pointid`; `Qt` gives triangles but can emit zero-area facets. Validate geometry and derive winding from facet orientation rather than assuming iteration order. Default coordinates are double; `QJ` changes input coordinates, not a transparent degeneracy fix. `COPYING.txt` permits redistribution subject to notice terms.
- Followed CGAL docs lead to `v6.0.1` source after direct docs fetch returned 403. `convex_hull_3.h` provides a C++ point-range-to-`PolygonMesh` overload and lower-dimensional paths; not a guaranteed closed 3D mesh on degenerate input. Header SPDX: `GPL-3.0-or-later OR LicenseRef-Commercial`. Retain as a C++ comparison, not a true C option; a C wrapper would not change implementation language or license.
- Checked pinned libccd README. Reject as a backend: GJK/EPA/MPR take support callbacks for convex objects and report collision or penetration, not a point-set boundary mesh. Retain as a collision-only counterexample.
- Stop after source inspection. No build, runtime, license compatibility, output order, or performance claims. Later comparison needs thin and coplanar cases, cap exhaustion, scale and translation, closed and oriented triangles, point coverage, ordered hull bytes, and downstream score changes against the baseline.

## First-pass review

- Independently checked Box3D mesh extraction and its builder budget, thin rejection, and output caps against the pinned code. Distinguish a mesh returned successfully from one containing all input points.
- Cross-checked options against Qhull `v8.0.2` source and the imprecision manual. Retain `libqhull_r` as the general double-precision C comparison, not an exact oracle. Do not assume triangulated output is nondegenerate.
- Compared `convhull_3d` and Karim Naaji's [`3d-quickhull`](https://github.com/karimnaaji/3d-quickhull/blob/master/quickhull.h). First is a compact double-precision option but computes on perturbed points. Second also perturbs some internal float coordinates and scans pairs for duplicate removal; no advantage established for CoACD's workload, so leave off shortlist.
- Sufficient for orientation. Keep current defaults; no backend build or comparison run.
