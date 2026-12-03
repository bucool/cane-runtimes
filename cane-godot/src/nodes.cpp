#include "nodes.hpp"
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace cane_godot {

View::View(CanvasItem* owner) : renderer(owner) { player.instantiate(); }
void View::set_asset(const Ref<CaneAsset>& asset) {
  player->set_asset(asset);
  setup_bounds = player->get_bounds();
  if (player->is_valid() && autoplay != StringName()) { player->set_animation(0, autoplay); player->advance(0); }
}
void View::set_autoplay(const StringName& name) {
  autoplay = name;
  if (player->is_valid()) { player->set_animation(0, name); player->advance(0); }
}
void View::process(double delta) {
  if (playing && (preview || !Engine::get_singleton()->is_editor_hint())) player->advance(delta);
}

template<class T> static void bind_view() {
  ClassDB::bind_method(D_METHOD("set_asset", "asset"), &T::set_asset);
  ClassDB::bind_method(D_METHOD("get_asset"), &T::get_asset);
  ClassDB::bind_method(D_METHOD("get_player"), &T::get_player);
  ClassDB::bind_method(D_METHOD("set_autoplay", "animation"), &T::set_autoplay);
  ClassDB::bind_method(D_METHOD("get_autoplay"), &T::get_autoplay);
  ClassDB::bind_method(D_METHOD("set_playing", "playing"), &T::set_playing);
  ClassDB::bind_method(D_METHOD("is_playing"), &T::is_playing);
  ClassDB::bind_method(D_METHOD("set_preview", "preview"), &T::set_preview);
  ClassDB::bind_method(D_METHOD("get_preview"), &T::get_preview);
  ClassDB::bind_method(D_METHOD("refresh"), &T::refresh);
  const auto type = T::get_class_static();
  ClassDB::add_property(type, PropertyInfo(Variant::OBJECT, "asset", PROPERTY_HINT_RESOURCE_TYPE, "CaneAsset"), "set_asset", "get_asset");
  ClassDB::add_property(type, PropertyInfo(Variant::STRING_NAME, "autoplay"), "set_autoplay", "get_autoplay");
  ClassDB::add_property(type, PropertyInfo(Variant::BOOL, "playing"), "set_playing", "is_playing");
  ClassDB::add_property(type, PropertyInfo(Variant::BOOL, "preview"), "set_preview", "get_preview");
}

CaneSprite::CaneSprite() { view_.player->connect("frame_updated", callable_mp(this, &CaneSprite::refresh)); }
void CaneSprite::_bind_methods() { bind_view<CaneSprite>(); }
void CaneSprite::_process(double delta) { view_.process(delta); }
void CaneSprite::refresh() { view_.renderer.update(*view_.player.ptr()); }
void CaneSprite::reload_asset() {
  if (get_asset()->data() == view_.player->data()) refresh();
  else view_.set_asset(get_asset());
}
void CaneSprite::set_asset(const Ref<CaneAsset>& asset) {
  const auto old = get_asset();
  if (old.is_valid()) old->disconnect("changed", callable_mp(this, &CaneSprite::reload_asset));
  if (asset.is_valid()) asset->connect("changed", callable_mp(this, &CaneSprite::reload_asset));
  view_.set_asset(asset);
}
void CaneSprite::_notification(int what) {
  if (what == NOTIFICATION_ENTER_TREE) {
    RenderingServer::get_singleton()->connect("frame_pre_draw", callable_mp(this, &CaneSprite::sync_style));
    set_process(true); refresh();
  } else if (what == NOTIFICATION_EXIT_TREE) {
    RenderingServer::get_singleton()->disconnect("frame_pre_draw", callable_mp(this, &CaneSprite::sync_style));
    view_.renderer.clear();
  }
  else if (what == NOTIFICATION_DRAW) refresh();
}

CaneControl::CaneControl() { view_.player->connect("frame_updated", callable_mp(this, &CaneControl::refresh)); }
void CaneControl::_bind_methods() {
  bind_view<CaneControl>();
  ClassDB::bind_method(D_METHOD("set_fit", "fit"), &CaneControl::set_fit);
  ClassDB::bind_method(D_METHOD("get_fit"), &CaneControl::get_fit);
  ClassDB::bind_method(D_METHOD("get_content_transform"), &CaneControl::get_content_transform);
  ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fit"), "set_fit", "get_fit");
}
void CaneControl::_process(double delta) { view_.process(delta); }
void CaneControl::refresh() {
  const auto bounds = view_.setup_bounds;
  Transform2D placement;
  if (fit_ && bounds.size.x > 0 && bounds.size.y > 0 && get_size().x > 0 && get_size().y > 0) {
    const real_t scale = std::min(get_size().x / bounds.size.x, get_size().y / bounds.size.y);
    placement.set_scale(Vector2(scale, scale));
    placement.set_origin((get_size() - bounds.size * scale) * real_t(0.5) - bounds.position * scale);
  }
  view_.renderer.placement = placement;
  view_.renderer.update(*view_.player.ptr());
}
void CaneControl::reload_asset() {
  if (get_asset()->data() == view_.player->data()) refresh();
  else view_.set_asset(get_asset());
}
void CaneControl::set_asset(const Ref<CaneAsset>& asset) {
  const auto old = get_asset();
  if (old.is_valid()) old->disconnect("changed", callable_mp(this, &CaneControl::reload_asset));
  if (asset.is_valid()) asset->connect("changed", callable_mp(this, &CaneControl::reload_asset));
  view_.set_asset(asset);
}
void CaneControl::_notification(int what) {
  if (what == NOTIFICATION_ENTER_TREE) {
    RenderingServer::get_singleton()->connect("frame_pre_draw", callable_mp(this, &CaneControl::sync_style));
    set_process(true); refresh();
  } else if (what == NOTIFICATION_EXIT_TREE) {
    RenderingServer::get_singleton()->disconnect("frame_pre_draw", callable_mp(this, &CaneControl::sync_style));
    view_.renderer.clear();
  }
  else if (what == NOTIFICATION_DRAW || what == NOTIFICATION_RESIZED) refresh();
}

}
