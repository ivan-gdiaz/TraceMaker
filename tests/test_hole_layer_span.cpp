// SPDX-License-Identifier: GPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <string>

#include "drc/drc.hpp"
#include "io/kicad/board_reader.hpp"
#include "route/obstacles.hpp"

using namespace tmk;

namespace {
model::Board span_board(const std::string& via) {
  return io::read_board(sexpr::Document::parse(
      R"((kicad_pcb (version 20240108) (generator "test")
        (layers (0 "F.Cu" signal) (1 "In1.Cu" signal) (2 "In2.Cu" signal) (31 "B.Cu" signal))
        (net 0 "") (net 1 "SIGNAL") (net 2 "OTHER")
        (gr_rect (start 5 5) (end 15 15) (stroke (width .05) (type default)) (layer "Edge.Cuts"))
      )" + via + ")"));
}

model::DesignRules span_rules() {
  model::DesignRules r;
  model::NetClass c;
  c.name = "Default";
  c.clearance = 75'000;
  c.track_width = 100'000;
  r.classes.push_back(c);
  r.minimums.hole_clearance = 150'000;
  r.minimums.hole_to_hole = 250'000;
  return r;
}
}  // namespace

TEST_CASE("Via hole obstacles respect the physical layer span for tracks", "[route][hole_span]") {
  const int type = GENERATE(0, 1, 2, 3);
  const int layer = GENERATE(0, 1, 2, 3);
  const int tops[] = {0, 2, 1, 0}, bottoms[] = {1, 3, 2, 3};
  const std::string specs[] = {
      "micro (layers \"F.Cu\" \"In1.Cu\")",
      "micro (layers \"In2.Cu\" \"B.Cu\")",
      "blind (layers \"In1.Cu\" \"In2.Cu\")",
      "(layers \"F.Cu\" \"B.Cu\")"};
  auto b = span_board("(via " + specs[type] + " (at 10 10) (size .25) (drill .1) (net 2))");
  const auto r = span_rules();
  route::Obstacles obs(b, r);
  const geom::Point p{10'000'000, 10'200'000};
  const bool overlaps = layer >= tops[type] && layer <= bottoms[type];
  INFO("type=" << type << " layer=" << layer);
  CHECK((obs.disk_state(p, layer, 50'000, 1, 0, false) == 2) == overlaps);
  CHECK((obs.segment_state({9'800'000, p.y}, {10'200'000, p.y}, layer, 100'000, 1, false) == 2) == overlaps);
  const auto code = obs.fixed_code(p, layer, 50'000, 0, 1);
  CHECK((code == route::Obstacles::kFree) == !overlaps);
  // Through-via and drill spacing checks must remain conservative on every span.
  CHECK(obs.via_state(p, 350'000, 100'000, 1, 0, false) == 2);

  model::Track track;
  track.a = {9'800'000, p.y}; track.b = {10'200'000, p.y};
  track.layer = layer; track.width = 100'000; track.net = 1;
  b.tracks.push_back(track);
  drc::DrcOptions opt; opt.propagate_nets = false;
  const auto result = drc::run_drc(b, r, opt);
  const bool hole_error = std::any_of(result.violations.begin(), result.violations.end(),
      [](const auto& v) { return v.type == "hole_clearance"; });
  CHECK(hole_error == overlaps);
}

TEST_CASE("New routed microvia holes do not block opposite layers", "[route][hole_span]") {
  const int layer = GENERATE(0, 1, 2, 3);
  auto source = span_board("(via micro (at 10 10) (size .25) (drill .1) (layers \"F.Cu\" \"In1.Cu\") (net 2))");
  auto b = span_board("");
  const auto r = span_rules();
  route::Obstacles obs(b, r);
  b.vias.push_back(source.vias.front());
  obs.add_via(0, 7);
  const geom::Point p{10'000'000, 10'200'000};
  const auto shape = geom::Shape::point(p, 50'000);
  CHECK(obs.disk_state(p, layer, 50'000, 1, 0, false) == (layer < 2 ? 2 : 0));
  CHECK(obs.routed_state(shape, layer, 1, drc::ItemKind::Track, false, nullptr) == (layer < 2 ? 2 : 0));
  CHECK(obs.routed_state(shape, layer, 1, drc::ItemKind::Track, true, nullptr) == (layer < 2 ? 1 : 0));
}

TEST_CASE("NPTH drill obstacles remain through-board on all layers", "[route][hole_span]") {
  auto b = span_board(R"((footprint "hole" (layer "F.Cu") (at 10 10)
      (property "Reference" "H1")
      (pad "" np_thru_hole circle (at 0 0) (size .1 .1) (drill .1) (layers "*.Cu"))))");
  const auto r = span_rules();
  route::Obstacles obs(b, r);
  for (int layer = 0; layer < 4; ++layer) {
    CHECK(obs.disk_state({10'000'000, 10'200'000}, layer, 50'000, 1, 0, false) == 2);
    CHECK(obs.fixed_code({10'000'000, 10'200'000}, layer, 50'000, 0, 1) == route::Obstacles::kBlocked);
  }
}

TEST_CASE("Opposite microvia drill spans may pass without crossing", "[route][hole_span]") {
  const bool routed = GENERATE(false, true);
  const bool same_span = GENERATE(false, true);
  auto source = span_board("(via micro (at 10 10) (size .25) (drill .1) (layers \"F.Cu\" \"In1.Cu\") (net 2))");
  auto b = routed ? span_board("") : source;
  const auto r = span_rules();
  route::Obstacles obs(b, r);
  if (routed) {
    b.vias.push_back(source.vias.front());
    obs.add_via(0, 7);
  }
  const int top = same_span ? 0 : 2, bottom = same_span ? 1 : 3;
  const geom::Point p{10'000'000, 10'200'000};
  const auto shape = geom::Shape::point(p, 125'000);
  CHECK(obs.via_state_span(p, 250'000, 100'000, 1, 0, false, nullptr, top, bottom,
                          model::ViaType::Micro) == (same_span ? 2 : 0));
  if (routed) {
    const auto mask = model::layer_bit(top) | model::layer_bit(bottom);
    CHECK(obs.routed_via_state(shape, mask, 1, false, 50'000) == (same_span ? 2 : 0));
    CHECK(obs.routed_via_state(shape, mask, 1, true, 50'000) == (same_span ? 1 : 0));
  }
  CHECK(obs.via_state(p, 350'000, 100'000, 1, 0, false) == 2);
  auto other = source.vias.front();
  other.pos = p; other.net = 1; other.layer_top = top; other.layer_bottom = bottom;
  b.vias.push_back(other);
  drc::DrcOptions opt; opt.propagate_nets = false;
  const auto result = drc::run_drc(b, r, opt);
  const bool drill_error = std::any_of(result.violations.begin(), result.violations.end(),
      [](const auto& v) { return v.type == "hole_to_hole"; });
  CHECK(drill_error == same_span);
}

TEST_CASE("Microvia size checks use microvia minima and retain custom constraints", "[drc][hole_span]") {
  const bool micro = GENERATE(false, true);
  const bool small = GENERATE(false, true);
  const bool custom = GENERATE(false, true);
  const std::string spec = micro ? "micro (layers \"F.Cu\" \"In1.Cu\")" : "(layers \"F.Cu\" \"B.Cu\")";
  auto b = span_board("(via " + spec + " (at 10 10) (size .35) (drill .2) (net 2))");
  b.vias.front().size = micro ? 250'000 : 350'000;
  b.vias.front().drill = micro ? 100'000 : 200'000;
  if (small) { b.vias.front().size -= 10'000; b.vias.front().drill -= 10'000; }
  auto r = span_rules();
  r.minimums.via_diameter = 350'000;
  r.minimums.through_hole_diameter = 200'000;
  r.minimums.microvia_diameter = 250'000;
  r.minimums.microvia_drill = 100'000;
  if (custom) {
    model::CustomRule rule;
    rule.name = "stricter via sizes";
    rule.condition = "A.Type == 'Via'";
    model::Constraint size, drill;
    size.type = "via_diameter"; size.min = 400'000;
    drill.type = "hole_size"; drill.min = 300'000;
    rule.constraints = {size, drill};
    r.custom.push_back(rule);
  }
  drc::DrcOptions opt; opt.propagate_nets = false;
  const auto result = drc::run_drc(b, r, opt);
  for (const auto* type : {"via_diameter", "drill_out_of_range"}) {
    INFO("micro=" << micro << " small=" << small << " custom=" << custom << " " << type);
    const bool found = std::any_of(result.violations.begin(), result.violations.end(),
        [&](const auto& v) { return v.type == type; });
    CHECK(found == (small || custom));
  }
}
