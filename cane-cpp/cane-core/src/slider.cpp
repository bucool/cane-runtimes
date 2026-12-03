#include "solvers.hpp"
#include <algorithm>
#include <cmath>

namespace cane {

void solve_slider(Skeleton& s, const Slider& c, int offset, SliderState& state) {
  state.sampled = false;
  auto* pose = s.working(); const double mix = pose[offset + 1];
  if (mix == 0) return;
  double time = pose[offset]; std::optional<double> source;
  if (c.source) {
    const auto& from = *c.source;
    if (!from.local && (s.scale_x == 0 || s.scale_y == 0)) return;
    double value = read_property(s, from.bone, from.property, from.local);
    if (!from.local && from.property == TransformProperty::rotation && value < 0) value += 360;
    source = value; time = (value - from.from_offset) * from.scale + from.offset;
    if (!c.loop) time = std::max(0.0, time);
  }
  pose[offset] = time; const auto& animation = *c.animation;
  if (c.loop && animation.duration > 0) time = std::fmod(std::fmod(time, animation.duration) + animation.duration, animation.duration);
  state.source_value = source; state.time = time; state.sampled = true;
  animation.apply(pose, s.data->setup.data(), time, mix, c.additive, false, state.cursors.data());
  auto& frame = s.frame; std::size_t cursor = animation.timelines.size();
  for (const auto& t : animation.draw_orders) {
    const int key = t.timing.locate(time, state.cursors[cursor]); state.cursors[cursor++] = key;
    if (key >= 0) t.apply(frame.applied_order(), key);
  }
  for (const auto& t : animation.sequences) {
    frame.resolve(t.slot, static_cast<int>(pose[s.data->slot_offset + t.slot * 8]));
    auto& slot = frame.slots[t.slot]; const int key = t.timing.locate(time, state.cursors[cursor]); state.cursors[cursor++] = key;
    if (key >= 0 && slot.sequence == t.sequence) slot.sequence_index = t.value(time, key);
  }
  for (const auto& t : animation.deforms) {
    frame.resolve(t.slot, static_cast<int>(pose[s.data->slot_offset + t.slot * 8]));
    const int key = t.timing.locate(time, state.cursors[cursor]); state.cursors[cursor++] = key;
    if (key >= 0 && frame.slots[t.slot].geometry == t.geometry) t.apply(*frame.deform(t.slot, true), time, key, mix, c.additive);
  }
}

}
