#pragma once

#include "player.hpp"
#include <godot_cpp/classes/node2d.hpp>

namespace cane_godot {
struct View;

// Direct child of a CaneSprite or CaneControl. Child transforms are bone-local offsets.
class CaneMount : public Node2D {
  GDCLASS(CaneMount, Node2D)
  View* view_ = nullptr;
  StringName target_;
  bool slot_ = false, before_ = false, follow_attachment_ = true, inherit_color_ = true;
  std::shared_ptr<const cane::RuntimeAsset> data_;
  int index_ = -1;
  bool clipping_ = true;
  RID mask_;
  cane::ClippingBoundary boundary_;
  cane::MeshBuffer mask_mesh_;
  PackedVector2Array mask_points_;
  PackedInt32Array mask_indices_;
  Transform2D mask_canvas_;
  Rect2 mask_rect_;
  void refresh_mask();
  void changed();
  void clear_mask();
  void update_mask(CanePlayer& player, const Transform2D& placement, bool visible);
protected:
  static void _bind_methods();
  void _notification(int what);
public:
  void set_target(const StringName& value) { target_ = value; data_.reset(); changed(); }
  StringName get_target() const { return target_; }
  void set_slot(bool value) { slot_ = value; data_.reset(); changed(); }
  bool get_slot() const { return slot_; }
  void set_before(bool value) { before_ = value; changed(); }
  bool get_before() const { return before_; }
  void set_follow_attachment(bool value) { follow_attachment_ = value; changed(); }
  bool get_follow_attachment() const { return follow_attachment_; }
  void set_inherit_color(bool value) { inherit_color_ = value; changed(); }
  bool get_inherit_color() const { return inherit_color_; }
  void set_clipping(bool value) { clipping_ = value; changed(); }
  bool get_clipping() const { return clipping_; }
  int slot_index() const { return slot_ ? index_ : -1; }
  RID render_item() const { return mask_.is_valid() ? mask_ : get_canvas_item(); }
  void update(CanePlayer& player, const Transform2D& placement);
};
}
