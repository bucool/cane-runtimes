#pragma once

#include <cane/math.hpp>
#include <cstdint>
#include <vector>

namespace cane {

class Geometry {
public:
  const std::vector<double> positions;
  const std::vector<std::uint32_t> bones;
  const std::vector<double> weights;
  const std::vector<std::uint32_t> starts;

  Geometry(std::vector<double> positions, std::vector<std::uint32_t> bones = {},
           std::vector<double> weights = {}, std::vector<std::uint32_t> starts = {});
  std::size_t vertex_count() const { return starts.empty() ? positions.size() / 2 : starts.size() - 1; }
  int influences() const { return influences_; }
  void write_world(const double* world, int slot_bone, const double* deform, float* out) const;
  void write_world(const double* world, int slot_bone, const double* deform, double* out) const;

private:
  int rigid_bone_ = -1, influences_ = 1;
  struct Run { std::size_t end; int a, b; };
  std::vector<Run> runs_;
  template<class T> void write(const double* world, int bone, const double* deform, T* out) const;
};

using Bounds = std::array<double, 4>; // min x, min y, max x, max y
std::optional<Bounds> bounds(const float* vertices, std::size_t count);
bool contains_point(const float* vertices, std::size_t count, double x, double y);
std::optional<double> segment_intersection(double ax, double ay, double bx, double by,
                                            double cx, double cy, double dx, double dy);
struct SegmentHit { double time, x, y, normal_x, normal_y; };

struct MeshBuffer {
  std::vector<float> vertices, uvs;
  std::vector<std::uint32_t> indices;
  void clear() { vertices.clear(); uvs.clear(); indices.clear(); }
};

class Clipper {
public:
  bool active = false;
  int end_slot = -1;
  void start(const float* polygon, std::size_t count, int end_slot, bool force_convex = false, bool inverse = false);
  void finish(int slot) { if (slot == end_slot) active = false; }
  void clip(const float* vertices, const float* uvs, const std::uint32_t* indices, std::size_t index_count, MeshBuffer& out);
  const std::vector<double>& boundary() const { return polygon_; }
  std::size_t polygon_count() const { return convex_ ? 1 : triangles_.size() / 3; }

private:
  int orientation_ = 1;
  bool convex_ = true, inverse_ = false;
  std::vector<double> polygon_, hull_points_, a_, b_, outside_;
  std::vector<std::size_t> remaining_, triangles_, hull_order_;
  void hull();
  double turn(std::size_t a, std::size_t b, std::size_t c) const;
  static void append(MeshBuffer& out, const std::vector<double>& polygon);
};

}
