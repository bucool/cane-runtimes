#pragma once

#include <cane/load.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_format_loader.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace cane_godot {
using namespace godot;
bool is_cane_file(const String& path);

class CaneAsset : public Resource {
  GDCLASS(CaneAsset, Resource)
  PackedByteArray bytes_;
  std::shared_ptr<const cane::RuntimeAsset> data_;
  TypedArray<Texture2D> textures_;
  std::vector<cane::Texture> pages_;
  String source_path_;
  std::vector<Ref<Texture2D>> render_textures_;
  std::vector<std::array<Ref<ShaderMaterial>, 4>> materials_;
  std::array<Ref<Shader>, 4> shaders_;
  void textures_changed();
protected:
  static void _bind_methods();
public:
  static Ref<CaneAsset> from_file(const String& path);
  bool set_source_bytes(const PackedByteArray& bytes);
  PackedByteArray get_source_bytes() const { return bytes_; }
  void set_source_path(const String& path) { source_path_ = path; }
  String get_source_path() const { return source_path_; }
  void set_textures(const TypedArray<Texture2D>& textures);
  TypedArray<Texture2D> get_textures() const { return textures_.duplicate(); }
  void set_texture(int page, const Ref<Texture2D>& texture);
  int add_texture(const Ref<Texture2D>& texture, const Dictionary& settings = {});
  bool set_texture_settings(const TypedArray<Dictionary>& settings);
  TypedArray<Dictionary> get_texture_settings() const;
  const cane::Texture* texture_page(int page) const {
    return page >= 0 && page < int(pages_.size()) ? &pages_[page] : nullptr;
  }
  PackedStringArray get_animation_names() const;
  PackedStringArray get_skin_names() const;
  bool is_valid() const { return bool(data_); }
  std::shared_ptr<const cane::RuntimeAsset> data() const { return data_; }
  Ref<Texture2D> render_texture(int page);
  Ref<ShaderMaterial> material(int page, cane::BlendMode blend);
};

class CaneFormatLoader : public ResourceFormatLoader {
  GDCLASS(CaneFormatLoader, ResourceFormatLoader)
protected:
  static void _bind_methods() {}
public:
  PackedStringArray _get_recognized_extensions() const override;
  bool _recognize_path(const String& path, const StringName& type) const override;
  bool _handles_type(const StringName& type) const override;
  String _get_resource_type(const String& path) const override;
  PackedStringArray _get_dependencies(const String& path, bool add_types) const override;
  Variant _load(const String& path, const String& original_path, bool use_sub_threads, int32_t cache_mode) const override;
};

}
