#pragma once

#include <cane/data.hpp>
#include <cane/physics.hpp>

namespace cane {

struct SliderState;
class PathState;

// Instances share immutable data; all pose, constraint and frame storage is instance-owned.
class Skeleton {
public:
  const std::shared_ptr<const SkeletonData> data;
  std::vector<double> pose, world, ik_pose;
  std::array<double, 2> wind{1, 0}, gravity{0, -1};
  std::array<double, 4> tint{1, 1, 1, 1};
  AttachmentFrame frame;
  std::vector<std::uint8_t> active_bones, active_constraints;
  double x = 0, y = 0, scale_x = 1, scale_y = 1;

  explicit Skeleton(std::shared_ptr<const SkeletonData> data);
  ~Skeleton();
  void setup_pose();
  void set_skins(std::vector<Skin> skins);
  int animation_skin() const { return skin_override_; }
  void set_animation_skin(int skin); // -2: host skins; -1: default; otherwise shared skin index.
  int add_attachment(std::shared_ptr<const Attachment> attachment);
  void update_world(double delta = 0);
  void update_world(double delta, PhysicsMode mode);
  void update_geometry();
  double* working() { return data->constraints.empty() ? pose.data() : working_.data(); }
  const double* working() const { return data->constraints.empty() ? pose.data() : working_.data(); }
  const double* applied();
  void update_bone(int bone);
  void invalidate_local(int bone) { dirty_local_[bone] = 1; }
  void ensure_local(int bone);
  void sync_bone(int bone);
  PhysicsState* physics(int constraint);
  std::optional<std::array<double, 6>> matched_transform_offsets(int constraint);
  struct SliderSample { std::optional<double> source; double time; };
  std::optional<SliderSample> slider_sample(int constraint) const;
  const std::vector<double>* path_points(int constraint);
  bool path_sample_at(int constraint, double position, std::array<double, 3>& out) const;
  std::optional<std::pair<double, bool>> path_extent(int constraint) const;
  Point local_to_world(int bone, double x, double y) const;
  std::optional<Point> world_to_local(int bone, double x, double y) const;
  void attachment_vertices(int slot, int attachment, const double* deform, std::vector<float>& out) const;
  std::optional<std::array<double, 3>> attachment_point(int slot, int attachment) const;
  std::optional<std::array<double, 3>> point(int slot) const;
  std::array<double, 4> slot_color(int slot) const;

private:
  std::vector<double> working_, local_bases_;
  std::vector<std::uint8_t> dirty_local_;
  std::vector<std::unique_ptr<SliderState>> sliders_;
  std::vector<std::unique_ptr<PathState>> paths_;
  std::vector<std::unique_ptr<PhysicsState>> physics_;
  std::vector<Skin> host_skins_;
  std::vector<int> schedule_;
  int skin_override_ = -2;
  void apply_skins(const std::vector<const Skin*>& skins);
  void rebuild_schedule();
  double point_rotation(int bone, double rotation) const;
};

}
