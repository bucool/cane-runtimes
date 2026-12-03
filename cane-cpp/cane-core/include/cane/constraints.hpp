#pragma once

#include <cane/animation.hpp>
#include <cane/attachments.hpp>
#include <optional>

namespace cane {

enum class ScaleYMode { unchanged, aspect, area };
enum class TransformProperty { rotation, x, y, scale_x, scale_y, shear_y };
enum class PathPosition { fixed, percent };
enum class PathSpacing { length, fixed, percent, proportional };
enum class PathRotate { tangent, chain, chain_scale };
struct Ik {
  std::vector<int> bones;
  int target = 0;
  double mix = 1, bend = 1, softness = 0;
  bool compress = false, stretch = false;
  ScaleYMode scale_y = ScaleYMode::unchanged;
};
struct PropertyMapping {
  TransformProperty from, to;
  double from_offset = 0, offset = 0, scale = 1;
  std::optional<double> limit;
};
struct Transform {
  int source = 0;
  std::vector<int> bones;
  bool local_source = false, local_target = false, additive = false;
  std::array<double, 6> offsets{}, mix{1, 1, 1, 1, 1, 1};
  std::vector<PropertyMapping> mappings{
    {TransformProperty::rotation, TransformProperty::rotation}, {TransformProperty::x, TransformProperty::x},
    {TransformProperty::y, TransformProperty::y}, {TransformProperty::scale_x, TransformProperty::scale_x},
    {TransformProperty::scale_y, TransformProperty::scale_y}, {TransformProperty::shear_y, TransformProperty::shear_y}};
};
struct SliderSource {
  int bone = 0;
  TransformProperty property = TransformProperty::rotation;
  bool local = false;
  double from_offset = 0, offset = 0, scale = 1;
};
struct Slider {
  std::shared_ptr<const Animation> animation;
  double time = 0, mix = 1;
  bool additive = false, loop = false;
  std::optional<SliderSource> source;
};
struct Path {
  int slot = 0;
  std::vector<int> bones;
  PathPosition position_mode = PathPosition::fixed;
  PathSpacing spacing_mode = PathSpacing::length;
  PathRotate rotate_mode = PathRotate::tangent;
  double position = 0, spacing = 0, mix_rotate = 1, mix_x = 1, mix_y = 1, offset_rotation = 0;
};
struct Physics {
  int bone = 0;
  double x = 0, y = 0, rotate = 0, shear_x = 0, scale_x = 0;
  ScaleYMode scale_y = ScaleYMode::unchanged;
  double step = 1.0 / 60, limit = 5000;
  double inertia = .5, strength = 100, damping = .85, mass_inverse = 1, wind = 0, gravity = 0, mix = 1;
};
struct Constraint {
  std::string name;
  bool skin_required = false;
  std::variant<Ik, Transform, Slider, Path, Physics> content;
};
// Nonnegative steps update bones. ~index runs a constraint; ~(count + bone) resolves its local pose.
std::vector<int> constraint_schedule(const std::vector<int>& parents, const std::vector<Constraint>& constraints,
                                    const Appearance& appearance, const std::vector<std::shared_ptr<const Attachment>>& attachments);
std::vector<int> constraint_targets(const Constraint& constraint, std::size_t bone_count);
int constraint_channels(const Constraint& constraint);

}
