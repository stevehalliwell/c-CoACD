---
"id": "01a28733-b612-7e1f-8e80-6ab7d537bbe0"
"name": "build-openvdb-repair-with-zig"
"created_at": "2026-12-18T03:30:42.834Z"
"desc": "Replace the CMake checkpoint with an opt-in Zig OpenVDB build. Keep default Zig build dependency-free."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Build CoACD with Zig only. Replace the temporary CMake checkpoint without dropping the verified OpenVDB behavior.

## Technical contract

- Keep `zig build` dependency-free and retain installed artifacts and defaults. Opt in with `zig build -Dtarget=x86_64-windows-msvc -Doptimize=ReleaseFast -Dmsvc-libc=... -Dopenvdb-prefix=... -Dopenvdb-library=...`.
- Use matching Windows MSVC STL and CRT with the existing OpenVDB dependency closure. Compile CoACD in Zig. Do not fetch or build OpenVDB itself in this slice. Leave solver code, repair algorithm and cache semantics unchanged.
- Keep the previous published checkpoint available for downstream qualification. No consumer pin changes or profiling in this slice.

## Acceptance

- `zig build test install` can qualify, repair and reuse output in the opt-in build. Auto/Off stay exact on valid geometry; no-repair build still refuses forced repair. Keep installed C/C++ names and exports.
- Run the unchanged Workbench bridge and preview check against the resulting MSVC ABI DLL. Remove active CMake entry points and build instructions only after the Zig path works.

## Checks

- Windows Zig 0.17: default ReleaseFast and Debug `test install` passed 99/99 steps each. MSVC ABI ReleaseFast `test install build-bench` passed 104/104 with and without the prebuilt OpenVDB closure. No dependency rebuilt. Invalid target and missing package library refuse at configure time.
- Installed MSVC ABI DLL exports all 14 checkpoint names. Native MSVC C client passed using the installed headers and import library. CLI Auto repaired and wrote the qualified derivative and hulls for an open cube; Off refused without output. An MSVC build without OpenVDB refused On.
- Unchanged Workbench cut-axis, worker bridge and full preview checks passed with the installed Zig DLL. No consumer pin change. Native fit/clearance, dependency packaging from source, and other repair targets remain unqualified.
- Kept libc++ frozen results. Added exact MSVC ABI expectations from the no-repair control. The legacy allocation test now counts only pointers it allocated; it still checks all three output allocations and failure cleanup.
- Removed the root CMake entry point and package reference. [README](../../README.md#optional-openvdb-repair) documents the supported build. Raw local evidence: `build/bench/zig-openvdb/`.
