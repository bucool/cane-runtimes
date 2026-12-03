#pragma once

#include "renderer.hpp"
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/control.hpp>

namespace cane_godot {

struct View {
  Ref<CanePlayer> player;
  Renderer renderer;
  StringName autoplay;
  Rect2 setup_bounds;
  bool playing = true, preview = false;
  explicit View(CanvasItem* owner);
  void set_asset(const Ref<CaneAsset>& asset);
  void set_autoplay(const StringName& name);
  void process(double delta);
};

class CaneSprite : public Node2D {
  GDCLASS(CaneSprite, Node2D)
  View view_{this};
protected:
  static void _bind_methods();
  void _notification(int what);
public:
  CaneSprite();
  View& view() { return view_; }
  void _process(double delta) override;
  void refresh();
  void sync_style() { view_.renderer.sync_style(); }
  void reload_asset();
  void set_asset(const Ref<CaneAsset>& asset);
  Ref<CaneAsset> get_asset() const { return view_.player->get_asset(); }
  Ref<CanePlayer> get_player() const { return view_.player; }
  void set_autoplay(const StringName& name) { view_.set_autoplay(name); }
  StringName get_autoplay() const { return view_.autoplay; }
  void set_playing(bool value) { view_.playing = value; }
  bool is_playing() const { return view_.playing; }
  void set_preview(bool value) { view_.preview = value; }
  bool get_preview() const { return view_.preview; }
};

class CaneControl : public Control {
  GDCLASS(CaneControl, Control)
  View view_{this};
  bool fit_ = true;
protected:
  static void _bind_methods();
  void _notification(int what);
public:
  CaneControl();
  View& view() { return view_; }
  void _process(double delta) override;
  void refresh();
  void sync_style() { view_.renderer.sync_style(); }
  void reload_asset();
  void set_asset(const Ref<CaneAsset>& asset);
  Ref<CaneAsset> get_asset() const { return view_.player->get_asset(); }
  Ref<CanePlayer> get_player() const { return view_.player; }
  void set_autoplay(const StringName& name) { view_.set_autoplay(name); }
  StringName get_autoplay() const { return view_.autoplay; }
  void set_playing(bool value) { view_.playing = value; }
  bool is_playing() const { return view_.playing; }
  void set_preview(bool value) { view_.preview = value; }
  bool get_preview() const { return view_.preview; }
  void set_fit(bool value) { fit_ = value; refresh(); }
  bool get_fit() const { return fit_; }
  Transform2D get_content_transform() const { return view_.renderer.placement; }
};

}
