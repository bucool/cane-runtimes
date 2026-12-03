#include "renderer.hpp"
#include "mount.hpp"
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <cstring>
#include <limits>

namespace cane_godot {
using RS = RenderingServer;

struct Renderer::Batch {
  RID item, mesh;
  PackedByteArray vertices, attributes, indices;
  int vertex_count = 0, index_count = 0;
  Ref<Texture2D> texture;
  Ref<ShaderMaterial> material;
  Batch(RID parent) {
    auto* rs = RS::get_singleton();
    item = rs->canvas_item_create(); mesh = rs->mesh_create();
    rs->canvas_item_set_parent(item, parent);
  }
  ~Batch() {
    if (auto* rs = RS::get_singleton()) { rs->free_rid(item); rs->free_rid(mesh); }
  }
};
Renderer::Renderer(CanvasItem* owner) : owner_(owner), rendering_(DisplayServer::get_singleton()->get_name() != "headless") {}
Renderer::~Renderer() = default;
void Renderer::clear() { batches_.clear(); }

void Renderer::sync_style() {
  if (batches_.empty()) return;
  const auto color = owner_->get_self_modulate();
  const auto visibility = owner_->get_visibility_layer();
  const auto light = owner_->get_light_mask();
  if (!style_dirty_ && color == self_modulate_ && visibility == visibility_layer_ && light == light_mask_) return;
  self_modulate_ = color; visibility_layer_ = visibility; light_mask_ = light; style_dirty_ = false;
  auto* rs = RS::get_singleton();
  for (const auto& batch : batches_) {
    rs->canvas_item_set_self_modulate(batch->item, color);
    rs->canvas_item_set_visibility_layer(batch->item, visibility);
    rs->canvas_item_set_light_mask(batch->item, light);
  }
}

void Renderer::update(CanePlayer& player) {
  if (!owner_->is_inside_tree()) { clear(); return; }
  for (auto* mount : mounts) mount->update(player, placement);
  if (!player.is_valid() || !rendering_) { clear(); return; }
  auto* rs = RS::get_singleton();
  const auto asset = player.get_asset();
  const auto& draws = player.skeleton()->frame.draws;
  cuts_.clear();
  if (!mounts.empty()) {
    std::size_t at = 0;
    for (int slot : player.skeleton()->frame.applied_order()) {
      for (auto* mount : mounts) if (mount->slot_index() == slot && mount->get_before()) cuts_.emplace_back(at, mount);
      if (at < draws.size() && draws[at]->slot == slot) ++at;
      for (auto* mount : mounts) if (mount->slot_index() == slot && !mount->get_before()) cuts_.emplace_back(at, mount);
    }
    for (auto* mount : mounts) if (mount->slot_index() < 0) cuts_.emplace_back(draws.size(), mount);
  }
  std::size_t batch_index = 0, begin = 0, triangle = 0, cut = 0;
  // Keep renderer-owned items before ordinary children; slot mounts split these items.
  int draw_index = std::numeric_limits<int>::min();
  while (begin < draws.size() || cut < cuts_.size()) {
    while (cut < cuts_.size() && cuts_[cut].first == begin)
      rs->canvas_item_set_draw_index(cuts_[cut++].second->render_item(), draw_index++);
    if (begin == draws.size()) break;
    const auto limit = cut < cuts_.size() ? cuts_[cut].first : draws.size();
    const auto& first = *draws[begin];
    const bool composite = int(first.blend) >= 2;
    std::size_t end = begin + 1, vertices = composite ? 3 : first.vertex_count, indices = composite ? 3 : first.index_count;
    if (!composite) while (end < limit && draws[end]->texture == first.texture && draws[end]->blend == first.blend) {
      vertices += draws[end]->vertex_count; indices += draws[end]->index_count; ++end;
    }
    if (batch_index == batches_.size()) {
      batches_.push_back(std::make_unique<Batch>(owner_->get_canvas_item()));
      style_dirty_ = true;
    }
    auto& batch = *batches_[batch_index];
    const bool rebuild = batch.vertex_count != int(vertices) || batch.index_count != int(indices);
    batch.vertices.resize(int64_t(vertices * 8));
    batch.attributes.resize(int64_t(vertices * 40));
    const bool short_indices = vertices <= 65536;
    batch.indices.resize(int64_t(indices * (short_indices ? 2 : 4)));
    auto* positions = reinterpret_cast<float*>(batch.vertices.ptrw());
    auto* attributes = reinterpret_cast<float*>(batch.attributes.ptrw());
    auto* index_data = batch.indices.ptrw();
    std::size_t v = 0, i = 0;
    bool attribute_changed = rebuild, index_changed = rebuild;
    float min_x = std::numeric_limits<float>::infinity(), min_y = min_x, max_x = -min_x, max_y = -min_x;
    for (std::size_t d = begin; d < end; ++d) {
      const auto& draw = *draws[d];
      const std::size_t count = composite ? 3 : draw.vertex_count;
      for (std::size_t k = 0; k < count; ++k) {
        const std::size_t source = composite ? draw.indices[triangle + k] : k;
        const float x = draw.vertices[source * 2], y = -draw.vertices[source * 2 + 1];
        positions[(v + k) * 2] = x; positions[(v + k) * 2 + 1] = y;
        min_x = std::min(min_x, x); min_y = std::min(min_y, y); max_x = std::max(max_x, x); max_y = std::max(max_y, y);
        float* a = attributes + (v + k) * 10;
        if (!rebuild && (a[0] != draw.uvs[source * 2] || a[1] != draw.uvs[source * 2 + 1] ||
            std::memcmp(a + 2, draw.light.data(), 16) || std::memcmp(a + 6, draw.dark.data(), 16))) attribute_changed = true;
        a[0] = draw.uvs[source * 2]; a[1] = draw.uvs[source * 2 + 1];
        std::memcpy(a + 2, draw.light.data(), 16); std::memcpy(a + 6, draw.dark.data(), 16);
      }
      const std::size_t index_count = composite ? 3 : draw.index_count;
      for (std::size_t k = 0; k < index_count; ++k) {
        const auto index = static_cast<std::uint32_t>(v + (composite ? k : draw.indices[k]));
        if (short_indices) {
          auto& target = reinterpret_cast<std::uint16_t*>(index_data)[i++];
          if (!rebuild && target != index) index_changed = true;
          target = static_cast<std::uint16_t>(index);
        } else {
          auto& target = reinterpret_cast<std::uint32_t*>(index_data)[i++];
          if (!rebuild && target != index) index_changed = true;
          target = index;
        }
      }
      v += count;
    }
    const AABB aabb(Vector3(min_x, min_y, 0), Vector3(max_x - min_x, max_y - min_y, 0));
    if (rebuild) {
      rs->mesh_clear(batch.mesh);
      Dictionary surface;
      const uint64_t format = RS::ARRAY_FORMAT_VERTEX | RS::ARRAY_FORMAT_TEX_UV | RS::ARRAY_FORMAT_CUSTOM0 | RS::ARRAY_FORMAT_CUSTOM1 |
        RS::ARRAY_FORMAT_INDEX | RS::ARRAY_FLAG_USE_2D_VERTICES | RS::ARRAY_FLAG_USE_DYNAMIC_UPDATE | RS::ARRAY_FLAG_FORMAT_CURRENT_VERSION |
        (uint64_t(RS::ARRAY_CUSTOM_RGBA_FLOAT) << RS::ARRAY_FORMAT_CUSTOM0_SHIFT) | (uint64_t(RS::ARRAY_CUSTOM_RGBA_FLOAT) << RS::ARRAY_FORMAT_CUSTOM1_SHIFT);
      surface["format"] = format; surface["primitive"] = RS::PRIMITIVE_TRIANGLES;
      surface["vertex_count"] = int(vertices); surface["index_count"] = int(indices);
      surface["vertex_data"] = batch.vertices; surface["attribute_data"] = batch.attributes; surface["index_data"] = batch.indices; surface["aabb"] = aabb;
      rs->mesh_add_surface(batch.mesh, surface);
      batch.vertex_count = int(vertices); batch.index_count = int(indices);
    } else {
      rs->mesh_surface_update_vertex_region(batch.mesh, 0, 0, batch.vertices);
      if (attribute_changed) rs->mesh_surface_update_attribute_region(batch.mesh, 0, 0, batch.attributes);
      if (index_changed) rs->mesh_surface_update_index_region(batch.mesh, 0, 0, batch.indices);
    }
    rs->mesh_set_custom_aabb(batch.mesh, aabb);
    rs->canvas_item_set_custom_rect(batch.item, true, Rect2(min_x, min_y, max_x - min_x, max_y - min_y));
    const auto texture = asset->render_texture(first.texture);
    const auto material = asset->material(first.texture, first.blend);
    if (batch.texture != texture || batch.material != material || rebuild) {
      batch.texture = texture; batch.material = material;
      rs->canvas_item_clear(batch.item);
      rs->canvas_item_set_material(batch.item, material.is_valid() ? material->get_rid() : RID());
      if (texture.is_valid()) rs->canvas_item_add_mesh(batch.item, batch.mesh, Transform2D(), Color(1, 1, 1, 1), texture->get_rid());
      const auto* info = asset->texture_page(first.texture);
      const auto& page = info ? *info : cane::Texture{};
      const auto filter = page.mag_filter == cane::Filter::nearest
        ? (page.mipmap_filter ? RS::CANVAS_ITEM_TEXTURE_FILTER_NEAREST_WITH_MIPMAPS : RS::CANVAS_ITEM_TEXTURE_FILTER_NEAREST)
        : (page.mipmap_filter ? RS::CANVAS_ITEM_TEXTURE_FILTER_LINEAR_WITH_MIPMAPS : RS::CANVAS_ITEM_TEXTURE_FILTER_LINEAR);
      rs->canvas_item_set_default_texture_filter(batch.item, filter);
      rs->canvas_item_set_default_texture_repeat(batch.item, page.wrap_u == cane::Wrap::repeat ? RS::CANVAS_ITEM_TEXTURE_REPEAT_ENABLED :
        page.wrap_u == cane::Wrap::mirror ? RS::CANVAS_ITEM_TEXTURE_REPEAT_MIRROR : RS::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
    }
    rs->canvas_item_set_copy_to_backbuffer(batch.item, composite, Rect2());
    rs->canvas_item_set_transform(batch.item, placement);
    rs->canvas_item_set_draw_index(batch.item, draw_index++);
    ++batch_index;
    if (composite && triangle + 3 < first.index_count) triangle += 3;
    else { begin = end; triangle = 0; }
  }
  batches_.resize(batch_index);
}

}
