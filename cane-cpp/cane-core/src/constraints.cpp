#include <cane/constraints.hpp>
#include <algorithm>
#include <type_traits>

namespace cane {

int constraint_channels(const Constraint& c) {
  return std::holds_alternative<Slider>(c.content) ? 2 : std::holds_alternative<Path>(c.content) ? 5 :
         std::holds_alternative<Physics>(c.content) ? 7 : 6;
}
std::vector<int> constraint_targets(const Constraint& constraint, std::size_t bone_count) {
  return std::visit([&](const auto& c) -> std::vector<int> {
    using T = std::decay_t<decltype(c)>;
    if constexpr (std::is_same_v<T, Slider>) {
      std::vector<int> targets;
      for (const auto& t : c.animation->timelines) if (t.channel < static_cast<int>(bone_count * 8)) {
        const int bone = t.channel / 8;
        if (std::find(targets.begin(), targets.end(), bone) == targets.end()) targets.push_back(bone);
      }
      return targets;
    } else if constexpr (std::is_same_v<T, Physics>) return {c.bone};
    else return c.bones;
  }, constraint.content);
}

std::vector<int> constraint_schedule(const std::vector<int>& parents, const std::vector<Constraint>& constraints,
                                    const Appearance& appearance, const std::vector<std::shared_ptr<const Attachment>>& attachments) {
  std::vector<std::uint8_t> ready(parents.size());
  std::vector<std::vector<int>> children(parents.size()), targets;
  std::vector<int> plan;
  for (std::size_t i = 0; i < parents.size(); ++i) if (parents[i] >= 0) children[parents[i]].push_back(static_cast<int>(i));
  for (const auto& c : constraints) targets.push_back(constraint_targets(c, parents.size()));
  auto ensure = [&](auto&& self, int bone) -> void {
    if (ready[bone]) return;
    if (parents[bone] >= 0) self(self, parents[bone]);
    plan.push_back(bone); ready[bone] = 1;
  };
  auto invalidate = [&](auto&& self, int bone) -> void {
    for (int child : children[bone]) { ready[child] = 0; self(self, child); }
  };
  for (std::size_t i = 0; i < constraints.size(); ++i) {
    const auto& content = constraints[i].content;
    const auto* slider = std::get_if<Slider>(&content);
    if (slider) { if (slider->source && !slider->source->local) ensure(ensure, slider->source->bone); }
    else {
      std::visit([&](const auto& c) {
        using T = std::decay_t<decltype(c)>;
        if constexpr (std::is_same_v<T, Path>) {
          ensure(ensure, appearance.slots[c.slot].bone);
          for (const auto& a : attachments) if (std::holds_alternative<PathAttachment>(a->content))
            for (auto bone : a->geometry->bones) ensure(ensure, static_cast<int>(bone));
        } else if constexpr (std::is_same_v<T, Ik>) ensure(ensure, c.target);
        else if constexpr (std::is_same_v<T, Transform>) ensure(ensure, c.source);
      }, content);
      for (int bone : targets[i]) ensure(ensure, bone);
    }
    plan.push_back(~static_cast<int>(i));
    for (int bone : targets[i]) invalidate(invalidate, bone);
    for (int bone : targets[i]) ready[bone] = slider ? 0 : 1;
  }
  for (std::size_t i = 0; i < parents.size(); ++i) ensure(ensure, static_cast<int>(i));

  std::vector<std::uint8_t> dirty(parents.size());
  std::vector<int> resolved;
  auto local = [&](int bone) {
    if (dirty[bone]) { resolved.push_back(~(static_cast<int>(constraints.size()) + bone)); dirty[bone] = 0; }
  };
  auto before_world = [&](int bone) { for (int child : children[bone]) local(child); };
  for (int step : plan) {
    if (step >= 0) { before_world(step); local(step); resolved.push_back(step); continue; }
    const auto& content = constraints[~step].content;
    const auto* slider = std::get_if<Slider>(&content);
    const auto* transform = std::get_if<Transform>(&content);
    const auto& affected = targets[~step];
    if (!slider) for (int bone : affected) before_world(bone);
    if (std::holds_alternative<Ik>(content) || slider || (transform && transform->local_target))
      for (int bone : affected) local(bone);
    if (transform && transform->local_source) local(transform->source);
    if (slider && slider->source && slider->source->local) local(slider->source->bone);
    resolved.push_back(step);
    if (std::holds_alternative<Path>(content) || std::holds_alternative<Physics>(content) || (transform && !transform->local_target))
      for (int bone : affected) dirty[bone] = 1;
  }
  return resolved;
}

}
