#include "player.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <algorithm>

namespace cane_godot {

static PackedFloat64Array numbers(const double* values, std::size_t count) {
  PackedFloat64Array out;
  out.resize(static_cast<int64_t>(count));
  if (count) std::copy_n(values, count, out.ptrw());
  return out;
}
static Color color(const double* values) { return Color(float(values[0]), float(values[1]), float(values[2]), float(values[3])); }

CanePlayer::CanePlayer() : state_(std::make_unique<cane::AnimationState>()) {}
CanePlayer::~CanePlayer() = default;

void CanePlayer::_bind_methods() {
#define METHOD(name, ...) ClassDB::bind_method(D_METHOD(#name, __VA_ARGS__), &CanePlayer::name)
#define METHOD0(name) ClassDB::bind_method(D_METHOD(#name), &CanePlayer::name)
  METHOD(set_asset, "asset"); METHOD0(get_asset); METHOD0(is_valid);
  ClassDB::bind_method(D_METHOD("set_animation", "track", "animation", "loop", "mix"), &CanePlayer::set_animation, DEFVAL(true), DEFVAL(0.0));
  ClassDB::bind_method(D_METHOD("add_animation", "track", "animation", "loop", "delay", "mix"), &CanePlayer::add_animation, DEFVAL(false), DEFVAL(-1.0), DEFVAL(0.0));
  METHOD(get_current, "track"); METHOD(get_queued, "track"); METHOD(remove_queued, "track", "index"); METHOD(clear_track, "track");
  METHOD(set_speed, "speed"); METHOD0(get_speed);
  ClassDB::bind_method(D_METHOD("advance", "delta", "physics_mode"), &CanePlayer::advance, DEFVAL(-1));
  METHOD0(setup_pose); METHOD(find_bone, "name"); METHOD(find_slot, "name"); METHOD(find_attachment, "name"); METHOD(find_constraint, "id");
  METHOD(get_bone_pose, "bone"); METHOD(set_bone_pose, "bone", "pose"); METHOD(get_bone_transform, "bone");
  METHOD(get_constraint_pose, "constraint"); METHOD(set_constraint_pose, "constraint", "pose"); METHOD0(get_pose); METHOD(set_pose, "pose");
  METHOD(set_skins, "skins"); METHOD(set_attachment, "slot", "attachment"); METHOD(set_slot_color, "slot", "color"); METHOD(get_slot_color, "slot");
  METHOD(add_attachment, "definition"); METHOD(find_attachment_key, "slot", "name");
  METHOD(set_slot_dark, "slot", "color"); METHOD(set_deform, "slot", "deform"); METHOD(set_sequence, "slot", "index");
  METHOD(set_draw_order, "order"); METHOD0(get_draw_order); METHOD(set_tint, "tint"); METHOD0(get_tint);
  METHOD(set_wind, "wind"); METHOD0(get_wind); METHOD(set_gravity, "gravity"); METHOD0(get_gravity);
  ClassDB::bind_method(D_METHOD("physics_reset", "constraint"), &CanePlayer::physics_reset, DEFVAL(-1));
  METHOD(physics_translate, "offset"); METHOD(physics_rotate, "origin", "radians");
  ClassDB::bind_method(D_METHOD("get_bounds", "slot"), &CanePlayer::get_bounds, DEFVAL(-1));
  METHOD(contains_point, "slot", "point"); METHOD(intersect_segment, "slot", "start", "end");
  METHOD(get_attachment_vertices, "slot", "attachment"); METHOD(get_point, "slot"); METHOD(get_slider_sample, "constraint");
  METHOD(sample_path, "constraint", "position"); METHOD(get_matched_transform_offsets, "constraint"); METHOD0(get_draws);
#undef METHOD
#undef METHOD0
  ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "asset", PROPERTY_HINT_RESOURCE_TYPE, "CaneAsset"), "set_asset", "get_asset");
  ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed"), "set_speed", "get_speed");
  ADD_PROPERTY(PropertyInfo(Variant::COLOR, "tint"), "set_tint", "get_tint");
  ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "wind"), "set_wind", "get_wind");
  ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gravity"), "set_gravity", "get_gravity");
  ADD_SIGNAL(MethodInfo("before_world"));
  ADD_SIGNAL(MethodInfo("frame_updated"));
  ADD_SIGNAL(MethodInfo("asset_changed"));
  ADD_SIGNAL(MethodInfo("animation_event", PropertyInfo(Variant::STRING_NAME, "type"), PropertyInfo(Variant::INT, "track"),
    PropertyInfo(Variant::OBJECT, "entry", PROPERTY_HINT_RESOURCE_TYPE, "CaneTrackEntry"), PropertyInfo(Variant::DICTIONARY, "payload")));
}

void CanePlayer::set_asset(const Ref<CaneAsset>& asset) {
  ++generation_;
  asset_ = asset;
  data_ = asset.is_valid() ? asset->data() : nullptr;
  skeleton_ = data_ ? std::make_unique<cane::Skeleton>(data_->data) : nullptr;
  state_ = std::make_unique<cane::AnimationState>();
  handles_.clear();
  if (skeleton_) { skeleton_->update_world(); skeleton_->update_geometry(); }
  emit_signal("asset_changed");
  emit_signal("frame_updated");
}

Ref<CaneTrackEntry> CanePlayer::wrap(const std::shared_ptr<cane::TrackEntry>& entry) {
  if (!entry) return {};
  auto& ref = handles_[entry.get()];
  if (ref.is_null()) { ref.instantiate(); ref->entry = entry; }
  return ref;
}
Ref<CaneTrackEntry> CanePlayer::set_animation(int track, const StringName& name, bool loop, double mix) {
  ERR_FAIL_COND_V(track < 0 || !data_, {});
  std::shared_ptr<const cane::Animation> animation;
  if (name != StringName()) {
    const auto found = data_->data->animation_names.find(String(name).utf8().get_data());
    ERR_FAIL_COND_V_MSG(found == data_->data->animation_names.end(), {}, "Unknown Cane animation.");
    animation = data_->data->animations[found->second];
  }
  return wrap(state_->set(track, std::move(animation), loop, mix));
}
Ref<CaneTrackEntry> CanePlayer::add_animation(int track, const StringName& name, bool loop, double delay, double mix) {
  ERR_FAIL_COND_V(track < 0 || !data_, {});
  std::shared_ptr<const cane::Animation> animation;
  if (name != StringName()) {
    const auto found = data_->data->animation_names.find(String(name).utf8().get_data());
    ERR_FAIL_COND_V_MSG(found == data_->data->animation_names.end(), {}, "Unknown Cane animation.");
    animation = data_->data->animations[found->second];
  }
  return wrap(state_->add(track, std::move(animation), loop, delay, mix));
}
Ref<CaneTrackEntry> CanePlayer::get_current(int track) { return track >= 0 ? wrap(state_->current(track)) : Ref<CaneTrackEntry>(); }
TypedArray<CaneTrackEntry> CanePlayer::get_queued(int track) {
  TypedArray<CaneTrackEntry> result;
  if (track >= 0) for (const auto& item : state_->queued(track)) result.push_back(wrap(item.entry));
  return result;
}
bool CanePlayer::remove_queued(int track, int index) { return track >= 0 && index >= 0 && state_->remove_queued(track, index); }
void CanePlayer::clear_track(int track) { if (track >= 0) state_->clear(track); }
void CanePlayer::set_speed(double speed) { state_->speed = speed; }
double CanePlayer::get_speed() const { return state_->speed; }

void CanePlayer::advance(double delta, int physics_mode) {
  if (!skeleton_ || advancing_) return;
  ERR_FAIL_COND(physics_mode < -1 || physics_mode > 3);
  advancing_ = true;
  state_->update(delta);
  state_->apply(*skeleton_);
  const auto evaluated = generation_;
  emit_signal("before_world");
  if (evaluated != generation_) { advancing_ = false; return; }
  if (physics_mode < 0) skeleton_->update_world(delta);
  else skeleton_->update_world(delta, static_cast<cane::PhysicsMode>(physics_mode));
  skeleton_->update_geometry();
  events_.clear();
  events_.swap(state_->events);
  emit_signal("frame_updated");
  if (evaluated != generation_) { events_.clear(); advancing_ = false; return; }
  static const StringName types[] = {"start", "interrupt", "end", "dispose", "complete", "event"};
  for (const auto& event : events_) {
    const auto handle = wrap(event.entry);
    Dictionary payload;
    if (const auto* key = event.key) {
      payload["name"] = String::utf8(key->name.c_str()); payload["time"] = key->time;
      payload["integer"] = key->integer; payload["number"] = key->number;
      payload["text"] = String::utf8(key->text.c_str()); payload["audio"] = String::utf8(key->audio.c_str());
      payload["volume"] = key->volume; payload["balance"] = key->balance;
    }
    emit_signal("animation_event", types[static_cast<int>(event.type)], event.track, handle, payload);
    if (evaluated != generation_) { events_.clear(); advancing_ = false; return; }
    if (event.type == cane::EventType::dispose) handles_.erase(event.entry.get());
  }
  events_.clear();
  advancing_ = false;
}
void CanePlayer::setup_pose() { if (skeleton_) skeleton_->setup_pose(); }

int CanePlayer::find_bone(const StringName& name) const {
  if (!data_) return -1;
  const auto found = data_->data->bone_names.find(String(name).utf8().get_data());
  return found == data_->data->bone_names.end() ? -1 : found->second;
}
int CanePlayer::find_slot(const StringName& name) const {
  if (data_) for (std::size_t i = 0; i < data_->data->appearance.slots.size(); ++i)
    if (name == StringName(data_->data->appearance.slots[i].name.c_str())) return static_cast<int>(i);
  return -1;
}
int CanePlayer::find_attachment(const StringName& name) const {
  if (skeleton_) for (std::size_t i = 0; i < skeleton_->frame.attachments.size(); ++i)
    if (name == StringName(skeleton_->frame.attachments[i]->name.c_str())) return static_cast<int>(i);
  return -1;
}
int CanePlayer::find_constraint(const StringName& id) const {
  if (data_) for (std::size_t i = 0; i < data_->constraint_ids.size(); ++i)
    if (id == StringName(data_->constraint_ids[i].c_str())) return static_cast<int>(i);
  return -1;
}
PackedFloat64Array CanePlayer::get_bone_pose(int bone) const {
  ERR_FAIL_COND_V(!skeleton_ || bone < 0 || bone >= int(data_->data->parents.size()), {});
  return numbers(skeleton_->pose.data() + bone * 8, 8);
}
void CanePlayer::set_bone_pose(int bone, const PackedFloat64Array& pose) {
  ERR_FAIL_COND(!skeleton_ || bone < 0 || bone >= int(data_->data->parents.size()) || pose.size() != 8);
  std::copy_n(pose.ptr(), 8, skeleton_->pose.data() + bone * 8);
}
Transform2D CanePlayer::get_bone_transform(int bone) const {
  ERR_FAIL_COND_V(!skeleton_ || bone < 0 || bone >= int(data_->data->parents.size()), {});
  const auto* m = skeleton_->world.data() + bone * 6;
  return Transform2D(Vector2(real_t(m[0]), real_t(-m[1])), Vector2(real_t(-m[2]), real_t(m[3])), Vector2(real_t(m[4]), real_t(-m[5])));
}
PackedFloat64Array CanePlayer::get_constraint_pose(int constraint) const {
  ERR_FAIL_COND_V(!skeleton_ || constraint < 0 || constraint >= int(data_->data->constraints.size()), {});
  const auto& offsets = data_->data->constraint_offsets;
  const int end = constraint + 1 < int(offsets.size()) ? offsets[constraint + 1] : data_->data->slot_offset;
  return numbers(skeleton_->pose.data() + offsets[constraint], end - offsets[constraint]);
}
void CanePlayer::set_constraint_pose(int constraint, const PackedFloat64Array& pose) {
  ERR_FAIL_COND(!skeleton_ || constraint < 0 || constraint >= int(data_->data->constraints.size()));
  const auto& offsets = data_->data->constraint_offsets;
  const int end = constraint + 1 < int(offsets.size()) ? offsets[constraint + 1] : data_->data->slot_offset;
  ERR_FAIL_COND(pose.size() != end - offsets[constraint]);
  std::copy_n(pose.ptr(), pose.size(), skeleton_->pose.data() + offsets[constraint]);
}
PackedFloat64Array CanePlayer::get_pose() const { return skeleton_ ? numbers(skeleton_->pose.data(), skeleton_->pose.size()) : PackedFloat64Array(); }
void CanePlayer::set_pose(const PackedFloat64Array& pose) {
  ERR_FAIL_COND(!skeleton_ || pose.size() != int64_t(skeleton_->pose.size()));
  std::copy_n(pose.ptr(), pose.size(), skeleton_->pose.data());
}
void CanePlayer::set_attachment(int slot, int attachment) {
  ERR_FAIL_COND(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()) || attachment < -2 || attachment >= int(skeleton_->frame.attachments.size()));
  skeleton_->frame.set_attachment(slot, attachment);
}
void CanePlayer::set_slot_color(int slot, const Color& value) {
  ERR_FAIL_COND(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()));
  auto* p = skeleton_->pose.data() + data_->data->slot_offset + slot * 8 + 1;
  p[0] = value.r; p[1] = value.g; p[2] = value.b; p[3] = value.a;
}
Color CanePlayer::get_slot_color(int slot) const {
  ERR_FAIL_COND_V(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()), {});
  return color(skeleton_->pose.data() + data_->data->slot_offset + slot * 8 + 1);
}
void CanePlayer::set_slot_dark(int slot, const Color& value) {
  ERR_FAIL_COND(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()));
  auto* p = skeleton_->pose.data() + data_->data->slot_offset + slot * 8 + 5;
  p[0] = value.r; p[1] = value.g; p[2] = value.b;
}
void CanePlayer::set_deform(int slot, const PackedFloat64Array& deform) {
  ERR_FAIL_COND(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()));
  auto* target = skeleton_->frame.deform(slot);
  if (target) { ERR_FAIL_COND(target->size() != std::size_t(deform.size())); std::copy_n(deform.ptr(), deform.size(), target->data()); }
}
void CanePlayer::set_sequence(int slot, int index) {
  ERR_FAIL_COND(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()));
  skeleton_->frame.pose_slot(slot).sequence_index = index;
}
void CanePlayer::set_draw_order(const PackedInt32Array& order) {
  ERR_FAIL_COND(!skeleton_ || order.size() != int64_t(skeleton_->frame.order.size()));
  std::vector<std::uint8_t> seen(order.size());
  for (int64_t i = 0; i < order.size(); ++i) { ERR_FAIL_COND(order[i] < 0 || order[i] >= order.size() || seen[order[i]]); seen[order[i]] = 1; }
  std::copy_n(order.ptr(), order.size(), skeleton_->frame.order.data());
}
PackedInt32Array CanePlayer::get_draw_order() const {
  PackedInt32Array out;
  if (skeleton_) for (int slot : skeleton_->frame.applied_order()) out.push_back(slot);
  return out;
}
void CanePlayer::set_tint(const Color& value) { if (skeleton_) skeleton_->tint = {value.r, value.g, value.b, value.a}; }
Color CanePlayer::get_tint() const { return skeleton_ ? color(skeleton_->tint.data()) : Color(1, 1, 1, 1); }
void CanePlayer::set_wind(const Vector2& value) { if (skeleton_) skeleton_->wind = {value.x, -value.y}; }
Vector2 CanePlayer::get_wind() const { return skeleton_ ? Vector2(real_t(skeleton_->wind[0]), real_t(-skeleton_->wind[1])) : Vector2(); }
void CanePlayer::set_gravity(const Vector2& value) { if (skeleton_) skeleton_->gravity = {value.x, -value.y}; }
Vector2 CanePlayer::get_gravity() const { return skeleton_ ? Vector2(real_t(skeleton_->gravity[0]), real_t(-skeleton_->gravity[1])) : Vector2(); }
void CanePlayer::physics_reset(int constraint) {
  if (!skeleton_) return;
  ERR_FAIL_COND(constraint >= int(data_->data->constraints.size()));
  if (constraint >= 0) { if (auto* state = skeleton_->physics(constraint)) state->reset(); }
  else for (std::size_t i = 0; i < data_->data->constraints.size(); ++i) if (auto* state = skeleton_->physics(int(i))) state->reset();
}
void CanePlayer::physics_translate(const Vector2& offset) {
  if (skeleton_) for (std::size_t i = 0; i < data_->data->constraints.size(); ++i)
    if (auto* state = skeleton_->physics(int(i))) state->translate(offset.x, -offset.y);
}
void CanePlayer::physics_rotate(const Vector2& origin, double radians) {
  if (skeleton_) for (std::size_t i = 0; i < data_->data->constraints.size(); ++i)
    if (auto* state = skeleton_->physics(int(i))) state->rotate(origin.x, -origin.y, -radians * cane::rad);
}
Rect2 CanePlayer::get_bounds(int slot) const {
  std::optional<cane::Bounds> result;
  if (skeleton_) {
    if (slot >= 0) { if (slot < int(skeleton_->frame.slots.size())) result = skeleton_->frame.bounds(slot); }
    else for (const auto* draw : skeleton_->frame.draws) if (auto b = cane::bounds(draw->vertices, draw->vertex_count)) {
      if (!result) result = b;
      else { (*result)[0] = std::min((*result)[0], (*b)[0]); (*result)[1] = std::min((*result)[1], (*b)[1]);
             (*result)[2] = std::max((*result)[2], (*b)[2]); (*result)[3] = std::max((*result)[3], (*b)[3]); }
    }
  }
  return result ? Rect2(real_t((*result)[0]), real_t(-(*result)[3]), real_t((*result)[2] - (*result)[0]), real_t((*result)[3] - (*result)[1])) : Rect2();
}
bool CanePlayer::contains_point(int slot, const Vector2& point) const {
  return skeleton_ && slot >= 0 && slot < int(skeleton_->frame.slots.size()) && skeleton_->frame.contains_point(slot, point.x, -point.y);
}
Dictionary CanePlayer::intersect_segment(int slot, const Vector2& start, const Vector2& end) const {
  Dictionary out;
  if (skeleton_ && slot >= 0 && slot < int(skeleton_->frame.slots.size())) {
    if (auto hit = skeleton_->frame.intersect_segment(slot, start.x, -start.y, end.x, -end.y)) {
      out["time"] = hit->time; out["position"] = Vector2(real_t(hit->x), real_t(-hit->y));
      out["normal"] = Vector2(real_t(hit->normal_x), real_t(-hit->normal_y));
    }
  }
  return out;
}
PackedVector2Array CanePlayer::get_attachment_vertices(int slot, int attachment) const {
  PackedVector2Array out;
  ERR_FAIL_COND_V(!skeleton_ || slot < 0 || slot >= int(skeleton_->frame.slots.size()) || attachment < 0 || attachment >= int(skeleton_->frame.attachments.size()), out);
  const auto& evaluated = skeleton_->frame.slots[slot];
  std::vector<float> alternate;
  if (evaluated.attachment != attachment) skeleton_->attachment_vertices(slot, attachment, nullptr, alternate);
  const auto& vertices = evaluated.attachment == attachment ? evaluated.vertices : alternate;
  for (std::size_t i = 0; i < vertices.size(); i += 2) out.push_back(Vector2(vertices[i], -vertices[i + 1]));
  return out;
}
Dictionary CanePlayer::get_point(int slot) const {
  Dictionary out;
  if (skeleton_ && slot >= 0 && slot < int(skeleton_->frame.slots.size())) if (auto point = skeleton_->point(slot)) {
    out["position"] = Vector2(real_t((*point)[0]), real_t(-(*point)[1])); out["rotation"] = -(*point)[2] * cane::deg;
  }
  return out;
}
Dictionary CanePlayer::get_slider_sample(int constraint) const {
  Dictionary out;
  ERR_FAIL_COND_V(!skeleton_ || constraint < 0 || constraint >= int(data_->data->constraints.size()), out);
  if (skeleton_) if (auto sample = skeleton_->slider_sample(constraint)) {
    if (sample->source) out["source"] = *sample->source;
    out["time"] = sample->time;
  }
  return out;
}
Dictionary CanePlayer::sample_path(int constraint, double position) const {
  Dictionary out;
  ERR_FAIL_COND_V(!skeleton_ || constraint < 0 || constraint >= int(data_->data->constraints.size()), out);
  std::array<double, 3> sample;
  if (skeleton_ && skeleton_->path_sample_at(constraint, position, sample)) {
    out["position"] = Vector2(real_t(sample[0]), real_t(-sample[1])); out["rotation"] = -sample[2];
  }
  return out;
}
PackedFloat64Array CanePlayer::get_matched_transform_offsets(int constraint) {
  ERR_FAIL_COND_V(!skeleton_ || constraint < 0 || constraint >= int(data_->data->constraints.size()), {});
  if (skeleton_) if (auto offsets = skeleton_->matched_transform_offsets(constraint)) return numbers(offsets->data(), offsets->size());
  return {};
}
Array CanePlayer::get_draws() const {
  Array out;
  if (skeleton_) for (const auto* draw : skeleton_->frame.draws) {
    Dictionary item; PackedVector2Array vertices, uvs; PackedInt32Array indices;
    vertices.resize(draw->vertex_count); uvs.resize(draw->vertex_count); indices.resize(draw->index_count);
    for (std::size_t i = 0; i < draw->vertex_count; ++i) {
      vertices.set(i, Vector2(draw->vertices[i * 2], -draw->vertices[i * 2 + 1]));
      uvs.set(i, Vector2(draw->uvs[i * 2], draw->uvs[i * 2 + 1]));
    }
    for (std::size_t i = 0; i < draw->index_count; ++i) indices.set(i, int(draw->indices[i]));
    item["slot"] = draw->slot; item["attachment"] = draw->attachment; item["texture"] = draw->texture;
    item["blend"] = int(draw->blend); item["vertices"] = vertices; item["uvs"] = uvs; item["indices"] = indices;
    item["light"] = Color(draw->light[0], draw->light[1], draw->light[2], draw->light[3]);
    item["dark"] = Color(draw->dark[0], draw->dark[1], draw->dark[2], draw->dark[3]); out.push_back(item);
  }
  return out;
}

}
