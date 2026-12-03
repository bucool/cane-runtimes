#pragma once

#include "player.hpp"
#include <godot_cpp/classes/canvas_item.hpp>

namespace cane_godot {
class CaneMount;

// Canvas resources and upload buffers are retained across frames; Core owns all evaluated geometry.
class Renderer {
  struct Batch;
  CanvasItem* owner_;
  bool rendering_;
  bool style_dirty_ = true;
  Color self_modulate_;
  uint32_t visibility_layer_ = 0;
  int32_t light_mask_ = 0;
  std::vector<std::unique_ptr<Batch>> batches_;
  std::vector<std::pair<std::size_t, CaneMount*>> cuts_;
public:
  std::vector<CaneMount*> mounts;
  Transform2D placement;
  explicit Renderer(CanvasItem* owner);
  ~Renderer();
  void update(CanePlayer& player);
  void sync_style();
  void clear();
};

}
