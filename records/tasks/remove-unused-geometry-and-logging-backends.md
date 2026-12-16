---
"id": "01a28126-77ae-7720-bc79-b154db51b943"
"name": "remove-unused-geometry-and-logging-backends"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Remove Box3D, Qhull, convhull_3d, OpenVDB, and spdlog. Keep installed APIs and default serial solver behavior."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Remove Box3D, Qhull, convhull_3d, OpenVDB, and spdlog from source and build configuration. Keep benchmark OBJ export and historical reports.

## Acceptance

- Static/shared and CLI build without those headers, packages, or variant flags. Check public headers and exports, preserved unsupported-repair behavior, exact default solver reports, and OBJ export. No change to downstream `c-asset-proc` or optional external CDT test oracle.

## Checks

- Windows Debug 60/60 and ReleaseFast with install and bench 78/78. Five frozen fixtures matched ordered hulls and probes in full cold/prepared/cached runs. Installed headers and 14 DLL exports match. Confirmed both unsupported repair flags still reject and OBJ export refuses an existing directory. Evidence: `build/bench/local-cleanup/`.
