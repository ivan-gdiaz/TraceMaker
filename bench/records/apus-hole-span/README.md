# Via drill span and microvia minima

A track on In2 was rejected by the router because a neighboring F/In1 microvia
hole was checked on all layers. Apply hole clearance only over the physical
via span in exact fixed/routed checks, the track cache and standalone DRC.
Likewise, opposite-side microvias with disjoint spans do not collide in the
stackup. Through holes, overlapping via spans, NPTH and custom constraints
remain obstacles. Via span uses top/bottom, including unflashed annuli.

Native KiCad 10.0.8 fixtures establish the boundary:
- opposite: an In2 track near a F/In1 microvia: zero geometry errors.
- same: the track on In1: one clearance plus one hole-clearance error.
- disjoint-vias: F/In1 and B/In2 vias 0.2 mm apart: zero geometry errors.
TraceMaker now matches each native error-count set. Native dangling-via
warnings are expected for these small fixtures.

The same comparison exposed another false report: the standalone DRC used
through-via diameter/drill minima for microvias. It now uses microvia minima,
with matching custom diameter/hole constraints retaining precedence.

Validation: GCC 13 CPU build with warnings as errors; 820697 assertions in
59 test cases across test_hole_layer_span, test_design_rules, test_flashing
and test_plane_smd. Test source is included in the normal tm_tests target.
The focused executable was linked against the same built CPU libraries.

A local APUS segment previously rejected after 393220 expansions routes in
60 expansions with the correction. This is a diagnostic segment, not a new
completed net. APUS full-board routing remains incomplete and needs native
refill, DRC and connectivity checks before adopting any candidate.
