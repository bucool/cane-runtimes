#include "solvers.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace cane {
namespace {

constexpr int channels[]{2, 0, 1, 3, 4, 6};
double clamp(double value, double low, double high) { return std::max(low, std::min(high, value)); }
void read_transform(Skeleton& s, int bone, bool local, std::array<double, 6>& out) {
  if (local) {
    s.ensure_local(bone); const auto* p = s.working() + bone * 8;
    for (int i = 0; i < 6; ++i) out[i] = p[channels[i]];
    return;
  }
  const auto* m = s.world.data() + bone * 6;
  const double a = m[0] / s.scale_x, b = m[1] / s.scale_y, c = m[2] / s.scale_x, d = m[3] / s.scale_y;
  const double angle = std::atan2(b, a) * rad;
  out = {angle, m[4] / s.scale_x, m[5] / s.scale_y, cane::hypot(a, b), cane::hypot(c, d), std::atan2(d, c) * rad - angle - 90};
}
void apply_property(Skeleton& s, int bone, int property, double value, double mix, bool local, bool additive) {
  if (mix == 0) return;
  if (local) {
    auto& p = s.working()[bone * 8 + channels[property]]; const double previous = p;
    if (property == 3 || property == 4) {
      if (additive) p = previous * (1 + (value - 1) * mix);
      else if (previous != 0) p = previous + (value - previous) * mix;
    } else p = previous + (additive ? value : value - previous) * mix;
    return;
  }
  auto* m = s.world.data() + bone * 6;
  if (property == 1 || property == 2) {
    const int p = property + 3; const double scale = property == 1 ? s.scale_x : s.scale_y;
    m[p] += (value * scale - (additive ? 0 : m[p])) * mix; return;
  }
  if (property == 3 || property == 4) {
    const int p = (property - 3) * 2; const double length = cane::hypot(m[p] / s.scale_x, m[p + 1] / s.scale_y);
    const double factor = additive ? 1 + (value - 1) * mix : length == 0 ? 1 : 1 + (value / length - 1) * mix;
    m[p] *= factor; m[p + 1] *= factor; return;
  }
  const double angle_x = std::atan2(m[1] / s.scale_y, m[0] / s.scale_x) * rad;
  const int first = property == 0 ? 0 : 2;
  const double current = property == 0 ? angle_x : std::atan2(m[3] / s.scale_y, m[2] / s.scale_x) * rad - angle_x - 90;
  const double delta = value - (additive ? 0 : current), angle = (property == 5 && additive ? delta : wrap_angle(delta)) * mix * deg;
  const double cosine = std::cos(angle), sine = std::sin(angle);
  for (int column = first; column <= 2; column += 2) {
    const double x = m[column] / s.scale_x, y = m[column + 1] / s.scale_y;
    m[column] = (cosine * x - sine * y) * s.scale_x; m[column + 1] = (sine * x + cosine * y) * s.scale_y;
  }
}
double rotation_sign(const Skeleton& s, const Transform& c) {
  const auto* m = s.world.data() + c.source * 6;
  return c.local_source || (m[0] * m[3] - m[1] * m[2]) * s.scale_x * s.scale_y > 0 ? 1 : -1;
}
void source_transform(Skeleton& s, const Transform& c, std::array<double, 6>& source) {
  read_transform(s, c.source, c.local_source, source);
  const auto& o = c.offsets; const auto* m = s.world.data() + c.source * 6;
  source[0] += o[0] * rotation_sign(s, c);
  if (c.local_source) { source[1] += o[1]; source[2] += o[2]; }
  else {
    source[1] += (m[0] * o[1] + m[2] * o[2]) / s.scale_x;
    source[2] += (m[1] * o[1] + m[3] * o[2]) / s.scale_y;
  }
  for (int i = 3; i < 6; ++i) source[i] += o[i];
  if (!c.local_source && source[0] < 0) source[0] += 360;
}
bool restrict_range(Point& range, double base, double scale, double low, double high) {
  if (scale == 0) return base >= low - 1e-9 && base <= high + 1e-9;
  const double a = (low - base) / scale, b = (high - base) / scale;
  range[0] = std::max(range[0], std::min(a, b)); range[1] = std::min(range[1], std::max(a, b));
  if (range[0] > range[1]) {
    if (range[0] - range[1] > 1e-9) return false;
    range[0] = range[1] = (range[0] + range[1]) * .5;
  }
  return true;
}

}
double read_property(Skeleton& s, int bone, TransformProperty property, bool local) {
  const int p = static_cast<int>(property);
  if (local) { s.ensure_local(bone); return s.working()[bone * 8 + channels[p]]; }
  const auto* m = s.world.data() + bone * 6;
  if (p == 1) return m[4] / s.scale_x;
  if (p == 2) return m[5] / s.scale_y;
  if (p == 3) return cane::hypot(m[0] / s.scale_x, m[1] / s.scale_y);
  if (p == 4) return cane::hypot(m[2] / s.scale_x, m[3] / s.scale_y);
  const double angle = std::atan2(m[1] / s.scale_y, m[0] / s.scale_x) * rad;
  return p == 0 ? angle : std::atan2(m[3] / s.scale_y, m[2] / s.scale_x) * rad - angle - 90;
}
void solve_transform(Skeleton& s, const Transform& c, int offset) {
  const auto* pose = s.working();
  if (std::all_of(pose + offset, pose + offset + 6, [](double v) { return v == 0; })) return;
  if ((!c.local_source || !c.local_target) && (s.scale_x == 0 || s.scale_y == 0)) return;
  std::array<double, 6> source; source_transform(s, c, source);
  for (int bone : c.bones) {
    for (const auto& map : c.mappings) {
      const int from = static_cast<int>(map.from), to = static_cast<int>(map.to);
      double value = (source[from] - map.from_offset) * map.scale + map.offset;
      if (map.limit) value = clamp(value, std::min(map.offset, *map.limit), std::max(map.offset, *map.limit));
      apply_property(s, bone, to, value, pose[offset + to], c.local_target, c.additive);
    }
    if (c.local_target) s.update_bone(bone); else s.invalidate_local(bone);
  }
}

std::optional<std::array<double, 6>> matched_transform_offsets(Skeleton& s, const Transform& c) {
  if (c.bones.empty() || ((!c.local_source || !c.local_target) && (s.scale_x == 0 || s.scale_y == 0))) return std::nullopt;
  std::array<double, 6> target, current;
  read_transform(s, c.bones[0], c.local_target, target); source_transform(s, c, current);
  constexpr double infinity = std::numeric_limits<double>::infinity();
  std::array<Point, 6> ranges; ranges.fill({-infinity, infinity});
  for (const auto& map : c.mappings) {
    const int from = static_cast<int>(map.from), to = static_cast<int>(map.to); const bool scale = to == 3 || to == 4;
    if (scale && target[to] == 0) continue;
    double desired = c.additive ? (scale ? 1 : 0) : target[to];
    if (!c.additive && !c.local_target && (to == 0 || to == 5)) {
      const double value = (current[from] - map.from_offset) * map.scale + map.offset;
      double turns = std::floor((value - desired) / 360 + .5);
      if (map.limit) {
        const double low = std::ceil((std::min(map.offset, *map.limit) - desired) / 360);
        const double high = std::floor((std::max(map.offset, *map.limit) - desired) / 360);
        if (low > high) return std::nullopt;
        turns = clamp(turns, low, high);
      }
      desired += turns * 360;
    }
    double low = desired, high = desired;
    if (map.limit) {
      const double min = std::min(map.offset, *map.limit), max = std::max(map.offset, *map.limit);
      if (desired < min - 1e-9 || desired > max + 1e-9) return std::nullopt;
      if (desired <= min + 1e-9) low = -infinity;
      if (desired >= max - 1e-9) high = infinity;
    }
    if (!restrict_range(ranges[from], map.offset - map.from_offset * map.scale, map.scale, low, high)) return std::nullopt;
  }
  std::array<double, 6> desired, source, offsets = c.offsets;
  for (int i = 0; i < 6; ++i) desired[i] = clamp(current[i], ranges[i][0], ranges[i][1]);
  read_transform(s, c.source, c.local_source, source);
  if (desired[0] != current[0]) {
    double angle = desired[0];
    if (!c.local_source) {
      const double previous = source[0] + offsets[0] * rotation_sign(s, c);
      if (angle < 0 || (angle < 360 && std::abs(angle - 360 - previous) < std::abs(angle - previous))) angle -= 360;
    }
    offsets[0] = (angle - source[0]) / rotation_sign(s, c);
  }
  if (c.local_source) { offsets[1] = desired[1] - source[1]; offsets[2] = desired[2] - source[2]; }
  else {
    const auto* m = s.world.data() + c.source * 6;
    const double a = m[0] / s.scale_x, b = m[1] / s.scale_y, cc = m[2] / s.scale_x, d = m[3] / s.scale_y;
    const double det = a * d - b * cc;
    if (det != 0) {
      const double x = desired[1] - source[1], y = desired[2] - source[2];
      offsets[1] = (d * x - cc * y) / det; offsets[2] = (a * y - b * x) / det;
    } else {
      const bool first = a * a + b * b >= cc * cc + d * d;
      const int axis = first ? 1 : 2, other = first ? 2 : 1;
      const double x = first ? a : cc, y = first ? b : d, ox = first ? cc : a, oy = first ? d : b;
      Point range{-infinity, infinity}; const int preferred = std::abs(x) >= std::abs(y) ? 1 : 2;
      for (int i : {preferred, 3 - preferred}) {
        const double base = source[i] + (i == 1 ? ox : oy) * offsets[other], scale = i == 1 ? x : y;
        const double value = base + clamp(offsets[axis], range[0], range[1]) * scale;
        if ((value < ranges[i][0] - 1e-9 || value > ranges[i][1] + 1e-9) &&
            !restrict_range(range, base, scale, ranges[i][0], ranges[i][1])) return std::nullopt;
      }
      offsets[axis] = clamp(offsets[axis], range[0], range[1]);
    }
  }
  for (int i = 3; i < 6; ++i) offsets[i] = desired[i] - source[i];
  return offsets;
}

}
