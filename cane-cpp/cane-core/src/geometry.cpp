#include <cane/geometry.hpp>
#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace cane {

Geometry::Geometry(std::vector<double> positions, std::vector<std::uint32_t> bones,
                   std::vector<double> weights, std::vector<std::uint32_t> starts)
    : positions(std::move(positions)), bones(std::move(bones)), weights(std::move(weights)), starts(std::move(starts)) {
  if (this->positions.size() % 2 || this->bones.size() != this->weights.size() ||
      (this->starts.empty() ? !this->bones.empty() :
       this->starts.front() != 0 || this->starts.back() != this->bones.size() ||
       this->positions.size() != this->bones.size() * 2 || !std::is_sorted(this->starts.begin(), this->starts.end())))
    throw std::invalid_argument("Invalid geometry influence layout");
  if (this->starts.empty()) return;
  bool rigid = !this->bones.empty() && this->bones.size() == vertex_count();
  for (std::size_t i = 0; i < vertex_count(); ++i) {
    const auto first = this->starts[i], count = this->starts[i + 1] - first;
    influences_ = std::max(influences_, static_cast<int>(count));
    rigid = rigid && count == 1 && this->bones[first] == this->bones.front() && this->weights[first] == 1;
    const int a = count > 0 && count <= 2 ? static_cast<int>(this->bones[first] * 6) : -1;
    const int b = count == 2 ? static_cast<int>(this->bones[first + 1] * 6) : -1;
    if (!runs_.empty() && runs_.back().a == a && runs_.back().b == b) runs_.back().end = i + 1;
    else runs_.push_back({i + 1, a, b});
  }
  if (rigid) { rigid_bone_ = static_cast<int>(this->bones.front()); runs_.clear(); }
}

template<class T> void Geometry::write(const double* world, int slot_bone, const double* deform, T* out) const {
  if (starts.empty() || rigid_bone_ >= 0) {
    const auto* m = world + (rigid_bone_ < 0 ? slot_bone : rigid_bone_) * 6;
    const double a = m[0], b = m[1], c = m[2], d = m[3], tx = m[4], ty = m[5];
    for (std::size_t i = 0; i < positions.size(); i += 2) {
      const double x = positions[i] + (deform ? deform[i] : 0), y = positions[i + 1] + (deform ? deform[i + 1] : 0);
      out[i] = static_cast<T>(a * x + c * y + tx); out[i + 1] = static_cast<T>(b * x + d * y + ty);
    }
    return;
  }
  auto general = [&](std::size_t vertex) {
    double x = 0, y = 0;
    for (auto j = starts[vertex]; j < starts[vertex + 1]; ++j) {
      const auto* m = world + bones[j] * 6;
      const double px = positions[j * 2] + (deform ? deform[j * 2] : 0);
      const double py = positions[j * 2 + 1] + (deform ? deform[j * 2 + 1] : 0);
      x += (m[0] * px + m[2] * py + m[4]) * weights[j];
      y += (m[1] * px + m[3] * py + m[5]) * weights[j];
    }
    out[vertex * 2] = static_cast<T>(x); out[vertex * 2 + 1] = static_cast<T>(y);
  };
  if (deform) { for (std::size_t v = 0; v < vertex_count(); ++v) general(v); return; }
  std::size_t vertex = 0;
  for (const auto& run : runs_) {
    if (run.a < 0) { for (; vertex < run.end; ++vertex) general(vertex); continue; }
    const auto* m = world + run.a;
    const double a = m[0], b = m[1], c = m[2], d = m[3], tx = m[4], ty = m[5];
    auto j = starts[vertex];
    if (run.b < 0) {
      for (; vertex < run.end; ++vertex, ++j) {
        const double px = positions[j * 2], py = positions[j * 2 + 1], w = weights[j];
        out[vertex * 2] = static_cast<T>(0.0 + (a * px + c * py + tx) * w);
        out[vertex * 2 + 1] = static_cast<T>(0.0 + (b * px + d * py + ty) * w);
      }
    } else {
      m = world + run.b;
      const double e = m[0], f = m[1], g = m[2], h = m[3], ux = m[4], uy = m[5];
      for (; vertex < run.end; ++vertex, j += 2) {
        const double px = positions[j * 2], py = positions[j * 2 + 1], qx = positions[j * 2 + 2], qy = positions[j * 2 + 3];
        const double w = weights[j], z = weights[j + 1];
        out[vertex * 2] = static_cast<T>(0.0 + (a * px + c * py + tx) * w + (e * qx + g * qy + ux) * z);
        out[vertex * 2 + 1] = static_cast<T>(0.0 + (b * px + d * py + ty) * w + (f * qx + h * qy + uy) * z);
      }
    }
  }
}

void Geometry::write_world(const double* world, int bone, const double* deform, float* out) const { write(world, bone, deform, out); }
void Geometry::write_world(const double* world, int bone, const double* deform, double* out) const { write(world, bone, deform, out); }

std::optional<Bounds> bounds(const float* vertices, std::size_t count) {
  if (!count) return std::nullopt;
  const double inf = std::numeric_limits<double>::infinity();
  Bounds out{inf, inf, -inf, -inf};
  for (std::size_t i = 0; i < count * 2; i += 2) {
    out[0] = std::min(out[0], static_cast<double>(vertices[i])); out[2] = std::max(out[2], static_cast<double>(vertices[i]));
    out[1] = std::min(out[1], static_cast<double>(vertices[i + 1])); out[3] = std::max(out[3], static_cast<double>(vertices[i + 1]));
  }
  return out;
}

bool contains_point(const float* vertices, std::size_t count, double x, double y) {
  if (!count) return false;
  bool inside = false;
  for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
    const double ax = vertices[j * 2], ay = vertices[j * 2 + 1], bx = vertices[i * 2], by = vertices[i * 2 + 1];
    const double cross = (x - ax) * (by - ay) - (y - ay) * (bx - ax);
    if (cross == 0 && x >= std::min(ax, bx) && x <= std::max(ax, bx) && y >= std::min(ay, by) && y <= std::max(ay, by)) return true;
    if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) inside = !inside;
  }
  return inside;
}

std::optional<double> segment_intersection(double ax, double ay, double bx, double by,
                                            double cx, double cy, double dx, double dy) {
  const double rx = bx - ax, ry = by - ay, sx = dx - cx, sy = dy - cy, qx = cx - ax, qy = cy - ay, det = rx * sy - ry * sx;
  if (det != 0) {
    const double t = (qx * sy - qy * sx) / det, u = (qx * ry - qy * rx) / det;
    if (t >= 0 && t <= 1 && u >= 0 && u <= 1) return t;
    return std::nullopt;
  }
  if (qx * ry - qy * rx != 0) return std::nullopt;
  const double length = rx * rx + ry * ry;
  if (length == 0) {
    if ((ax - cx) * sy - (ay - cy) * sx == 0 && ax >= std::min(cx, dx) && ax <= std::max(cx, dx) && ay >= std::min(cy, dy) && ay <= std::max(cy, dy)) return 0;
    return std::nullopt;
  }
  const double t = (qx * rx + qy * ry) / length, u = ((dx - ax) * rx + (dy - ay) * ry) / length;
  if (std::max(t, u) < 0 || std::min(t, u) > 1) return std::nullopt;
  return std::max(0.0, std::min(t, u));
}

}
