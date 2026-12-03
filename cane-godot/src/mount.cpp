#include "mount.hpp"
#include "nodes.hpp"
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <algorithm>

namespace cane_godot {
void CaneMount::_bind_methods() {
#define PROPERTY(name, type) \
  ClassDB::bind_method(D_METHOD("set_" #name, #name), &CaneMount::set_##name); \
  ClassDB::bind_method(D_METHOD("get_" #name), &CaneMount::get_##name); \
  ADD_PROPERTY(PropertyInfo(type, #name), "set_" #name, "get_" #name)
  PROPERTY(target, Variant::STRING_NAME);
  PROPERTY(slot, Variant::BOOL);
  PROPERTY(before, Variant::BOOL);
  PROPERTY(follow_attachment, Variant::BOOL);
  PROPERTY(inherit_color, Variant::BOOL);
  PROPERTY(clipping, Variant::BOOL);
#undef PROPERTY
}
void CaneMount::changed() {
  if (view_) view_->renderer.update(*view_->player.ptr());
}
void CaneMount::_notification(int what) {
  if (what == NOTIFICATION_ENTER_TREE) {
    if (auto* node = Object::cast_to<CaneSprite>(get_parent())) view_ = &node->view();
    else if (auto* control = Object::cast_to<CaneControl>(get_parent())) view_ = &control->view();
    if (view_) { view_->renderer.mounts.push_back(this); changed(); }
  } else if (what == NOTIFICATION_EXIT_TREE && view_) {
    auto& mounts = view_->renderer.mounts;
    mounts.erase(std::remove(mounts.begin(), mounts.end(), this), mounts.end());
    clear_mask(); changed(); view_ = nullptr;
  } else if (what == NOTIFICATION_VISIBILITY_CHANGED && view_) changed();
}
void CaneMount::update(CanePlayer& player, const Transform2D& placement) {
  auto* rs = RenderingServer::get_singleton();
  if (data_ != player.data()) {
    data_ = player.data();
    index_ = slot_ ? player.find_slot(target_) : player.find_bone(target_);
  }
  if (!player.is_valid() || index_ < 0) { clear_mask(); rs->canvas_item_set_visible(get_canvas_item(), false); return; }
  const auto& skeleton = *player.skeleton();
  const int bone = slot_ ? skeleton.frame.data.slots[index_].bone : index_;
  const bool active = slot_ ? skeleton.frame.active[index_] && (!follow_attachment_ || skeleton.frame.slots[index_].attachment >= 0) : skeleton.active_bones[bone];
  set_transform(placement * player.get_bone_transform(bone));
  const auto tint = slot_ ? skeleton.slot_color(index_) : skeleton.tint;
  const auto color = inherit_color_ ? Color(float(tint[0]), float(tint[1]), float(tint[2]), float(tint[3])) : Color(1, 1, 1, 1);
  rs->canvas_item_set_modulate(get_canvas_item(), get_modulate() * color);
  rs->canvas_item_set_visible(get_canvas_item(), is_visible() && active);
  update_mask(player, placement, is_visible() && active);
}

void CaneMount::clear_mask() {
  if (!mask_.is_valid()) return;
  auto* rs = RenderingServer::get_singleton();
  rs->disconnect("frame_pre_draw", callable_mp(this, &CaneMount::refresh_mask));
  rs->canvas_item_set_parent(get_canvas_item(), Object::cast_to<CanvasItem>(get_parent())->get_canvas_item());
  rs->free_rid(mask_); mask_ = RID();
  mask_points_.clear(); mask_indices_.clear();
}
void CaneMount::refresh_mask() {
  const auto* parent = Object::cast_to<CanvasItem>(get_parent());
  if (parent->get_global_transform_with_canvas() * view_->renderer.placement != mask_canvas_ || get_viewport_rect() != mask_rect_)
    update_mask(*view_->player.ptr(), view_->renderer.placement, is_visible());
}
void CaneMount::update_mask(CanePlayer& player, const Transform2D& placement, bool visible) {
  if (!visible || !slot_ || !clipping_ || !player.skeleton()->frame.clipping(index_, before_, boundary_)) { clear_mask(); return; }
  auto* parent = Object::cast_to<CanvasItem>(get_parent());
  const auto to_canvas = parent->get_global_transform_with_canvas() * placement;
  auto* rs = RenderingServer::get_singleton();
  const bool created = !mask_.is_valid();
  if (created) {
    mask_ = rs->canvas_item_create();
    rs->canvas_item_set_parent(mask_, parent->get_canvas_item());
    rs->canvas_item_set_parent(get_canvas_item(), mask_);
    // A transparent canvas group preserves child alpha and arbitrary child materials.
    rs->canvas_item_set_canvas_group_mode(mask_, RenderingServer::CANVAS_GROUP_MODE_TRANSPARENT, 1, false);
    rs->connect("frame_pre_draw", callable_mp(this, &CaneMount::refresh_mask));
  }
  mask_canvas_ = to_canvas;
  mask_rect_ = get_viewport_rect();
  if (to_canvas.determinant() == 0) { rs->canvas_item_set_visible(mask_, false); return; }
  const auto inverse = to_canvas.affine_inverse();
  const auto rect = get_viewport_rect();
  const Vector2 corners[] = {rect.position, rect.position + Vector2(rect.size.x, 0), rect.get_end(), rect.position + Vector2(0, rect.size.y)};
  float quad[8], uv[8]{};
  const std::uint32_t triangles[] = {0, 1, 2, 0, 2, 3};
  for (int i = 0; i < 4; ++i) {
    const auto p = inverse.xform(corners[i]); quad[i * 2] = p.x; quad[i * 2 + 1] = -p.y;
  }
  boundary_.clipper.clip(quad, uv, triangles, 6, mask_mesh_);
  bool changed = created || mask_points_.size() != int64_t(mask_mesh_.vertices.size() / 2) || mask_indices_.size() != int64_t(mask_mesh_.indices.size());
  mask_points_.resize(mask_mesh_.vertices.size() / 2); mask_indices_.resize(mask_mesh_.indices.size());
  for (int64_t i = 0; i < mask_points_.size(); ++i) {
    const auto p = placement.xform(Vector2(mask_mesh_.vertices[i * 2], -mask_mesh_.vertices[i * 2 + 1]));
    changed |= mask_points_[i] != p; mask_points_.set(i, p);
  }
  for (int64_t i = 0; i < mask_indices_.size(); ++i) {
    const auto index = int32_t(mask_mesh_.indices[i]); changed |= mask_indices_[i] != index; mask_indices_.set(i, index);
  }
  if (changed) {
    rs->canvas_item_clear(mask_);
    if (!mask_indices_.is_empty()) rs->canvas_item_add_triangle_array(mask_, mask_indices_, mask_points_, PackedColorArray({Color(1, 1, 1, 1)}));
  }
  rs->canvas_item_set_visible(mask_, !mask_indices_.is_empty());
  rs->canvas_item_set_visibility_layer(mask_, get_visibility_layer());
}
}
