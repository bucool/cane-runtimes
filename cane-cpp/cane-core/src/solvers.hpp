#pragma once

#include <cane/skeleton.hpp>

namespace cane {

struct SliderState {
  std::vector<int> cursors;
  std::optional<double> source_value;
  double time = 0;
  bool sampled = false;
  explicit SliderState(const Animation& animation)
    : cursors(animation.timelines.size() + animation.draw_orders.size() + animation.sequences.size() + animation.deforms.size()) {}
};
class PathState {
public:
  std::vector<double> world, targets, spaces;
  int point_count = 0;
  bool closed = false;
  double total = 0;
  explicit PathState(std::size_t bones) : targets((bones + 1) * 4), spaces(bones) {}
  void compile(const PathAttachment& path);
  void sample(double distance, double* out) const;
  void sample_point(double distance, std::array<double, 3>& out) const;
  const std::vector<double>& points();
private:
  std::vector<double> coefficients_, arcs_, lengths_, queried_;
  bool constant_ = true;
};
void solve_ik(Skeleton& s, const Ik& c, int offset);
void solve_transform(Skeleton& s, const Transform& c, int offset);
void solve_slider(Skeleton& s, const Slider& c, int offset, SliderState& state);
void solve_path(Skeleton& s, const Path& c, int offset, PathState& state);
void solve_physics(Skeleton& s, const Physics& c, int offset, PhysicsState& state, double delta, PhysicsMode mode);
double read_property(Skeleton& s, int bone, TransformProperty property, bool local);
std::optional<std::array<double, 6>> matched_transform_offsets(Skeleton& s, const Transform& c);

}
