#pragma once

#include <cane/constraints.hpp>
#include <cane/math.hpp>
#include <unordered_map>

namespace cane {

struct Bone {
  std::string name;
  int parent = -1;
  double length = 0;
  LocalPose setup{0, 0, 0, 1, 1, 0, 0, 0};
  bool skin_required = false;
};
// Construct once and share as const. Only lookup uses names; evaluation uses these indexed tables.
class SkeletonData {
public:
  std::vector<int> parents, constraint_offsets, schedule, slider_slots;
  std::vector<std::uint8_t> skin_required;
  std::vector<double> lengths, setup;
  std::unordered_map<std::string, int> bone_names, animation_names;
  std::vector<std::shared_ptr<const Animation>> animations;
  std::vector<Constraint> constraints;
  Appearance appearance;
  int slot_offset = 0;
  bool slider_order = false;
  double reference_scale;
  SkeletonData(std::vector<Bone> bones, std::vector<std::shared_ptr<const Animation>> animations = {},
               std::vector<Constraint> constraints = {}, Appearance appearance = {}, double reference_scale = 100);
};

}
