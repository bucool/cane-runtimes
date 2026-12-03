#include <cane/load.hpp>
#include "document.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace cane {
namespace {

using format::Value;
void check(bool valid, const char* message) { if (!valid) throw std::invalid_argument(message); }
int integer(const Value& value) {
  const double number = value.number();
  check(std::isfinite(number) && number == std::trunc(number) && number >= std::numeric_limits<int>::min() &&
        number <= std::numeric_limits<int>::max(), "Expected runtime i32");
  return static_cast<int>(number);
}
int index(const Value& value, std::size_t count) {
  const int i = integer(value); check(i >= 0 && static_cast<std::size_t>(i) < count, "Runtime index out of range"); return i;
}
int optional_index(const Value& value, std::size_t count) { return value.null() ? -1 : index(value, count); }
template<class T> const std::vector<T>& buffer(const format::Document& doc, const Value& value) {
  const auto* b = std::get_if<std::vector<T>>(&doc.buffers[index(value, doc.buffers.size())]);
  check(b != nullptr, "Incorrect runtime numeric buffer type"); return *b;
}
template<std::size_t N> std::array<double, N> tuple(const Value& value) {
  const auto& items = value.array(); check(items.size() == N, "Incorrect runtime tuple length");
  std::array<double, N> out{};
  for (std::size_t i = 0; i < N; ++i) out[i] = items[i].number();
  return out;
}
template<class T> T enumeration(const Value& value, std::initializer_list<const char*> names) {
  const auto& name = value.string(); int i = 0;
  for (const auto* candidate : names) { if (name == candidate) return static_cast<T>(i); ++i; }
  throw std::invalid_argument("Unknown runtime enum: " + name);
}
std::vector<int> indices(const Value& value, std::size_t count) {
  std::vector<int> out; out.reserve(value.array().size());
  for (const auto& v : value.array()) out.push_back(index(v, count));
  return out;
}
std::vector<double> numbers(const Value& value) {
  std::vector<double> out; out.reserve(value.array().size());
  for (const auto& v : value.array()) out.push_back(v.number());
  return out;
}
std::vector<std::pair<int, int>> bindings(const Value& value, std::size_t keys, std::size_t attachments) {
  std::vector<std::pair<int, int>> out;
  for (const auto& pair : value.array()) {
    const auto& a = pair.array(); check(a.size() == 2, "Invalid skin binding");
    const int attachment = integer(a[1]); check(attachment == -1 || (attachment >= 0 && static_cast<std::size_t>(attachment) < attachments), "Invalid skin attachment");
    out.emplace_back(index(a[0], keys), attachment);
  }
  return out;
}

RuntimeAsset compile(format::Document document) {
  const auto& m = document.model;
  const auto& bone_rows = m.at("bones").array(), &slot_rows = m.at("slots").array(), &constraint_rows = m.at("constraints").array();
  const auto& skin_rows = m.at("skins").array(), &animation_rows = m.at("animations").array(), &texture_rows = m.at("textures").array();
  const auto& key_rows = m.at("keys").array();
  RuntimeAsset asset; asset.name = m.at("name").string();
  std::vector<Bone> bones;
  for (const auto& b : bone_rows) {
    Bone bone{b.at("name").string(), optional_index(b.at("parent"), bones.size()), b.at("length").number(),
              tuple<8>(b.at("setup")), b.at("skinRequired").boolean()};
    index(b.at("setup").array()[7], 5);
    bones.push_back(std::move(bone)); asset.bone_ids.push_back(b.at("id").string());
  }
  for (const auto& t : texture_rows) {
    Texture texture;
    texture.id = t.at("id").string(); texture.path = t.at("path").string();
    texture.width = integer(t.at("width")); texture.height = integer(t.at("height"));
    check(texture.width > 0 && texture.height > 0, "Texture dimensions must be positive");
    texture.color_space = enumeration<ColorSpace>(t.at("colorSpace"), {"srgb", "linear"});
    texture.alpha_mode = enumeration<AlphaMode>(t.at("alphaMode"), {"straight", "premultiplied"});
    texture.min_filter = enumeration<Filter>(t.at("minFilter"), {"nearest", "linear"});
    texture.mag_filter = enumeration<Filter>(t.at("magFilter"), {"nearest", "linear"});
    if (!t.at("mipmapFilter").null()) texture.mipmap_filter = enumeration<Filter>(t.at("mipmapFilter"), {"nearest", "linear"});
    texture.wrap_u = enumeration<Wrap>(t.at("wrapU"), {"clamp", "repeat", "mirror"});
    texture.wrap_v = enumeration<Wrap>(t.at("wrapV"), {"clamp", "repeat", "mirror"});
    asset.textures.push_back(std::move(texture));
  }
  std::vector<std::shared_ptr<const Geometry>> geometries;
  for (const auto& g : m.at("geometries").array()) {
    const auto& positions = buffer<double>(document, g.at("positions"));
    const auto& w = g.at("weights");
    if (w.null()) geometries.push_back(std::make_shared<Geometry>(positions));
    else {
      const auto& owners = buffer<std::uint32_t>(document, w.at("bones"));
      const auto& weights = buffer<double>(document, w.at("values"));
      const auto& starts = buffer<std::uint32_t>(document, w.at("starts"));
      check(!starts.empty() && starts.front() == 0 && starts.back() == owners.size(), "Invalid influence ranges");
      for (std::size_t i = 1; i < starts.size(); ++i) check(starts[i] > starts[i - 1], "Empty or reversed influence range");
      for (auto bone : owners) check(bone < bones.size(), "Invalid influence bone");
      geometries.push_back(std::make_shared<Geometry>(positions, owners, weights, starts));
    }
  }
  auto geometry = [&](const Value& value) { return geometries[index(value, geometries.size())]; };
  std::vector<std::shared_ptr<const Sequence>> sequences;
  for (const auto& s : m.at("sequences").array()) {
    auto sequence = std::make_shared<Sequence>();
    for (const auto& f : s.at("frames").array()) {
      SequenceFrame frame{index(f.at("texture"), texture_rows.size()), buffer<float>(document, f.at("uvs")), {}};
      if (!f.at("geometry").null()) frame.geometry = geometry(f.at("geometry"));
      sequence->frames.push_back(std::move(frame));
    }
    sequence->setup_index = index(s.at("setupIndex"), sequence->frames.size());
    sequences.push_back(std::move(sequence));
  }
  Appearance appearance;
  for (const auto& a : m.at("attachments").array()) {
    auto attachment = std::make_shared<Attachment>();
    attachment->name = a.at("name").string(); attachment->geometry = geometry(a.at("geometry"));
    const auto& type = a.at("type").string(); const auto count = attachment->geometry->vertex_count();
    if (type == "mesh") {
      MeshAttachment mesh;
      mesh.texture = index(a.at("texture"), texture_rows.size());
      mesh.uvs = buffer<float>(document, a.at("uvs")); mesh.indices = buffer<std::uint32_t>(document, a.at("indices"));
      check(mesh.uvs.size() == count * 2 && mesh.indices.size() % 3 == 0, "Invalid mesh layout");
      for (auto i : mesh.indices) check(i < count, "Invalid mesh triangle");
      mesh.color = tuple<4>(a.at("color"));
      const auto placement = tuple<2>(a.at("placement"));
      if (placement[0] != 0 || placement[1] != 0) mesh.placement = placement;
      if (!a.at("sequence").null()) {
        mesh.sequence = sequences[index(a.at("sequence"), sequences.size())];
        for (const auto& f : mesh.sequence->frames) check(f.uvs.size() == mesh.uvs.size() &&
          (!f.geometry || f.geometry->vertex_count() == count), "Sequence changes mesh topology");
      }
      attachment->content = std::move(mesh);
    } else if (type == "point") {
      check(count == 1, "Point must have one vertex"); attachment->content = PointAttachment{a.at("rotation").number()};
    } else if (type == "bounding") attachment->content = BoundingAttachment{};
    else if (type == "clipping") attachment->content = ClippingAttachment{optional_index(a.at("endSlot"), slot_rows.size()),
      a.at("convex").boolean(), a.at("inverse").boolean()};
    else if (type == "path") {
      PathAttachment path{a.at("closed").boolean(), a.at("constantSpeed").boolean(), numbers(a.at("lengths"))};
      check(count == 0 || (count >= (path.closed ? 3u : 4u) && (count - (path.closed ? 0 : 1)) % 3 == 0), "Invalid cubic path layout");
      check(path.constant_speed || path.lengths.size() >= count / 3, "Missing path lengths");
      attachment->content = std::move(path);
    } else throw std::invalid_argument("Unsupported attachment: " + type);
    appearance.attachments.push_back(std::move(attachment)); asset.attachment_ids.push_back(a.at("id").string());
  }
  for (const auto& s : slot_rows) {
    Slot slot;
    slot.name = s.at("name").string(); slot.bone = index(s.at("bone"), bones.size());
    slot.attachment = optional_index(s.at("attachment"), key_rows.size());
    slot.color = tuple<4>(s.at("color")); if (!s.at("dark").null()) slot.dark = tuple<3>(s.at("dark"));
    slot.blend = static_cast<BlendMode>(index(s.at("blend"), 4));
    appearance.slots.push_back(std::move(slot)); asset.slot_ids.push_back(s.at("id").string());
  }
  for (const auto& k : key_rows) appearance.keys.push_back({index(k.at("slot"), slot_rows.size()), k.at("name").string()});
  for (const auto& s : skin_rows) {
    appearance.skins.push_back({s.at("name").string(), bindings(s.at("bindings"), key_rows.size(), appearance.attachments.size()),
                               indices(s.at("bones"), bones.size()), indices(s.at("constraints"), constraint_rows.size())});
    asset.skin_ids.push_back(s.at("id").string());
  }
  appearance.default_bindings = bindings(m.at("defaultBindings"), key_rows.size(), appearance.attachments.size());
  int channels = static_cast<int>(bones.size() * 8 + slot_rows.size() * 8);
  for (const auto& c : constraint_rows) {
    const auto& type = c.at("type").string();
    channels += type == "slider" ? 2 : type == "path" ? 5 : type == "physics" ? 7 : 6;
  }
  const int slot_offset = channels - static_cast<int>(slot_rows.size() * 8);
  const auto curves_index = index(m.at("curves"), document.buffers.size());
  check(std::holds_alternative<std::vector<double>>(document.buffers[curves_index]), "Incorrect curve buffer type");
  auto curves = std::make_shared<const std::vector<double>>(std::get<std::vector<double>>(document.buffers[curves_index]));
  auto timeline = [&](const Value& value, int channel_count) {
    const auto& t = value.array(); check(t.size() == 5, "Invalid timeline descriptor");
    const int channel = index(t[0], channel_count), kind = index(t[1], 5), offset = index(t[2], curves->size() + 1);
    const int count = integer(t[3]), stride = integer(t[4]);
    if (kind == 4 && channel_count == channels) check(channel >= slot_offset && (channel - slot_offset) % 8 == 0, "Invalid attachment channel");
    Timeline out(channel, curves, offset, count, stride, static_cast<ChannelKind>(kind));
    for (int i = 1; i < count; ++i) check(out.time(i) > out.time(i - 1), "Invalid timeline times");
    return out;
  };
  std::vector<std::shared_ptr<const Animation>> animations;
  for (const auto& a : animation_rows) {
    std::vector<Timeline> timelines;
    for (const auto& t : a.at("timelines").array()) timelines.push_back(timeline(t, channels));
    AnimationOptions options; options.duration = a.at("duration").number();
    check(*options.duration >= 0, "Negative animation duration");
    for (const auto& d : a.at("deforms").array()) {
      auto g = geometry(d.at("geometry"));
      auto timing = timeline(d.at("timing"), std::max(channels, 1));
      const auto& frames = buffer<std::uint32_t>(document, d.at("frames"));
      std::vector<std::vector<double>> vertices;
      for (const auto& i : d.at("vertices").array()) {
        const auto& v = buffer<double>(document, i); check(v.size() == g->positions.size(), "Incorrect deform length"); vertices.push_back(v);
      }
      check(frames.size() == static_cast<std::size_t>(timing.size()), "Incorrect deform frame count");
      for (auto i : frames) check(i < vertices.size(), "Invalid deform frame");
      std::optional<DeformOffset> offset;
      if (!d.at("offset").null()) {
        const auto& o = d.at("offset"); const auto& direction = buffer<double>(document, o.at("direction"));
        check(direction.size() == g->positions.size(), "Incorrect deform offset length");
        offset = DeformOffset{timeline(o.at("timing"), std::max(channels, 1)), direction};
      }
      options.deforms.emplace_back(index(d.at("slot"), slot_rows.size()), std::move(g), std::move(timing), frames, std::move(vertices), std::move(offset));
    }
    for (const auto& s : a.at("sequences").array()) {
      std::vector<SequenceKey> keys;
      for (const auto& k : s.at("keys").array()) keys.push_back({k.at("time").number(), integer(k.at("index")),
        static_cast<SequenceMode>(index(k.at("mode"), 7)), k.at("delay").number()});
      options.sequences.emplace_back(index(s.at("slot"), slot_rows.size()), sequences[index(s.at("sequence"), sequences.size())], std::move(keys));
    }
    for (const auto& o : a.at("drawOrders").array()) {
      auto slots = indices(o.at("slots"), slot_rows.size()); auto sorted = slots; std::sort(sorted.begin(), sorted.end());
      check(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end(), "Duplicate draw order member");
      std::vector<DrawOrderKey> keys;
      for (const auto& k : o.at("keys").array()) {
        auto order = indices(k.at("order"), slot_rows.size()), permutation = order; std::sort(permutation.begin(), permutation.end());
        check(sorted == permutation, "Draw order is not a permutation");
        keys.push_back({k.at("time").number(), std::move(order)});
      }
      options.draw_orders.emplace_back(std::move(slots), static_cast<int>(slot_rows.size()), std::move(keys));
    }
    for (const auto& k : a.at("physicsResets").array()) {
      const int i = optional_index(k.at("constraint"), constraint_rows.size());
      check(i < 0 || constraint_rows[i].at("type").string() == "physics", "Reset targets non-physics constraint");
      options.physics_resets.push_back({k.at("time").number(), i});
    }
    if (const auto* skins = a.find("skins"))
      for (const auto& k : skins->array()) options.skins.push_back({k.at("time").number(), optional_index(k.at("skin"), skin_rows.size())});
    for (const auto& e : a.at("events").array()) {
      EventKey key; key.time = e.at("time").number(); key.name = e.at("name").string(); key.integer = integer(e.at("integer"));
      key.number = e.at("number").number(); key.text = e.at("text").string();
      if (!e.at("audio").null()) key.audio = e.at("audio").string();
      key.volume = e.at("volume").number(); key.balance = e.at("balance").number();
      options.events.push_back(std::move(key));
    }
    animations.push_back(std::make_shared<Animation>(a.at("name").string(), std::move(timelines), std::move(options)));
    asset.animation_ids.push_back(a.at("id").string());
  }
  std::vector<Constraint> constraints;
  for (const auto& c : constraint_rows) {
    Constraint constraint{c.at("name").string(), c.at("skinRequired").boolean(), Ik{}};
    const auto& type = c.at("type").string();
    if (type == "ik") {
      Ik ik;
      ik.bones = indices(c.at("bones"), bones.size()); ik.target = index(c.at("target"), bones.size());
      check(!ik.bones.empty(), "Empty IK chain");
      for (std::size_t i = 1; i < ik.bones.size(); ++i) check(bones[ik.bones[i]].parent == ik.bones[i - 1], "Disconnected IK chain");
      ik.mix = c.at("mix").number(); ik.bend = c.at("bend").number(); ik.softness = c.at("softness").number();
      ik.compress = c.at("compress").boolean(); ik.stretch = c.at("stretch").boolean(); ik.scale_y = static_cast<ScaleYMode>(index(c.at("scaleY"), 3));
      constraint.content = std::move(ik);
    } else if (type == "transform") {
      Transform transform;
      transform.bones = indices(c.at("bones"), bones.size()); transform.source = index(c.at("source"), bones.size());
      transform.local_source = c.at("localSource").boolean(); transform.local_target = c.at("localTarget").boolean();
      transform.additive = c.at("additive").boolean(); transform.mix = tuple<6>(c.at("mix")); transform.offsets = tuple<6>(c.at("offsets"));
      transform.mappings.clear();
      for (const auto& p : c.at("mappings").array()) {
        PropertyMapping map{static_cast<TransformProperty>(index(p.at("from"), 6)), static_cast<TransformProperty>(index(p.at("to"), 6)),
          p.at("fromOffset").number(), p.at("offset").number(), p.at("scale").number(), {}};
        if (!p.at("limit").null()) map.limit = p.at("limit").number();
        transform.mappings.push_back(map);
      }
      constraint.content = std::move(transform);
    } else if (type == "path") {
      Path path;
      path.slot = index(c.at("slot"), slot_rows.size()); path.bones = indices(c.at("bones"), bones.size());
      path.position_mode = static_cast<PathPosition>(index(c.at("positionMode"), 2));
      path.spacing_mode = static_cast<PathSpacing>(index(c.at("spacingMode"), 4)); path.rotate_mode = static_cast<PathRotate>(index(c.at("rotateMode"), 3));
      path.position = c.at("position").number(); path.spacing = c.at("spacing").number(); path.mix_rotate = c.at("mixRotate").number();
      path.mix_x = c.at("mixX").number(); path.mix_y = c.at("mixY").number(); path.offset_rotation = c.at("offsetRotation").number();
      constraint.content = std::move(path);
    } else if (type == "physics") {
      Physics physics; physics.bone = index(c.at("bone"), bones.size());
      physics.x = c.at("x").number(); physics.y = c.at("y").number(); physics.rotate = c.at("rotate").number();
      physics.shear_x = c.at("shearX").number(); physics.scale_x = c.at("scaleX").number();
      physics.scale_y = static_cast<ScaleYMode>(index(c.at("scaleY"), 3)); physics.step = c.at("step").number();
      check(physics.step > 0, "Physics step must be positive");
      physics.limit = c.at("limit").number(); physics.inertia = c.at("inertia").number(); physics.strength = c.at("strength").number();
      physics.damping = c.at("damping").number(); physics.mass_inverse = c.at("massInverse").number();
      physics.wind = c.at("wind").number(); physics.gravity = c.at("gravity").number(); physics.mix = c.at("mix").number();
      constraint.content = physics;
    } else if (type == "slider") {
      Slider slider; slider.animation = animations[index(c.at("animation"), animations.size())];
      slider.time = c.at("time").number(); slider.mix = c.at("mix").number(); slider.additive = c.at("additive").boolean(); slider.loop = c.at("looped").boolean();
      if (!c.at("source").null()) {
        const auto& s = c.at("source");
        slider.source = SliderSource{index(s.at("bone"), bones.size()), static_cast<TransformProperty>(index(s.at("property"), 6)), s.at("local").boolean(),
          s.at("fromOffset").number(), s.at("offset").number(), s.at("scale").number()};
      }
      constraint.content = std::move(slider);
    } else throw std::invalid_argument("Unsupported constraint: " + type);
    constraints.push_back(std::move(constraint)); asset.constraint_ids.push_back(c.at("id").string());
  }
  asset.data = std::make_shared<SkeletonData>(std::move(bones), std::move(animations), std::move(constraints),
                                             std::move(appearance), m.at("referenceScale").number());
  return asset;
}

}
RuntimeAsset load(std::string_view json) { return compile(format::read_document(json)); }
RuntimeAsset load(const std::uint8_t* bytes, std::size_t size) { return compile(format::read_document(bytes, size)); }
}
