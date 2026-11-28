# Isolated APUS microvia-in-pad adapter

Binary: `build/cpu-only/src/app/tracemaker`; its SHA-256 is in `binary.sha256`. Main TraceMaker is unchanged. No fabrication rules changed. This is an experimental adapter, not a general benchmark-qualified release.

The exact pad-center fallback first tries the legal through via, then—only with microvias enabled—an outer-to-adjacent-inner microvia. The selected type, diameter, drill and layer span survive the search and commit unchanged. It does not emit buried vias or turn through vias into micros after routing.

## Evidence

- GCC 13 CPU Release build passed with existing `-Werror`. Two inherited GCC warning fixes are in the diff.
- Directed microvia integration passed all 12 cases: F/In1 and B/In2, option disabled, board veto, micro type veto, through type veto, and legal through control. Through minimum .35 mm; micro .25/.1 mm; no .25 mm through via; no buried via.
- The original main binary fails the first blocked-through case with one open connection, proving the issue reproduces. Full fixture boards and route commands are in `build/micro-inpad-old` and `build/micro-inpad-new`.
- `git diff --check`, decisions check and docs check passed (39 docs pages, 0 errors/stale).
- The normal plane_smd regression routed defaults 41/47 with zero vias, options 49/49 with 42 vias and internal refill 0 open, then could not run native DRC: the installed `kicad-cli` is a shim with no selected target. Its explicit router-only rerun is recorded separately. No native fixture pass is claimed.
- Quick benchmark was attempted but stopped because the required external PCBench board fixtures are absent. Catch2 is unavailable and existing CMake configuration has tests disabled; directed Python integration is separate.

APUS output still requires native KiCad refill, uncapped DRC, all-net UUID identity and connectivity comparison under its unchanged original sidecars. Parent agent performs that gate on every PCB candidate before adoption.
