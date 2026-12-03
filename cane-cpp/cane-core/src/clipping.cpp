#include <cane/geometry.hpp>
#include <algorithm>
#include <numeric>

namespace cane {

static double cross(double ax, double ay, double bx, double by, double cx, double cy) {
  return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

double Clipper::turn(std::size_t a, std::size_t b, std::size_t c) const {
  const auto& p = polygon_;
  return cross(p[a * 2], p[a * 2 + 1], p[b * 2], p[b * 2 + 1], p[c * 2], p[c * 2 + 1]) * orientation_;
}

void Clipper::hull() {
  remaining_.resize(polygon_.size() / 2);
  std::iota(remaining_.begin(), remaining_.end(), 0);
  std::sort(remaining_.begin(), remaining_.end(), [&](auto a, auto b) {
    return polygon_[a * 2] < polygon_[b * 2] || (polygon_[a * 2] == polygon_[b * 2] && polygon_[a * 2 + 1] < polygon_[b * 2 + 1]);
  });
  hull_order_.clear();
  for (int pass = 0; pass < 2; ++pass) {
    const auto start = hull_order_.size();
    for (std::size_t i = 0; i < remaining_.size(); ++i) {
      const auto c = remaining_[pass ? remaining_.size() - i - 1 : i];
      while (hull_order_.size() >= start + 2) {
        const auto a = hull_order_[hull_order_.size() - 2], b = hull_order_.back();
        if (cross(polygon_[a * 2], polygon_[a * 2 + 1], polygon_[b * 2], polygon_[b * 2 + 1], polygon_[c * 2], polygon_[c * 2 + 1]) > 0) break;
        hull_order_.pop_back();
      }
      hull_order_.push_back(c);
    }
    if (hull_order_.size() > start) hull_order_.pop_back();
  }
  hull_points_.clear();
  for (auto i : hull_order_) { hull_points_.push_back(polygon_[i * 2]); hull_points_.push_back(polygon_[i * 2 + 1]); }
  polygon_.swap(hull_points_);
}

void Clipper::start(const float* polygon, std::size_t count, int end, bool force_convex, bool inverse) {
  if (active) return;
  active = true; end_slot = end; inverse_ = inverse;
  polygon_.resize(count * 2);
  for (std::size_t i = 0; i < count * 2; ++i) polygon_[i] = polygon[i];
  if (force_convex || inverse) hull();
  triangles_.clear(); remaining_.clear(); convex_ = false;
  count = polygon_.size() / 2;
  if (count < 3) return;
  double area = 0;
  const auto& p = polygon_;
  for (std::size_t i = 1; i + 1 < count; ++i) area += cross(p[0], p[1], p[i * 2], p[i * 2 + 1], p[i * 2 + 2], p[i * 2 + 3]);
  if (area == 0) return;
  orientation_ = area > 0 ? 1 : -1; convex_ = true;
  for (std::size_t i = 0; i < count; ++i) {
    if (turn((i + count - 1) % count, i, (i + 1) % count) < 0) convex_ = false;
    remaining_.push_back(i);
  }
  if (convex_) return;
  while (remaining_.size() > 2) {
    bool found = false;
    for (std::size_t i = 0; i < remaining_.size(); ++i) {
      const auto a = remaining_[(i + remaining_.size() - 1) % remaining_.size()], b = remaining_[i], c = remaining_[(i + 1) % remaining_.size()];
      const double direction = turn(a, b, c);
      if (direction < 0) continue;
      bool occupied = false;
      if (direction > 0) for (auto point : remaining_) {
        if (point != a && point != b && point != c && turn(a, b, point) >= 0 && turn(b, c, point) >= 0 && turn(c, a, point) >= 0) { occupied = true; break; }
      }
      if (occupied) continue;
      if (direction > 0) triangles_.insert(triangles_.end(), {a, b, c});
      remaining_.erase(remaining_.begin() + i); found = true; break;
    }
    if (!found) break;
  }
}

void Clipper::clip(const float* vertices, const float* uvs, const std::uint32_t* indices, std::size_t index_count, MeshBuffer& out) {
  out.clear();
  const auto pieces = inverse_ || convex_ ? 1 : triangles_.size() / 3;
  const auto& p = polygon_;
  for (std::size_t t = 0; t < index_count; t += 3) for (std::size_t piece = 0; piece < pieces; ++piece) {
    a_.clear();
    for (int i = 0; i < 3; ++i) {
      const auto v = indices[t + i] * 2;
      a_.insert(a_.end(), {vertices[v], vertices[v + 1], uvs[v], uvs[v + 1]});
    }
    if (inverse_ && !convex_) { append(out, a_); continue; }
    const auto edges = convex_ ? p.size() / 2 : 3;
    for (std::size_t edge = 0; edge < edges && !a_.empty(); ++edge) {
      const auto ia = convex_ ? edge : triangles_[piece * 3 + edge];
      const auto ib = convex_ ? (edge + 1) % edges : triangles_[piece * 3 + (edge + 1) % 3];
      const double ax = p[ia * 2], ay = p[ia * 2 + 1], bx = p[ib * 2], by = p[ib * 2 + 1];
      b_.clear(); outside_.clear();
      auto previous = a_.size() - 4;
      double distance = cross(ax, ay, bx, by, a_[previous], a_[previous + 1]) * orientation_;
      for (std::size_t current = 0; current < a_.size(); current += 4) {
        const double next = cross(ax, ay, bx, by, a_[current], a_[current + 1]) * orientation_;
        if ((distance >= 0) != (next >= 0)) {
          const double alpha = distance / (distance - next);
          for (int k = 0; k < 4; ++k) {
            const double value = a_[previous + k] + (a_[current + k] - a_[previous + k]) * alpha;
            b_.push_back(value); if (inverse_) outside_.push_back(value);
          }
        }
        if (next >= 0) b_.insert(b_.end(), a_.begin() + current, a_.begin() + current + 4);
        else if (inverse_) outside_.insert(outside_.end(), a_.begin() + current, a_.begin() + current + 4);
        previous = current; distance = next;
      }
      if (inverse_) append(out, outside_);
      a_.swap(b_);
    }
    if (!inverse_) append(out, a_);
  }
}

void Clipper::append(MeshBuffer& out, const std::vector<double>& polygon) {
  const auto count = polygon.size() / 4, base = out.vertices.size() / 2;
  if (count < 3) return;
  for (std::size_t i = 0; i < count; ++i) {
    out.vertices.push_back(static_cast<float>(polygon[i * 4])); out.vertices.push_back(static_cast<float>(polygon[i * 4 + 1]));
    out.uvs.push_back(static_cast<float>(polygon[i * 4 + 2])); out.uvs.push_back(static_cast<float>(polygon[i * 4 + 3]));
  }
  for (std::size_t i = 1; i + 1 < count; ++i) {
    if (cross(polygon[0], polygon[1], polygon[i * 4], polygon[i * 4 + 1], polygon[i * 4 + 4], polygon[i * 4 + 5]) == 0) continue;
    out.indices.insert(out.indices.end(), {static_cast<std::uint32_t>(base), static_cast<std::uint32_t>(base + i), static_cast<std::uint32_t>(base + i + 1)});
  }
}

}
