#include <cane/data.hpp>
#include <algorithm>
#include <type_traits>

namespace cane {

SkeletonData::SkeletonData(std::vector<Bone> bones, std::vector<std::shared_ptr<const Animation>> animations,
                           std::vector<Constraint> constraints, Appearance appearance, double reference_scale)
    : animations(std::move(animations)), constraints(std::move(constraints)), appearance(std::move(appearance)), reference_scale(reference_scale) {
  int channels = static_cast<int>(bones.size() * 8);
  for (auto& constraint : this->constraints) {
    if (auto* c = std::get_if<Transform>(&constraint.content)) std::sort(c->bones.begin(), c->bones.end());
    constraint_offsets.push_back(channels); channels += constraint_channels(constraint);
  }
  slot_offset = channels;
  for (const auto& constraint : this->constraints) if (const auto* c = std::get_if<Slider>(&constraint.content)) {
    auto add = [&](int slot) { if (std::find(slider_slots.begin(), slider_slots.end(), slot) == slider_slots.end()) slider_slots.push_back(slot); };
    for (const auto& t : c->animation->timelines) if (t.kind == ChannelKind::attachment) add((t.channel - channels) / 8);
    for (const auto& t : c->animation->deforms) add(t.slot);
    for (const auto& t : c->animation->sequences) add(t.slot);
    slider_order |= !c->animation->draw_orders.empty();
  }
  setup.resize(channels + this->appearance.slots.size() * 8);
  for (std::size_t i = 0; i < bones.size(); ++i) {
    const auto& b = bones[i];
    parents.push_back(b.parent); lengths.push_back(b.length); skin_required.push_back(b.skin_required);
    std::copy(b.setup.begin(), b.setup.end(), setup.begin() + i * 8);
    bone_names[b.name] = static_cast<int>(i);
  }
  for (std::size_t i = 0; i < this->animations.size(); ++i) animation_names[this->animations[i]->name] = static_cast<int>(i);
  for (std::size_t i = 0; i < this->constraints.size(); ++i) {
    auto* p = setup.data() + constraint_offsets[i];
    std::visit([&](const auto& c) {
      using T = std::decay_t<decltype(c)>;
      if constexpr (std::is_same_v<T, Ik>) {
        p[0] = c.mix; p[1] = c.bend; p[2] = c.softness; p[3] = c.compress; p[4] = c.stretch; p[5] = static_cast<int>(c.scale_y);
      } else if constexpr (std::is_same_v<T, Transform>) std::copy(c.mix.begin(), c.mix.end(), p);
      else if constexpr (std::is_same_v<T, Slider>) { p[0] = c.time; p[1] = c.mix; }
      else if constexpr (std::is_same_v<T, Path>) { p[0] = c.position; p[1] = c.spacing; p[2] = c.mix_rotate; p[3] = c.mix_x; p[4] = c.mix_y; }
      else { p[0] = c.inertia; p[1] = c.strength; p[2] = c.damping; p[3] = c.mass_inverse; p[4] = c.wind; p[5] = c.gravity; p[6] = c.mix; }
    }, this->constraints[i].content);
  }
  schedule = constraint_schedule(parents, this->constraints, this->appearance, this->appearance.attachments);
  for (std::size_t i = 0; i < this->appearance.slots.size(); ++i) {
    const auto& s = this->appearance.slots[i]; auto* p = setup.data() + channels + i * 8;
    p[0] = s.attachment;
    std::copy(s.color.begin(), s.color.end(), p + 1);
    if (s.dark) std::copy(s.dark->begin(), s.dark->end(), p + 5);
  }
}

}
