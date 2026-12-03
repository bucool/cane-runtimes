#pragma once

#include <cane/data.hpp>
#include <string_view>

namespace cane {

enum class ColorSpace { srgb, linear };
enum class AlphaMode { straight, premultiplied };
enum class Filter { nearest, linear };
enum class Wrap { clamp, repeat, mirror };
struct Texture {
  std::string id, path;
  int width = 0, height = 0;
  ColorSpace color_space = ColorSpace::srgb;
  AlphaMode alpha_mode = AlphaMode::straight;
  Filter min_filter = Filter::linear, mag_filter = Filter::linear;
  std::optional<Filter> mipmap_filter;
  Wrap wrap_u = Wrap::clamp, wrap_v = Wrap::clamp;
};
struct RuntimeAsset {
  std::string name;
  std::shared_ptr<const SkeletonData> data;
  std::vector<Texture> textures;
  std::vector<std::string> bone_ids, slot_ids, attachment_ids, skin_ids, constraint_ids, animation_ids;
};
// Input bytes may be released immediately after loading.
RuntimeAsset load(std::string_view json);
RuntimeAsset load(const std::uint8_t* bytes, std::size_t size);

}
