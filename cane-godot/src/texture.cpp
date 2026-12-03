#include "asset.hpp"
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <cmath>

namespace cane_godot {

Ref<Texture2D> CaneAsset::render_texture(int page) {
  if (!texture_page(page) || page >= textures_.size()) return {};
  render_textures_.resize(pages_.size());
  auto& result = render_textures_[page];
  if (result.is_valid()) return result;
  Ref<Texture2D> source = textures_[page];
  if (source.is_null()) return {};
  const auto& info = pages_[page];
  const bool transfer = info.color_space != cane::ColorSpace::srgb;
  if (!transfer && !info.mipmap_filter) { result = source; return result; }
  // The color transfer must happen before interpolation, preserving the source alpha association.
  Ref<Image> image = source->get_image();
  if (image.is_null()) return {};
  if (!transfer && image->has_mipmaps()) { result = source; return result; }
  image = image->duplicate();
  if (image->is_compressed() && image->decompress() != OK) return {};
  if (transfer) {
    image->clear_mipmaps();
    image->convert(Image::FORMAT_RGBAF);
    auto pixels = image->get_data();
    float* values = reinterpret_cast<float*>(pixels.ptrw());
    const bool pma = info.alpha_mode == cane::AlphaMode::premultiplied;
    for (int64_t i = 0; i + 3 < pixels.size() / 4; i += 4) {
      const float alpha = values[i + 3];
      for (int c = 0; c < 3; ++c) {
        const float value = pma ? (alpha > 0 ? values[i + c] / alpha : 0) : values[i + c];
        const float encoded = value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
        values[i + c] = pma ? encoded * alpha : encoded;
      }
    }
    image->set_data(image->get_width(), image->get_height(), false, Image::FORMAT_RGBAF, pixels);
  }
  if (info.mipmap_filter) image->generate_mipmaps();
  result = ImageTexture::create_from_image(image);
  return result;
}

Ref<ShaderMaterial> CaneAsset::material(int page, cane::BlendMode blend) {
  if (!texture_page(page)) return {};
  materials_.resize(pages_.size());
  const int mode = static_cast<int>(blend);
  auto& result = materials_[page][mode];
  if (result.is_valid()) return result;
  auto& shader = shaders_[mode];
  if (shader.is_null()) {
    shader.instantiate();
    String code = "shader_type canvas_item;\nrender_mode unshaded, ";
    code += mode == 1 ? "blend_add;\n" : "blend_premul_alpha;\n";
    if (mode >= 2) code += "uniform sampler2D destination : hint_screen_texture, filter_nearest, repeat_disable;\n";
    code += R"(
uniform bool premultiplied = true;
uniform bool manual_sample = false;
uniform int min_filter = 1;
uniform int mag_filter = 1;
uniform int mip_filter = -1;
uniform ivec2 wrap_modes = ivec2(0);
varying vec4 light;
varying vec4 dark;
varying vec4 host;
int wrap_index(int index, int size, int mode) {
  if (mode == 0) return clamp(index, 0, size - 1);
  int period = mode == 1 ? size : size * 2;
  index = ((index % period) + period) % period;
  return mode == 2 && index >= size ? period - 1 - index : index;
}
vec4 texel(sampler2D page, ivec2 index, ivec2 size, int level) {
  return texelFetch(page, ivec2(wrap_index(index.x, size.x, wrap_modes.x), wrap_index(index.y, size.y, wrap_modes.y)), level);
}
vec4 sample_level(sampler2D page, vec2 uv, int level, int filter_mode) {
  ivec2 size = textureSize(page, level);
  if (filter_mode == 0) return texel(page, ivec2(floor(uv * vec2(size))), size, level);
  vec2 pixel = uv * vec2(size) - vec2(0.5);
  ivec2 at = ivec2(floor(pixel));
  vec2 f = fract(pixel);
  return mix(mix(texel(page, at, size, level), texel(page, at + ivec2(1, 0), size, level), f.x),
             mix(texel(page, at + ivec2(0, 1), size, level), texel(page, at + ivec2(1, 1), size, level), f.x), f.y);
}
vec4 sample_page(sampler2D page, vec2 uv) {
  if (!manual_sample) return texture(page, uv);
  vec2 size = vec2(textureSize(page, 0));
  vec2 dx = dFdx(uv) * size, dy = dFdy(uv) * size;
  float footprint = max(dot(dx, dx), dot(dy, dy));
  if (footprint <= 1.0) return sample_level(page, uv, 0, mag_filter);
  if (mip_filter < 0) return sample_level(page, uv, 0, min_filter);
  float level = clamp(0.5 * log2(footprint), 0.0, floor(log2(max(size.x, size.y))));
  if (mip_filter == 0) return sample_level(page, uv, int(floor(level + 0.5)), min_filter);
  int low = int(floor(level));
  int high = min(low + 1, int(floor(log2(max(size.x, size.y)))));
  return mix(sample_level(page, uv, low, min_filter), sample_level(page, uv, high, min_filter), fract(level));
}
void vertex() {
  light = CUSTOM0;
  dark = CUSTOM1;
  host = COLOR;
}
void fragment() {
  vec4 pixel = sample_page(TEXTURE, UV);
  vec3 rgb = pixel.rgb;
  if (premultiplied) rgb = pixel.a > 0.0 ? rgb / pixel.a : vec3(0.0);
  rgb = (rgb * light.rgb + (vec3(1.0) - rgb) * dark.rgb * dark.a) * host.rgb;
  float alpha = pixel.a * light.a * host.a;
)";
    if (mode == 0) code += "COLOR = vec4(rgb * alpha, alpha);\n";
    // Godot's additive mode multiplies both source RGB and alpha by source alpha.
    else if (mode == 1) code += "float coverage = sqrt(max(alpha, 0.0)); COLOR = vec4(rgb * coverage, coverage);\n";
    else {
      // Let native PMA blending preserve destination alpha; screen-copy alpha differs by backend.
      code += "vec3 dest = textureLod(destination, SCREEN_UV, 0.0).rgb; vec3 src = rgb * alpha;\n";
      code += mode == 2 ? "COLOR = vec4(src * dest, alpha);\n" :
                          "COLOR = vec4(src + dest * (vec3(alpha) - src), alpha);\n";
    }
    shader->set_code(code + "}\n");
  }
  result.instantiate();
  result->set_shader(shader);
  const auto& info = pages_[page];
  result->set_shader_parameter("premultiplied", info.alpha_mode == cane::AlphaMode::premultiplied);
  result->set_shader_parameter("manual_sample", info.min_filter != info.mag_filter || info.wrap_u != info.wrap_v || info.mipmap_filter == cane::Filter::nearest);
  result->set_shader_parameter("min_filter", int(info.min_filter));
  result->set_shader_parameter("mag_filter", int(info.mag_filter));
  result->set_shader_parameter("mip_filter", info.mipmap_filter ? int(*info.mipmap_filter) : -1);
  result->set_shader_parameter("wrap_modes", Vector2i(int(info.wrap_u), int(info.wrap_v)));
  return result;
}

}
