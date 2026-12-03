#include <cane/animation.hpp>
#include <cane/geometry.hpp>
#include <algorithm>

namespace cane {

DeformTimeline::DeformTimeline(int slot, std::shared_ptr<const Geometry> geometry, Timeline timing,
                               std::vector<std::uint32_t> frames, std::vector<std::vector<double>> vertices,
                               std::optional<DeformOffset> offset)
    : slot(slot), geometry(std::move(geometry)), timing(std::move(timing)), frames(std::move(frames)),
      vertices(std::move(vertices)), offset(std::move(offset)) {}

DeformTimeline::DeformTimeline(int slot, std::shared_ptr<const Geometry> geometry, const std::vector<DeformKey>& input)
    : slot(slot), geometry(std::move(geometry)), timing(0, {}) {
  std::vector<const DeformKey*> keys;
  bool value_curve = false;
  for (std::size_t i = 0; i < input.size(); ++i) if (i + 1 == input.size() || input[i].time != input[i + 1].time) {
    keys.push_back(&input[i]); value_curve |= input[i].curve == CurveKind::value;
  }
  std::vector<Key> timing_keys, offset_keys;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const auto& key = *keys[i];
    Key current{key.time, 0, key.curve, key.controls};
    if (key.curve == CurveKind::value) { current.curve = CurveKind::normalized; current.controls[1] = 0; current.controls[3] = 1; }
    timing_keys.push_back(current);
    if (i + 1 < keys.size()) timing_keys.push_back({keys[i + 1]->time, 1});
    vertices.push_back(key.vertices);
    if (value_curve) offset_keys.push_back({key.time, 0, key.curve == CurveKind::value ? key.curve : CurveKind::linear, key.controls});
  }
  timing = Timeline(0, timing_keys);
  for (int i = 0, k = 0; i < timing.size(); ++i) {
    while (static_cast<std::size_t>(k + 1) < keys.size() && timing.time(i) >= keys[k + 1]->time) ++k;
    frames.push_back(static_cast<std::uint32_t>(k));
  }
  if (value_curve) offset = DeformOffset{Timeline(0, offset_keys), std::vector<double>(keys.front()->vertices.size(), 1)};
}

void DeformTimeline::apply(std::vector<double>& out, double time, int key, double alpha, bool additive) const {
  const auto frame = frames[key]; const auto& a = vertices[frame]; const auto& b = vertices[std::min<std::size_t>(frame + 1, vertices.size() - 1)];
  const double mix = timing.value(time, key);
  if (alpha == 1 && !additive && mix == 0) std::copy(a.begin(), a.end(), out.begin());
  else for (std::size_t i = 0; i < out.size(); ++i) {
    const double value = a[i] + (b[i] - a[i]) * mix;
    out[i] = additive ? out[i] + value * alpha : out[i] + (value - out[i]) * alpha;
  }
  if (offset) {
    const auto& t = offset->timing; const int at = t.locate(time, key);
    const double value = at < 0 ? 0 : t.value(time, at) * alpha;
    if (value != 0) for (std::size_t i = 0; i < out.size(); ++i) out[i] += offset->direction[i] * value;
  }
}

}
