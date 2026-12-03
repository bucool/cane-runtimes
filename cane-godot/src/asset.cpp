#include "asset.hpp"
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <cstring>

namespace cane_godot {

static cane::RuntimeAsset decode(const PackedByteArray& bytes) {
  if (bytes.size() >= 8 && std::memcmp(bytes.ptr(), "CANE2IDX", 8) == 0)
    return cane::load(bytes.ptr(), static_cast<std::size_t>(bytes.size()));
  return cane::load(std::string_view(reinterpret_cast<const char*>(bytes.ptr()), static_cast<std::size_t>(bytes.size())));
}

bool is_cane_file(const String& path) {
  const String extension = path.get_extension().to_lower();
  if (extension == "cane2") return true;
  if (extension != "json") return false;
  const Variant value = JSON::parse_string(FileAccess::get_file_as_string(path));
  if (value.get_type() != Variant::DICTIONARY) return false;
  const Dictionary document = value;
  const Variant version = document.get("version", 0);
  return (version.get_type() == Variant::INT || version.get_type() == Variant::FLOAT) &&
    double(version) == 2 && document.has("model") && document.has("buffers");
}

void CaneAsset::_bind_methods() {
  ClassDB::bind_static_method("CaneAsset", D_METHOD("from_file", "path"), &CaneAsset::from_file);
  ClassDB::bind_method(D_METHOD("set_source_bytes", "bytes"), &CaneAsset::set_source_bytes);
  ClassDB::bind_method(D_METHOD("get_source_bytes"), &CaneAsset::get_source_bytes);
  ClassDB::bind_method(D_METHOD("set_source_path", "path"), &CaneAsset::set_source_path);
  ClassDB::bind_method(D_METHOD("get_source_path"), &CaneAsset::get_source_path);
  ClassDB::bind_method(D_METHOD("set_textures", "textures"), &CaneAsset::set_textures);
  ClassDB::bind_method(D_METHOD("get_textures"), &CaneAsset::get_textures);
  ClassDB::bind_method(D_METHOD("set_texture", "page", "texture"), &CaneAsset::set_texture);
  ClassDB::bind_method(D_METHOD("add_texture", "texture", "settings"), &CaneAsset::add_texture, DEFVAL(Dictionary()));
  ClassDB::bind_method(D_METHOD("set_texture_settings", "settings"), &CaneAsset::set_texture_settings);
  ClassDB::bind_method(D_METHOD("get_texture_settings"), &CaneAsset::get_texture_settings);
  ClassDB::bind_method(D_METHOD("get_animation_names"), &CaneAsset::get_animation_names);
  ClassDB::bind_method(D_METHOD("get_skin_names"), &CaneAsset::get_skin_names);
  ClassDB::bind_method(D_METHOD("is_valid"), &CaneAsset::is_valid);
  ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "source_bytes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_source_bytes", "get_source_bytes");
  ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_source_path", "get_source_path");
  ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "texture_settings", PROPERTY_HINT_ARRAY_TYPE, "Dictionary", PROPERTY_USAGE_STORAGE), "set_texture_settings", "get_texture_settings");
  ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "textures", PROPERTY_HINT_ARRAY_TYPE, "Texture2D"), "set_textures", "get_textures");
}

bool CaneAsset::set_source_bytes(const PackedByteArray& bytes) {
  try {
    auto data = std::make_shared<cane::RuntimeAsset>(decode(bytes));
    bytes_ = bytes;
    data_ = std::move(data);
    pages_ = data_->textures;
    render_textures_.clear(); materials_.clear();
    emit_changed();
    return true;
  } catch (const std::exception& error) {
    UtilityFunctions::push_error(String("Cane asset: ") + error.what());
    return false;
  }
}

void CaneAsset::set_textures(const TypedArray<Texture2D>& textures) {
  const auto changed = callable_mp(this, &CaneAsset::textures_changed);
  for (int64_t i = 0; i < textures_.size(); ++i) {
    const Ref<Texture2D> texture = textures_[i];
    if (texture.is_valid() && texture->is_connected("changed", changed)) texture->disconnect("changed", changed);
  }
  textures_ = textures.duplicate();
  for (int64_t i = 0; i < textures_.size(); ++i) {
    const Ref<Texture2D> texture = textures_[i];
    if (texture.is_valid() && !texture->is_connected("changed", changed)) texture->connect("changed", changed);
  }
  textures_changed();
}

void CaneAsset::set_texture(int page, const Ref<Texture2D>& texture) {
  ERR_FAIL_COND(page < 0 || page >= textures_.size());
  auto textures = get_textures();
  textures[page] = texture;
  set_textures(textures);
}

static bool page_settings(const Dictionary& options, cane::Texture& page) {
  const int space = options.get("color_space", int(page.color_space));
  const int alpha = options.get("alpha_mode", int(page.alpha_mode));
  const int min = options.get("min_filter", int(page.min_filter)), mag = options.get("mag_filter", int(page.mag_filter));
  const int mip = options.get("mipmap_filter", page.mipmap_filter ? int(*page.mipmap_filter) : -1);
  const int u = options.get("wrap_u", int(page.wrap_u)), v = options.get("wrap_v", int(page.wrap_v));
  ERR_FAIL_COND_V(space < 0 || space > 1 || alpha < 0 || alpha > 1 || min < 0 || min > 1 || mag < 0 || mag > 1 ||
    mip < -1 || mip > 1 || u < 0 || u > 2 || v < 0 || v > 2, false);
  page.color_space = cane::ColorSpace(space); page.alpha_mode = cane::AlphaMode(alpha);
  page.min_filter = cane::Filter(min); page.mag_filter = cane::Filter(mag);
  page.mipmap_filter = mip < 0 ? std::nullopt : std::optional<cane::Filter>(cane::Filter(mip));
  page.wrap_u = cane::Wrap(u); page.wrap_v = cane::Wrap(v);
  return true;
}

int CaneAsset::add_texture(const Ref<Texture2D>& texture, const Dictionary& settings) {
  ERR_FAIL_COND_V(!data_ || texture.is_null(), -1);
  cane::Texture page;
  if (!page_settings(settings, page)) return -1;
  page.width = texture->get_width(); page.height = texture->get_height();
  const int index = int(pages_.size());
  pages_.push_back(std::move(page));
  auto textures = get_textures();
  if (textures.size() <= index) textures.resize(index + 1);
  textures[index] = texture;
  set_textures(textures);
  return index;
}

bool CaneAsset::set_texture_settings(const TypedArray<Dictionary>& settings) {
  ERR_FAIL_COND_V(!data_ || settings.size() < int64_t(data_->textures.size()), false);
  auto pages = data_->textures;
  pages.resize(settings.size());
  for (int64_t i = 0; i < settings.size(); ++i) if (!page_settings(settings[i], pages[i])) return false;
  pages_ = std::move(pages);
  materials_.clear();
  textures_changed();
  return true;
}

TypedArray<Dictionary> CaneAsset::get_texture_settings() const {
  TypedArray<Dictionary> settings;
  for (const auto& page : pages_) {
    Dictionary item;
    item["color_space"] = int(page.color_space); item["alpha_mode"] = int(page.alpha_mode);
    item["min_filter"] = int(page.min_filter); item["mag_filter"] = int(page.mag_filter);
    item["mipmap_filter"] = page.mipmap_filter ? int(*page.mipmap_filter) : -1;
    item["wrap_u"] = int(page.wrap_u); item["wrap_v"] = int(page.wrap_v);
    settings.push_back(item);
  }
  return settings;
}

void CaneAsset::textures_changed() {
  render_textures_.clear();
  emit_changed();
}

Ref<CaneAsset> CaneAsset::from_file(const String& path) {
  const auto file = FileAccess::open(path, FileAccess::READ);
  if (file.is_null()) {
    UtilityFunctions::push_error("Cannot open Cane asset: ", path);
    return {};
  }
  Ref<CaneAsset> asset;
  asset.instantiate();
  if (!asset->set_source_bytes(file->get_buffer(file->get_length()))) return {};
  asset->source_path_ = path;
  for (const auto& page : asset->data_->textures) {
    const String page_path = path.get_base_dir().path_join(String::utf8(page.path.c_str())).simplify_path();
    // Native texture import may bleed transparent pixels or premultiply them again.
    // Load the declared page bytes; the editor export adapter includes these dependencies.
    Ref<Image> image;
    image.instantiate();
    const auto result = page_path.get_extension().to_lower() == "png"
      ? image->load_png_from_buffer(FileAccess::get_file_as_bytes(page_path)) : image->load(page_path);
    if (result != OK) {
      UtilityFunctions::push_error("Cannot load Cane texture: ", page_path);
      return {};
    }
    if (page.mipmap_filter) image->generate_mipmaps();
    asset->textures_.push_back(ImageTexture::create_from_image(image));
  }
  asset->set_textures(asset->textures_);
  return asset;
}

PackedStringArray CaneAsset::get_animation_names() const {
  PackedStringArray names;
  if (data_) for (const auto& animation : data_->data->animations) names.push_back(String::utf8(animation->name.c_str()));
  return names;
}
PackedStringArray CaneAsset::get_skin_names() const {
  PackedStringArray names;
  if (data_) for (const auto& skin : data_->data->appearance.skins) names.push_back(String::utf8(skin.name.c_str()));
  return names;
}

PackedStringArray CaneFormatLoader::_get_recognized_extensions() const { return PackedStringArray({"cane2", "json"}); }
bool CaneFormatLoader::_handles_type(const StringName& type) const { return type == StringName("CaneAsset"); }
bool CaneFormatLoader::_recognize_path(const String& path, const StringName& type) const {
  if (type != StringName() && !_handles_type(type)) return false;
  return _handles_type(type) ? _get_recognized_extensions().has(path.get_extension().to_lower()) : is_cane_file(path);
}
String CaneFormatLoader::_get_resource_type(const String& path) const { return is_cane_file(path) ? "CaneAsset" : ""; }
PackedStringArray CaneFormatLoader::_get_dependencies(const String& path, bool add_types) const {
  PackedStringArray dependencies;
  const auto bytes = FileAccess::get_file_as_bytes(path);
  try {
    const auto asset = decode(bytes);
    for (const auto& page : asset.textures) {
      String dependency = path.get_base_dir().path_join(String::utf8(page.path.c_str())).simplify_path();
      if (add_types) dependency += "::Texture2D";
      dependencies.push_back(dependency);
    }
  } catch (const std::exception& error) { UtilityFunctions::push_error("Cane dependencies: ", error.what()); }
  return dependencies;
}
Variant CaneFormatLoader::_load(const String& path, const String&, bool, int32_t) const { return CaneAsset::from_file(path); }

}
