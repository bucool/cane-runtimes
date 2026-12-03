#include <cane/math.hpp>
#include <algorithm>
#include <cmath>

namespace cane {

// Scaled Pythagorean length keeps the same arithmetic across native C libraries.
double hypot(double x, double y) {
  if (!std::isfinite(x) || !std::isfinite(y)) return std::hypot(x, y);
  x = std::abs(x); y = std::abs(y);
  if (x < y) std::swap(x, y);
  if (x == 0) return 0;
  const double ratio = y / x;
  return std::sqrt(1 + ratio * ratio) * x;
}

double wrap_angle(double value) { return value - 360 * std::floor((value + 180) / 360); }

Point local_to_world(const double* world, int bone, double x, double y) {
  const auto* m = world + bone * 6;
  return {m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]};
}

std::optional<Point> world_to_local(const double* world, int bone, double x, double y) {
  const auto* m = world + bone * 6;
  const double det = m[0] * m[3] - m[1] * m[2];
  if (det == 0) return std::nullopt;
  x -= m[4]; y -= m[5];
  return Point{(m[3] * x - m[2] * y) / det, (m[0] * y - m[1] * x) / det};
}

std::optional<LocalPose> bone_local_for_world(const Matrix* parent, const Matrix& world, const LocalPose& reference) {
  if (parent && (*parent)[0] * (*parent)[3] - (*parent)[1] * (*parent)[2] == 0) return std::nullopt;
  std::array<double, 12> matrices{};
  std::copy(world.begin(), world.end(), matrices.begin());
  if (parent) std::copy(parent->begin(), parent->end(), matrices.begin() + 6);
  auto local = reference;
  sync_bone(0, parent ? 1 : -1, local.data(), matrices.data());
  return local;
}

void update_bone(int bone, int parent, const double* pose, double* world, double* bases,
                 double scale_x, double scale_y, double x, double y) {
  const auto* p = pose + bone * 8;
  auto* w = world + bone * 6;
  auto* cache = bases + bone * 9;
  const double rotation = p[2] * deg, sx = p[3], sy = p[4], shear_x = p[5] * deg, shear_y = p[6] * deg;
  const int mode = static_cast<int>(p[7]);
  double a = 0, b = 0, c = 0, d = 0;
  if (parent < 0 || mode < 3) {
    if (cache[0] != rotation || cache[1] != sx || cache[2] != sy || cache[3] != shear_x || cache[4] != shear_y) {
      const double ax = rotation + shear_x, ay = rotation + pi / 2 + shear_y;
      cache[0] = rotation; cache[1] = sx; cache[2] = sy; cache[3] = shear_x; cache[4] = shear_y;
      const double cosine = std::cos(ax), sine = std::sin(ax);
      cache[5] = cosine * sx; cache[6] = sine * sx;
      cache[7] = (shear_x == shear_y ? -sine : std::cos(ay)) * sy;
      cache[8] = (shear_x == shear_y ? cosine : std::sin(ay)) * sy;
    }
    a = cache[5]; b = cache[6]; c = cache[7]; d = cache[8];
  }
  if (parent < 0) {
    w[0] = a * scale_x; w[1] = b * scale_y; w[2] = c * scale_x; w[3] = d * scale_y;
    w[4] = p[0] * scale_x + x; w[5] = p[1] * scale_y + y;
    return;
  }
  const auto* q = world + parent * 6;
  double pa = q[0], pb = q[1], pc = q[2], pd = q[3];
  w[4] = pa * p[0] + pc * p[1] + q[4]; w[5] = pb * p[0] + pd * p[1] + q[5];
  if (mode == 0) {
    w[0] = pa * a + pc * b; w[1] = pb * a + pd * b;
    w[2] = pa * c + pc * d; w[3] = pb * c + pd * d;
    return;
  }
  if (mode != 1) {
    pa = scale_x == 0 ? 0 : pa / scale_x; pc = scale_x == 0 ? 0 : pc / scale_x;
    pb = scale_y == 0 ? 0 : pb / scale_y; pd = scale_y == 0 ? 0 : pd / scale_y;
    if (mode == 2) {
      const double length = cane::hypot(pa, pb);
      double h00 = 0, h01 = 0, h11 = cane::hypot(pc, pd);
      if (length != 0) {
        const double ux = pa / length, uy = pb / length, height = std::abs(pa * pd - pb * pc) / length;
        h00 = length * ux * ux + height * uy * uy;
        h01 = (length - height) * ux * uy;
        h11 = length * uy * uy + height * ux * ux;
      }
      const double na = h00 * a + h01 * b, nc = h00 * c + h01 * d;
      b = h01 * a + h11 * b; d = h01 * c + h11 * d; a = na; c = nc;
    } else {
      const double cr = std::cos(rotation), sr = std::sin(rotation);
      double ux = pa * cr + pc * sr, uy = pb * cr + pd * sr;
      const double length = cane::hypot(ux, uy);
      if (length != 0) { ux /= length; uy /= length; }
      const int sign = mode == 3 && pa * pd - pb * pc < 0 ? -1 : 1;
      const double vx = -uy * sign, vy = ux * sign;
      a = (ux * std::cos(shear_x) + vx * std::sin(shear_x)) * sx;
      b = (uy * std::cos(shear_x) + vy * std::sin(shear_x)) * sx;
      c = (-ux * std::sin(shear_y) + vx * std::cos(shear_y)) * sy;
      d = (-uy * std::sin(shear_y) + vy * std::cos(shear_y)) * sy;
    }
  }
  w[0] = a * scale_x; w[1] = b * scale_y; w[2] = c * scale_x; w[3] = d * scale_y;
}

void sync_bone(int bone, int parent, double* pose, const double* world,
               double scale_x, double scale_y, double x, double y) {
  if (scale_x == 0 || scale_y == 0) return;
  auto* p = pose + bone * 8;
  const auto* w = world + bone * 6;
  const auto* q = parent < 0 ? nullptr : world + parent * 6;
  const int mode = static_cast<int>(p[7]), sx = p[3] < 0 ? -1 : 1, sy = p[4] < 0 ? -1 : 1;
  double a = w[0], b = w[1], c = w[2], d = w[3];
  if (parent >= 0 && mode == 0) {
    const double pa = q[0], pb = q[1], pc = q[2], pd = q[3], det = pa * pd - pb * pc;
    if (det == 0) return;
    const double dx = w[4] - q[4], dy = w[5] - q[5];
    p[0] = (pd * dx - pc * dy) / det; p[1] = (pa * dy - pb * dx) / det;
    const double na = (pd * a - pc * b) / det, nc = (pd * c - pc * d) / det;
    b = (pa * b - pb * a) / det; d = (pa * d - pb * c) / det; a = na; c = nc;
  } else {
    a /= scale_x; b /= scale_y; c /= scale_x; d /= scale_y;
    double pa = 1, pb = 0, pc = 0, pd = 1;
    if (parent < 0) { p[0] = (w[4] - x) / scale_x; p[1] = (w[5] - y) / scale_y; }
    else {
      pa = q[0] / scale_x; pb = q[1] / scale_y; pc = q[2] / scale_x; pd = q[3] / scale_y;
      const double det = pa * pd - pb * pc;
      if (det == 0) return;
      const double dx = (w[4] - q[4]) / scale_x, dy = (w[5] - q[5]) / scale_y;
      p[0] = (pd * dx - pc * dy) / det; p[1] = (pa * dy - pb * dx) / det;
    }
    if (parent >= 0 && mode >= 3) {
      const double det = pa * pd - pb * pc;
      if (det == 0) return;
      const int handed = mode == 3 && det < 0 ? -1 : 1;
      const double ax = std::atan2(b * sx, a * sx), direction = ax - handed * p[5] * deg;
      const double ux = std::cos(direction), uy = std::sin(direction);
      p[2] = std::atan2((pa * uy - pb * ux) / det, (pd * ux - pc * uy) / det) * rad;
      p[3] = cane::hypot(a, b) * sx; p[4] = cane::hypot(c, d) * sy;
      p[6] = wrap_angle(handed * (std::atan2(d * sy, c * sy) - direction) * rad - 90);
      return;
    }
    if (parent >= 0 && mode != 1) {
      if (mode == 2) {
        const double length = cane::hypot(pa, pb);
        if (length == 0) return;
        const double ux = pa / length, uy = pb / length, height = std::abs(pa * pd - pb * pc) / length;
        pa = length * ux * ux + height * uy * uy; pc = pb = (length - height) * ux * uy;
        pd = length * uy * uy + height * ux * ux;
      }
      const double det = pa * pd - pb * pc;
      if (det == 0) return;
      const double na = (pd * a - pc * b) / det, nc = (pd * c - pc * d) / det;
      b = (pa * b - pb * a) / det; d = (pa * d - pb * c) / det; a = na; c = nc;
    }
  }
  p[2] = std::atan2(b * sx, a * sx) * rad - p[5];
  p[3] = cane::hypot(a, b) * sx; p[4] = cane::hypot(c, d) * sy;
  p[6] = wrap_angle(std::atan2(d * sy, c * sy) * rad - p[2] - 90);
}

}
