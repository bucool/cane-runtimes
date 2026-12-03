#include "player.hpp"
#include <godot_cpp/variant/utility_functions.hpp>
#include <algorithm>
#include <stdexcept>

namespace cane_godot {
namespace {

void require(bool valid, const char* message) { if (!valid) throw std::invalid_argument(message); }

template<class T, class Packed> std::vector<T> values(const Variant& value) {
  const Packed array = value;
  std::vector<T> result(static_cast<std::size_t>(array.size()));
  for (int64_t i = 0; i < array.size(); ++i) result[i] = static_cast<T>(array[i]);
  return result;
}
std::vector<double> doubles(const Variant& value) { return values<double, PackedFloat64Array>(value); }
std::vector<int> integers(const Variant& value) { return values<int, PackedInt32Array>(value); }

std::shared_ptr<const cane::Geometry> geometry(const Dictionary& spec, const cane::Skeleton& skeleton) {
  if (spec.has("source")) {
    const int source = spec["source"];
    require(source >= 0 && source < int(skeleton.frame.attachments.size()), "Unknown geometry source.");
    return skeleton.frame.attachments[source]->geometry;
  }
  auto result = std::make_shared<cane::Geometry>(doubles(spec.get("positions", PackedFloat64Array())),
    values<std::uint32_t, PackedInt32Array>(spec.get("bones", PackedInt32Array())),
    doubles(spec.get("weights", PackedFloat64Array())),
    values<std::uint32_t, PackedInt32Array>(spec.get("starts", PackedInt32Array())));
  for (auto bone : result->bones) require(bone < skeleton.data->parents.size(), "Geometry bone is out of range.");
  return result;
}

void validate_mesh(const cane::Geometry& shape, const std::vector<float>& uvs,
                   const std::vector<std::uint32_t>& indices, int page, const CaneAsset& asset) {
  require(asset.texture_page(page) != nullptr, "Unknown texture page.");
  require(uvs.size() == shape.vertex_count() * 2 && indices.size() % 3 == 0, "Mesh UV/index layout is invalid.");
  for (auto index : indices) require(index < shape.vertex_count(), "Mesh index is out of range.");
}

} // namespace

int CanePlayer::find_attachment_key(int slot, const StringName& name) const {
  if (!data_) return -1;
  const std::string text = String(name).utf8().get_data();
  const auto& keys = data_->data->appearance.keys;
  for (std::size_t i = 0; i < keys.size(); ++i) if (keys[i].slot == slot && keys[i].name == text) return int(i);
  return -1;
}

int CanePlayer::add_attachment(const Dictionary& spec) {
  ERR_FAIL_COND_V(!skeleton_, -1);
  try {
    cane::Attachment attachment;
    if (spec.has("source")) {
      const int source = spec["source"];
      require(source >= 0 && source < int(skeleton_->frame.attachments.size()), "Unknown attachment source.");
      attachment = *skeleton_->frame.attachments[source];
    }
    attachment.name = String(spec.get("name", String::utf8(attachment.name.c_str()))).utf8().get_data();
    static const char* types[] = {"mesh", "bounding", "point", "path", "clipping"};
    const String type = spec.get("type", types[attachment.content.index()]);
    if (type == "region") {
      const Dictionary region = spec.get("region", Dictionary());
      cane::AtlasRegion r;
      r.texture = spec.get("texture", 0);
      r.u = region.get("u", 0.0); r.v = region.get("v", 0.0); r.u2 = region.get("u2", 1.0); r.v2 = region.get("v2", 1.0);
      r.original_width = region.get("original_width", 1.0); r.original_height = region.get("original_height", 1.0);
      r.width = region.get("width", r.original_width); r.height = region.get("height", r.original_height);
      r.offset_x = region.get("offset_x", 0.0); r.offset_y = region.get("offset_y", 0.0); r.rotation = region.get("rotation", 0);
      require(r.original_width > 0 && r.original_height > 0 && r.rotation >= 0 && r.rotation <= 270 && r.rotation % 90 == 0,
              "Invalid atlas region dimensions or rotation.");
      attachment = cane::region_attachment(attachment.name, r, spec.get("width", r.original_width), spec.get("height", r.original_height),
        spec.get("x", 0.0), spec.get("y", 0.0), spec.get("rotation", 0.0));
    } else if (spec.has("geometry")) attachment.geometry = geometry(spec["geometry"], *skeleton_);
    require(bool(attachment.geometry), "Attachment geometry is required.");

    if (type == "mesh" || type == "region") {
      const auto* source = std::get_if<cane::MeshAttachment>(&attachment.content);
      cane::MeshAttachment mesh = source ? *source : cane::MeshAttachment();
      if (spec.has("texture")) mesh.texture = spec["texture"];
      if (spec.has("uvs")) mesh.uvs = values<float, PackedFloat32Array>(spec["uvs"]);
      if (spec.has("indices")) mesh.indices = values<std::uint32_t, PackedInt32Array>(spec["indices"]);
      if (spec.has("color")) {
        const Color color = spec["color"];
        mesh.color = {color.r, color.g, color.b, color.a};
      }
      if (spec.has("placement")) {
        const Vector2 point = spec["placement"];
        mesh.placement = cane::Point{point.x, point.y};
      }
      if (spec.has("sequence")) {
        mesh.sequence.reset();
        const Array frames = spec["sequence"];
        if (!frames.is_empty()) {
          auto sequence = std::make_shared<cane::Sequence>();
          sequence->setup_index = spec.get("setup_index", 0);
          for (int64_t i = 0; i < frames.size(); ++i) {
            const Dictionary frame = frames[i];
            cane::SequenceFrame value;
            value.texture = frame.get("texture", mesh.texture);
            value.uvs = frame.has("uvs") ? values<float, PackedFloat32Array>(frame["uvs"]) : mesh.uvs;
            if (frame.has("geometry")) value.geometry = geometry(frame["geometry"], *skeleton_);
            sequence->frames.push_back(std::move(value));
          }
          mesh.sequence = std::move(sequence);
        }
      }
      validate_mesh(*attachment.geometry, mesh.uvs, mesh.indices, mesh.texture, *asset_.ptr());
      if (mesh.sequence) for (const auto& frame : mesh.sequence->frames)
        validate_mesh(frame.geometry ? *frame.geometry : *attachment.geometry, frame.uvs, mesh.indices, frame.texture, *asset_.ptr());
      attachment.content = std::move(mesh);
    } else if (type == "bounding") attachment.content = cane::BoundingAttachment();
    else if (type == "point") {
      require(attachment.geometry->vertex_count() == 1, "A point attachment needs one vertex.");
      const auto* source = std::get_if<cane::PointAttachment>(&attachment.content);
      attachment.content = cane::PointAttachment{spec.get("rotation", source ? source->rotation : 0.0)};
    } else if (type == "path") {
      const auto* source = std::get_if<cane::PathAttachment>(&attachment.content);
      cane::PathAttachment path = source ? *source : cane::PathAttachment();
      path.closed = spec.get("closed", path.closed); path.constant_speed = spec.get("constant_speed", path.constant_speed);
      if (spec.has("lengths")) path.lengths = doubles(spec["lengths"]);
      const auto count = attachment.geometry->vertex_count();
      require(count >= (path.closed ? 3u : 4u) && (count - (path.closed ? 0 : 1)) % 3 == 0, "Invalid cubic path layout.");
      require(path.constant_speed || path.lengths.size() == count / 3, "Path needs one cumulative length per curve.");
      attachment.content = std::move(path);
    } else if (type == "clipping") {
      const auto* source = std::get_if<cane::ClippingAttachment>(&attachment.content);
      cane::ClippingAttachment clip = source ? *source : cane::ClippingAttachment();
      clip.end_slot = spec.get("end_slot", clip.end_slot); clip.convex = spec.get("convex", clip.convex); clip.inverse = spec.get("inverse", clip.inverse);
      require(clip.end_slot >= -1 && clip.end_slot < int(skeleton_->frame.slots.size()), "Clipping end slot is out of range.");
      attachment.content = clip;
    } else require(false, "Unknown attachment type.");
    return skeleton_->add_attachment(std::make_shared<cane::Attachment>(std::move(attachment)));
  } catch (const std::exception& error) {
    UtilityFunctions::push_error(String("Cane attachment: ") + error.what());
    return -1;
  }
}

void CanePlayer::set_skins(const Array& selected) {
  if (!skeleton_) return;
  try {
    std::vector<cane::Skin> skins;
    const auto& appearance = data_->data->appearance;
    for (int64_t i = 0; i < selected.size(); ++i) {
      if (selected[i].get_type() != Variant::DICTIONARY) {
        const std::string name = String(selected[i]).utf8().get_data();
        const auto found = std::find_if(appearance.skins.begin(), appearance.skins.end(), [&](const cane::Skin& skin) { return skin.name == name; });
        require(found != appearance.skins.end(), "Unknown skin.");
        skins.push_back(*found);
      } else {
        const Dictionary spec = selected[i];
        cane::Skin skin;
        skin.name = String(spec.get("name", "")).utf8().get_data();
        const auto pairs = integers(spec.get("bindings", PackedInt32Array()));
        require(pairs.size() % 2 == 0, "Skin bindings must be key/attachment pairs.");
        for (std::size_t p = 0; p < pairs.size(); p += 2) {
          require(pairs[p] >= 0 && pairs[p] < int(appearance.keys.size()) && pairs[p + 1] >= -1 &&
            pairs[p + 1] < int(skeleton_->frame.attachments.size()), "Skin binding is out of range.");
          skin.bindings.emplace_back(pairs[p], pairs[p + 1]);
        }
        skin.bones = integers(spec.get("bones", PackedInt32Array()));
        skin.constraints = integers(spec.get("constraints", PackedInt32Array()));
        for (int bone : skin.bones) require(bone >= 0 && bone < int(data_->data->parents.size()), "Skin bone is out of range.");
        for (int constraint : skin.constraints) require(constraint >= 0 && constraint < int(data_->data->constraints.size()), "Skin constraint is out of range.");
        skins.push_back(std::move(skin));
      }
    }
    skeleton_->set_skins(std::move(skins));
  } catch (const std::exception& error) { UtilityFunctions::push_error(String("Cane skin: ") + error.what()); }
}

}
