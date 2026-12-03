#include "solvers.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace cane {
namespace {

void scale_bone(double* pose, int p, double factor, double mode) {
  pose[p + 3] *= factor;
  if (mode == 1) pose[p + 4] *= factor;
  else if (mode == 2 && factor != 0) pose[p + 4] /= factor;
}
std::optional<Point> target_in_parent(Skeleton& s, int bone, double tx, double ty) {
  const int p = bone * 8, w = bone * 6; const auto* pose = s.working(); const auto* world = s.world.data();
  const double a = world[w], b = world[w + 1], c = world[w + 2], d = world[w + 3], det = a * d - b * c;
  if (det == 0) return std::nullopt;
  const double dx = tx - world[w + 4], dy = ty - world[w + 5]; const int parent = s.data->parents[bone];
  if (parent < 0 || pose[p + 7] == 1) return Point{dx / s.scale_x, dy / s.scale_y};
  if (pose[p + 7] == 0) {
    const auto* m = world + parent * 6; const double determinant = m[0] * m[3] - m[1] * m[2];
    if (determinant == 0) return std::nullopt;
    return Point{(m[3] * dx - m[2] * dy) / determinant, (m[0] * dy - m[1] * dx) / determinant};
  }
  const double lx = (d * dx - c * dy) / det, ly = (a * dy - b * dx) / det;
  const double ax = (pose[p + 2] + pose[p + 5]) * deg, ay = (pose[p + 2] + pose[p + 6] + 90) * deg;
  return Point{std::cos(ax) * pose[p + 3] * lx + std::cos(ay) * pose[p + 4] * ly,
               std::sin(ax) * pose[p + 3] * lx + std::sin(ay) * pose[p + 4] * ly};
}
void one(Skeleton& s, int bone, double tx, double ty, double mix, bool compress, bool stretch, double scale_y) {
  const int p = bone * 8; auto* pose = s.working(); const auto target = target_in_parent(s, bone, tx, ty);
  if (!target) return;
  auto [x, y] = *target;
  double angle = std::atan2(y, x) * rad - pose[p + 5] - (pose[p + 3] < 0 ? 180 : 0);
  if (pose[p + 7] >= 3) {
    const int parent = s.data->parents[bone], w = bone * 6, q = parent * 6;
    if (parent >= 0 && s.scale_x != 0 && s.scale_y != 0) {
      const double a = s.world[q] / s.scale_x, b = s.world[q + 1] / s.scale_y, c = s.world[q + 2] / s.scale_x, d = s.world[q + 3] / s.scale_y;
      const double det = a * d - b * c; if (det == 0) return;
      x = (tx - s.world[w + 4]) / s.scale_x; y = (ty - s.world[w + 5]) / s.scale_y;
      const int sign = pose[p + 7] == 3 && det < 0 ? -1 : 1;
      const double direction = std::atan2(y, x) - sign * pose[p + 5] * deg - (pose[p + 3] < 0 ? pi : 0);
      const double ux = std::cos(direction), uy = std::sin(direction);
      angle = std::atan2((a * uy - b * ux) / det, (d * ux - c * uy) / det) * rad;
    }
  }
  pose[p + 2] += wrap_angle(angle - pose[p + 2]) * mix;
  if (compress || stretch) {
    const double length = s.data->lengths[bone] * std::abs(pose[p + 3]), distance = cane::hypot(x, y);
    if (length > 0 && ((compress && distance < length) || (stretch && distance > length)))
      scale_bone(pose, p, 1 + (distance / length - 1) * mix, scale_y);
  }
  s.update_bone(bone);
}
void two(Skeleton& s, int bone, int child, double tx, double ty, double mix, double bend, double softness, bool stretch, double scale_y) {
  auto* pose = s.working(); const int p = bone * 8, c = child * 8;
  const auto target = target_in_parent(s, bone, tx, ty); if (!target) return;
  auto [x, y] = *target;
  const double sx = pose[p + 3], sy = pose[p + 4], child_length = s.data->lengths[child] * pose[c + 3];
  const bool uniform = std::abs(std::abs(sx) - std::abs(sy)) < 1e-8;
  if (!uniform || stretch) pose[c + 1] = 0;
  const double ox = sx * pose[c], oy = sy * pose[c + 1];
  const double length1 = oy == 0 ? std::abs(ox) : cane::hypot(ox, oy), length2 = std::abs(sx * child_length);
  if (length1 == 0) { s.update_bone(child); one(s, child, tx, ty, mix, false, stretch, scale_y); return; }
  double distance = cane::hypot(x, y);
  if (child_length == 0) {
    const double angle = (std::atan2(y, x) - std::atan2(oy, ox)) * rad;
    pose[p + 2] += wrap_angle(angle - pose[p + 2]) * mix; pose[p + 5] = 0; pose[p + 6] = 0;
    if (stretch && uniform && distance > length1) scale_bone(pose, p, 1 + (distance / length1 - 1) * mix, scale_y);
    s.update_bone(bone); s.update_bone(child); return;
  }
  softness *= std::abs(sx) * (1 + std::abs(pose[c + 3])) / 2;
  if (softness > 0 && distance > length1 + length2 - softness) {
    const double u = (distance - length1 - length2 + softness) / (2 * softness);
    const double softened = u >= 1 ? length1 + length2 : distance - softness * u * u;
    x *= softened / distance; y *= softened / distance; distance = softened;
  }
  double vx, vy, child_angle;
  if (uniform) {
    const double cosine = std::max(-1.0, std::min(1.0, (distance * distance - length1 * length1 - length2 * length2) / (2 * length1 * length2)));
    if (std::abs(bend) == 1 && cosine > -1 && cosine < 1) {
      const double sine = std::sqrt(1 - cosine * cosine) * bend;
      vx = (ox * cosine - oy * sine) * length2 / length1; vy = (oy * cosine + ox * sine) * length2 / length1;
    } else {
      const double direction = std::atan2(oy, ox) + std::acos(cosine) * bend;
      vx = std::cos(direction) * length2; vy = std::sin(direction) * length2;
    }
    child_angle = std::atan2(vy / (sy * child_length), vx / (sx * child_length));
    if (stretch && softness == 0 && distance > length1 + length2) scale_bone(pose, p, 1 + (distance / (length1 + length2) - 1) * mix, scale_y);
  } else {
    const double a = sx * child_length, b = sy * child_length;
    const double qa = a * a - b * b, qb = 2 * ox * a, qc = ox * ox + b * b - distance * distance;
    const double discriminant = qb * qb - 4 * qa * qc;
    double cosine = std::numeric_limits<double>::quiet_NaN();
    if (discriminant >= 0) {
      const double root = std::sqrt(discriminant), q = -.5 * (qb + (qb < 0 ? -root : root));
      const double c1 = q / qa, c2 = q == 0 ? -qb / (2 * qa) : qc / q;
      if (std::abs(c1) <= 1) cosine = c1;
      if (std::abs(c2) <= 1 && (!std::isfinite(cosine) || std::abs(ox + a * c2) < std::abs(ox + a * cosine))) cosine = c2;
    }
    if (!std::isfinite(cosine)) {
      double error = std::numeric_limits<double>::infinity();
      for (double candidate : {-1.0, 1.0, std::max(-1.0, std::min(1.0, -qb / (2 * qa)))}) {
        const double radius = cane::hypot(ox + a * candidate, b * std::sqrt(1 - candidate * candidate)), e = std::abs(radius - distance);
        if (e < error) { error = e; cosine = candidate; }
      }
    }
    const double sign = ox * b == 0 ? ox * b : ox * b < 0 ? -1 : 1;
    const double sine = std::sqrt(std::max(0.0, 1 - cosine * cosine)) * bend * sign;
    vx = a * cosine; vy = b * sine; child_angle = std::atan2(sine, cosine);
  }
  const double parent_angle = (std::atan2(y, x) - std::atan2(oy + vy, ox + vx)) * rad;
  pose[p + 2] += wrap_angle(parent_angle - pose[p + 2]) * mix; pose[p + 5] = 0; pose[p + 6] = 0;
  pose[c + 2] += wrap_angle(child_angle * rad - pose[c + 5] - pose[c + 2]) * mix;
  s.update_bone(bone); s.update_bone(child);
}
Point tip(const Skeleton& s, int bone) {
  const auto* w = s.world.data() + bone * 6; const double length = s.data->lengths[bone];
  return {w[4] + w[0] * length, w[5] + w[1] * length};
}
void chain(Skeleton& s, const Ik& ik, int o, double tx, double ty) {
  const auto& bones = ik.bones; const int last = bones.back(), root = bones.front(); auto* pose = s.working();
  const double rx = s.world[root * 6 + 4], ry = s.world[root * 6 + 5];
  double reach = 0;
  for (std::size_t i = 0; i < bones.size(); ++i) {
    const int b = bones[i], p = b * 8;
    for (int j = 0; j < 3; ++j) s.ik_pose[i * 3 + j] = pose[p + 2 + j];
    const auto end = i + 1 == bones.size() ? tip(s, last) : Point{s.world[bones[i + 1] * 6 + 4], s.world[bones[i + 1] * 6 + 5]};
    reach += cane::hypot(end[0] - s.world[b * 6 + 4], end[1] - s.world[b * 6 + 5]);
  }
  const double distance = cane::hypot(tx - rx, ty - ry), softness = pose[o + 2];
  if (softness > 0 && distance > reach - softness && distance > 0) {
    const double u = (distance - reach + softness) / (2 * softness), falloff = std::max(0.0, 1 - u);
    const double soft_distance = distance - softness * (u - (1 - falloff * falloff) * .5);
    tx = rx + (tx - rx) * soft_distance / distance; ty = ry + (ty - ry) * soft_distance / distance;
  }
  if (reach > 0 && ((pose[o + 3] != 0 && distance < reach) || (pose[o + 4] != 0 && distance > reach))) {
    scale_bone(pose, root * 8, distance / reach, pose[o + 5]); for (int b : bones) s.update_bone(b);
  }
  const double epsilon = std::max(reach * 1e-5, 1e-6), tolerance = epsilon * epsilon;
  auto error = [&] { const auto end = tip(s, last); const double x = end[0] - tx, y = end[1] - ty; return x * x + y * y; };
  const auto endpoint = tip(s, last);
  const bool collinear = std::all_of(bones.begin() + 1, bones.end(), [&](int b) {
    return std::abs((s.world[b * 6 + 4] - rx) * (endpoint[1] - ry) - (s.world[b * 6 + 5] - ry) * (endpoint[0] - rx)) <= reach * reach * 1e-10;
  });
  if (collinear && distance < reach && error() > tolerance) {
    pose[bones[1] * 8 + 2] += 5 * (pose[o + 1] == 0 ? pose[o + 1] : pose[o + 1] < 0 ? -1 : 1);
    for (std::size_t i = 1; i < bones.size(); ++i) s.update_bone(bones[i]);
  }
  for (int iteration = 0; iteration < 128; ++iteration) {
    const double before = error(); if (before <= tolerance) break;
    for (int i = static_cast<int>(bones.size()) - 1; i >= 0; --i) {
      const int b = bones[i], p = b * 8 + 2; const auto end = tip(s, last); const double original = pose[p], old_error = error();
      pose[p] = original + .001; for (std::size_t j = i; j < bones.size(); ++j) s.update_bone(bones[j]);
      const auto moved = tip(s, last); const double dx = (moved[0] - end[0]) / .001, dy = (moved[1] - end[1]) / .001, length = dx * dx + dy * dy;
      double delta = length == 0 ? 0 : std::clamp(((tx - end[0]) * dx + (ty - end[1]) * dy) / length, -45.0, 45.0);
      bool accepted = false;
      for (int attempt = 0; attempt < 6; ++attempt) {
        pose[p] = original + delta; for (std::size_t j = i; j < bones.size(); ++j) s.update_bone(bones[j]);
        if (error() < old_error) { accepted = true; break; } delta *= .5;
      }
      if (!accepted) { pose[p] = original; for (std::size_t j = i; j < bones.size(); ++j) s.update_bone(bones[j]); }
    }
    if (before - error() <= tolerance * 1e-4) break;
  }
  const double mix = pose[o];
  if (mix != 1) for (std::size_t i = 0; i < bones.size(); ++i) {
    const int b = bones[i], p = b * 8; const double original = s.ik_pose[i * 3];
    pose[p + 2] = original + wrap_angle(pose[p + 2] - original) * mix;
    for (int axis = 0; axis < 2; ++axis) { const double initial = s.ik_pose[i * 3 + 1 + axis]; pose[p + 3 + axis] = initial + (pose[p + 3 + axis] - initial) * mix; }
    s.update_bone(b);
  }
}

}
void solve_ik(Skeleton& s, const Ik& ik, int offset) {
  const auto* pose = s.working(); const double mix = pose[offset]; if (mix == 0) return;
  const int target = ik.target * 6; const double tx = s.world[target + 4], ty = s.world[target + 5], scale_y = pose[offset + 5];
  const bool stretch = pose[offset + 4] != 0;
  if (ik.bones.size() > 2) chain(s, ik, offset, tx, ty);
  else if (ik.bones.size() == 1) one(s, ik.bones[0], tx, ty, mix, pose[offset + 3] != 0, stretch, scale_y);
  else two(s, ik.bones[0], ik.bones[1], tx, ty, mix, pose[offset + 1], pose[offset + 2], stretch, scale_y);
}

}
