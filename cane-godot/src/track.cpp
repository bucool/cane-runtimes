#include "track.hpp"
#include <godot_cpp/core/class_db.hpp>

namespace cane_godot {

void CaneTrackEntry::_bind_methods() {
  ClassDB::bind_method(D_METHOD("get_animation"), &CaneTrackEntry::get_animation);
  ClassDB::bind_method(D_METHOD("get_sample_time"), &CaneTrackEntry::get_sample_time);
  ClassDB::bind_method(D_METHOD("seek", "time", "emit_events"), &CaneTrackEntry::seek, DEFVAL(false));
  ClassDB::bind_method(D_METHOD("reset_rotation_directions"), &CaneTrackEntry::reset_rotation_directions);
  ClassDB::bind_method(D_METHOD("set_mix_curve", "keys"), &CaneTrackEntry::set_mix_curve);
#define CANE_BIND_TRACK(type, name) \
  ClassDB::bind_method(D_METHOD("get_" #name), &CaneTrackEntry::get_##name); \
  ClassDB::bind_method(D_METHOD("set_" #name, "value"), &CaneTrackEntry::set_##name); \
  ADD_PROPERTY(PropertyInfo(Variant::type, #name), "set_" #name, "get_" #name);
  CANE_BIND_TRACK(FLOAT, time) CANE_BIND_TRACK(FLOAT, speed) CANE_BIND_TRACK(FLOAT, alpha)
  CANE_BIND_TRACK(FLOAT, start) CANE_BIND_TRACK(FLOAT, end) CANE_BIND_TRACK(FLOAT, mix_time)
  CANE_BIND_TRACK(FLOAT, mix_duration) CANE_BIND_TRACK(FLOAT, delay) CANE_BIND_TRACK(FLOAT, track_end)
  CANE_BIND_TRACK(FLOAT, event_threshold) CANE_BIND_TRACK(FLOAT, attachment_threshold)
  CANE_BIND_TRACK(FLOAT, alpha_attachment_threshold) CANE_BIND_TRACK(FLOAT, draw_order_threshold)
  CANE_BIND_TRACK(BOOL, loop) CANE_BIND_TRACK(BOOL, reverse) CANE_BIND_TRACK(BOOL, additive) CANE_BIND_TRACK(BOOL, shortest_rotation)
#undef CANE_BIND_TRACK
}

StringName CaneTrackEntry::get_animation() const {
  return entry && entry->animation ? StringName(entry->animation->name.c_str()) : StringName();
}
void CaneTrackEntry::set_mix_curve(const PackedFloat64Array& keys) {
  if (!entry) return;
  if (keys.is_empty()) { entry->mix_curve.reset(); return; }
  ERR_FAIL_COND_MSG(keys.size() % 7 != 0, "Mix keys are [time, value, curve kind, c1x, c1y, c2x, c2y].");
  std::vector<cane::Key> data;
  for (int64_t i = 0; i < keys.size(); i += 7) {
    ERR_FAIL_COND(keys[i + 2] < 0 || keys[i + 2] > 3);
    data.push_back({keys[i], keys[i + 1], static_cast<cane::CurveKind>(int(keys[i + 2])), {keys[i + 3], keys[i + 4], keys[i + 5], keys[i + 6]}});
  }
  entry->mix_curve = std::make_shared<const cane::Timeline>(0, data);
}

}
