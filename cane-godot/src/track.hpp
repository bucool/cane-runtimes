#pragma once

#include <cane/state.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>

namespace cane_godot {
using namespace godot;

class CaneTrackEntry : public RefCounted {
  GDCLASS(CaneTrackEntry, RefCounted)
protected:
  static void _bind_methods();
public:
  std::shared_ptr<cane::TrackEntry> entry;
  StringName get_animation() const;
  double get_sample_time() const { return entry ? entry->sample_time() : 0; }
  void seek(double time, bool emit_events = false) { if (entry) entry->seek(time, emit_events); }
  void reset_rotation_directions() { if (entry) entry->reset_rotation_directions(); }
  void set_mix_curve(const PackedFloat64Array& keys);
#define CANE_TRACK_PROPERTY(type, name, initial) \
  type get_##name() const { return entry ? entry->name : initial; } \
  void set_##name(type value) { if (entry) entry->name = value; }
  CANE_TRACK_PROPERTY(double, time, 0)
  CANE_TRACK_PROPERTY(double, speed, 1)
  CANE_TRACK_PROPERTY(double, alpha, 1)
  CANE_TRACK_PROPERTY(double, start, 0)
  CANE_TRACK_PROPERTY(double, end, 0)
  CANE_TRACK_PROPERTY(double, mix_time, 0)
  CANE_TRACK_PROPERTY(double, mix_duration, 0)
  CANE_TRACK_PROPERTY(double, delay, 0)
  CANE_TRACK_PROPERTY(double, track_end, 0)
  CANE_TRACK_PROPERTY(double, event_threshold, 0)
  CANE_TRACK_PROPERTY(double, attachment_threshold, 0)
  CANE_TRACK_PROPERTY(double, alpha_attachment_threshold, 0)
  CANE_TRACK_PROPERTY(double, draw_order_threshold, 0)
  CANE_TRACK_PROPERTY(bool, loop, false)
  CANE_TRACK_PROPERTY(bool, reverse, false)
  CANE_TRACK_PROPERTY(bool, additive, false)
  CANE_TRACK_PROPERTY(bool, shortest_rotation, false)
#undef CANE_TRACK_PROPERTY
};

}
