#pragma once

#include "asset.hpp"
#include "track.hpp"
#include <cane/skeleton.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/transform2d.hpp>

namespace cane_godot {

class CanePlayer : public RefCounted {
  GDCLASS(CanePlayer, RefCounted)
  Ref<CaneAsset> asset_;
  std::shared_ptr<const cane::RuntimeAsset> data_;
  std::unique_ptr<cane::Skeleton> skeleton_;
  std::unique_ptr<cane::AnimationState> state_;
  std::unordered_map<cane::TrackEntry*, Ref<CaneTrackEntry>> handles_;
  std::vector<cane::RuntimeEvent> events_;
  bool advancing_ = false;
  std::uint64_t generation_ = 0;
  Ref<CaneTrackEntry> wrap(const std::shared_ptr<cane::TrackEntry>& entry);
protected:
  static void _bind_methods();
public:
  CanePlayer();
  ~CanePlayer();
  void set_asset(const Ref<CaneAsset>& asset);
  Ref<CaneAsset> get_asset() const { return asset_; }
  bool is_valid() const { return bool(skeleton_); }
  cane::Skeleton* skeleton() const { return skeleton_.get(); }
  const std::shared_ptr<const cane::RuntimeAsset>& data() const { return data_; }
  Ref<CaneTrackEntry> set_animation(int track, const StringName& animation, bool loop = true, double mix = 0);
  Ref<CaneTrackEntry> add_animation(int track, const StringName& animation, bool loop = false, double delay = -1, double mix = 0);
  Ref<CaneTrackEntry> get_current(int track);
  TypedArray<CaneTrackEntry> get_queued(int track);
  bool remove_queued(int track, int index);
  void clear_track(int track);
  void set_speed(double speed);
  double get_speed() const;
  void advance(double delta, int physics_mode = -1);
  void setup_pose();
  int find_bone(const StringName& name) const;
  int find_slot(const StringName& name) const;
  int find_attachment(const StringName& name) const;
  int find_constraint(const StringName& id) const;
  PackedFloat64Array get_bone_pose(int bone) const;
  void set_bone_pose(int bone, const PackedFloat64Array& pose);
  Transform2D get_bone_transform(int bone) const;
  PackedFloat64Array get_constraint_pose(int constraint) const;
  void set_constraint_pose(int constraint, const PackedFloat64Array& pose);
  PackedFloat64Array get_pose() const;
  void set_pose(const PackedFloat64Array& pose);
  void set_skins(const Array& skins);
  int find_attachment_key(int slot, const StringName& name) const;
  int add_attachment(const Dictionary& definition);
  void set_attachment(int slot, int attachment);
  void set_slot_color(int slot, const Color& color);
  Color get_slot_color(int slot) const;
  void set_slot_dark(int slot, const Color& color);
  void set_deform(int slot, const PackedFloat64Array& deform);
  void set_sequence(int slot, int index);
  void set_draw_order(const PackedInt32Array& order);
  PackedInt32Array get_draw_order() const;
  void set_tint(const Color& tint);
  Color get_tint() const;
  void set_wind(const Vector2& wind);
  Vector2 get_wind() const;
  void set_gravity(const Vector2& gravity);
  Vector2 get_gravity() const;
  void physics_reset(int constraint = -1);
  void physics_translate(const Vector2& offset);
  void physics_rotate(const Vector2& origin, double radians);
  Rect2 get_bounds(int slot = -1) const;
  bool contains_point(int slot, const Vector2& point) const;
  Dictionary intersect_segment(int slot, const Vector2& start, const Vector2& end) const;
  PackedVector2Array get_attachment_vertices(int slot, int attachment) const;
  Dictionary get_point(int slot) const;
  Dictionary get_slider_sample(int constraint) const;
  Dictionary sample_path(int constraint, double position) const;
  PackedFloat64Array get_matched_transform_offsets(int constraint);
  Array get_draws() const;
};

}
