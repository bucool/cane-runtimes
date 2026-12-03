#include "solvers.hpp"
#include <algorithm>
#include <cmath>

namespace cane {

constexpr int path_steps = 16;
void PathState::compile(const PathAttachment& path) {
  const auto& p = world;
  const std::size_t count = p.empty() ? 0 : (p.size() / 2 - (path.closed ? 0 : 1)) / 3;
  coefficients_.resize(count * 8); arcs_.resize(count * (path_steps + 1)); lengths_.resize(count + 1);
  constant_ = path.constant_speed; closed = path.closed; total = 0; lengths_[0] = 0;
  for (std::size_t curve = 0; curve < count; ++curve) {
    const auto first = curve * 6, end = (first + 6) % p.size(), c = curve * 8;
    for (std::size_t axis = 0; axis < 2; ++axis) {
      const double a = p[first + axis], b = p[first + 2 + axis], d = p[first + 4 + axis], e = p[end + axis];
      const auto o = c + axis * 4;
      coefficients_[o] = a; coefficients_[o + 1] = 3 * (b - a); coefficients_[o + 2] = 3 * (d - 2 * b + a); coefficients_[o + 3] = e - 3 * d + 3 * b - a;
    }
    if (constant_) {
      const auto& k = coefficients_; const double h = 1.0 / path_steps;
      double dx = k[c + 1] * h + k[c + 2] * h * h + k[c + 3] * h * h * h;
      double dy = k[c + 5] * h + k[c + 6] * h * h + k[c + 7] * h * h * h;
      double ddx = 2 * k[c + 2] * h * h + 6 * k[c + 3] * h * h * h, ddy = 2 * k[c + 6] * h * h + 6 * k[c + 7] * h * h * h;
      const double dddx = 6 * k[c + 3] * h * h * h, dddy = 6 * k[c + 7] * h * h * h;
      const auto a = curve * (path_steps + 1); arcs_[a] = 0;
      for (int step = 1; step <= path_steps; ++step) {
        arcs_[a + step] = arcs_[a + step - 1] + cane::hypot(dx, dy); dx += ddx; dy += ddy; ddx += dddx; ddy += dddy;
      }
      total += arcs_[a + path_steps];
    } else total = path.lengths[curve];
    lengths_[curve + 1] = total;
  }
}
void PathState::sample(double distance, double* out) const {
  const auto count = lengths_.size() - 1;
  if (count == 0) { out[0] = out[1] = out[3] = 0; out[2] = 1; return; }
  if (closed && total > 0) distance = std::fmod(std::fmod(distance, total) + total, total);
  std::size_t curve = 0; double t = 0, extension = 0;
  if (distance < 0) extension = distance;
  else if (distance > total) { curve = count - 1; t = 1; extension = distance - total; }
  else {
    while (curve + 1 < count && distance > lengths_[curve + 1]) ++curve;
    const double local = distance - lengths_[curve], length = lengths_[curve + 1] - lengths_[curve];
    if (constant_) {
      const auto a = curve * (path_steps + 1); int step = 0;
      while (step + 1 < path_steps && local > arcs_[a + step + 1]) ++step;
      const double span = arcs_[a + step + 1] - arcs_[a + step];
      t = (step + (span == 0 ? 0 : (local - arcs_[a + step]) / span)) / path_steps;
    } else t = length == 0 ? 0 : local / length;
  }
  const auto* k = coefficients_.data() + curve * 8;
  const double x = ((k[3] * t + k[2]) * t + k[1]) * t + k[0], y = ((k[7] * t + k[6]) * t + k[5]) * t + k[4];
  double dx = (3 * k[3] * t + 2 * k[2]) * t + k[1], dy = (3 * k[7] * t + 2 * k[6]) * t + k[5];
  if (dx == 0 && dy == 0) {
    const int direction = t == 1 ? -1 : 1; dx = (2 * k[2] + 6 * k[3] * t) * direction; dy = (2 * k[6] + 6 * k[7] * t) * direction;
    if (dx == 0 && dy == 0) { dx = k[3]; dy = k[7]; }
  }
  if (dx == 0 && dy == 0) dx = 1;
  out[0] = x; out[1] = y; out[2] = dx; out[3] = dy;
  if (extension != 0) { const double scale = extension / cane::hypot(dx, dy); out[0] = x + dx * scale; out[1] = y + dy * scale; }
}
void PathState::sample_point(double distance, std::array<double, 3>& out) const {
  double point[4]; sample(distance, point); out = {point[0], point[1], std::atan2(point[3], point[2])};
}
const std::vector<double>& PathState::points() {
  queried_.resize(point_count * 3);
  for (int i = 0; i < point_count; ++i) {
    const auto* p = targets.data() + i * 4; auto* q = queried_.data() + i * 3;
    q[0] = p[0]; q[1] = p[1]; q[2] = std::atan2(p[3], p[2]);
  }
  return queried_;
}
void solve_path(Skeleton& s, const Path& c, int offset, PathState& state) {
  state.point_count = 0;
  const auto* pose = s.working(); auto* m = s.world.data(); auto& frame = s.frame;
  const double mix_rotate = pose[offset + 2], mix_x = pose[offset + 3], mix_y = pose[offset + 4];
  if (mix_rotate == 0 && mix_x == 0 && mix_y == 0) return;
  const auto* attachment = frame.resolve(c.slot, static_cast<int>(pose[s.data->slot_offset + c.slot * 8]));
  const auto* path = attachment ? std::get_if<PathAttachment>(&attachment->content) : nullptr;
  if (!path) return;
  const auto& slot = frame.data.slots[c.slot]; const auto& geometry = *attachment->geometry;
  state.world.resize(geometry.vertex_count() * 2);
  const auto& deform = frame.slots[c.slot].deform;
  geometry.write_world(m, slot.bone, deform.empty() ? nullptr : deform.data(), state.world.data()); state.compile(*path);
  const double spacing = pose[offset + 1]; const auto spacing_mode = c.spacing_mode; const auto rotate_mode = c.rotate_mode;
  const int spaces = static_cast<int>(c.bones.size()) - (rotate_mode == PathRotate::tangent ? 1 : 0);
  double sum = 0;
  for (int i = 0; i < spaces; ++i) {
    if (spacing_mode == PathSpacing::percent) { state.spaces[i] = spacing * state.total; continue; }
    const int bone = c.bones[i], w = bone * 6; const double scale = cane::hypot(m[w], m[w + 1]), length = s.data->lengths[bone] * scale;
    const double space = spacing_mode == PathSpacing::proportional ? length : s.data->lengths[bone] == 0 ? spacing :
      spacing_mode == PathSpacing::length ? std::max(0.0, s.data->lengths[bone] + spacing) * scale : spacing * scale;
    state.spaces[i] = space; sum += space;
  }
  if (spacing_mode == PathSpacing::proportional) for (int i = 0; i < spaces; ++i)
    state.spaces[i] = spacing * state.total * (sum == 0 ? 1.0 / spaces : state.spaces[i] / sum);
  double distance = pose[offset] * (c.position_mode == PathPosition::percent ? state.total : 1);
  for (int i = 0; i <= spaces; ++i) { state.sample(distance, state.targets.data() + i * 4); if (i < spaces) distance += state.spaces[i]; }
  state.point_count = spaces + 1;
  const int source = slot.bone * 6;
  const double rotation = c.offset_rotation * deg * (m[source] * m[source + 3] - m[source + 1] * m[source + 2] < 0 ? -1 : 1);
  for (std::size_t i = 0; i < c.bones.size(); ++i) {
    const int bone = c.bones[i], w = bone * 6; auto* p = state.targets.data() + i * 4;
    const double x = p[0], y = p[1], dx = p[4] - x, dy = p[5] - y;
    m[w + 4] += (x - m[w + 4]) * mix_x; m[w + 5] += (y - m[w + 5]) * mix_y;
    if (rotate_mode == PathRotate::chain_scale) {
      const double length = s.data->lengths[bone] * cane::hypot(m[w], m[w + 1]);
      if (length != 0) { const double scale = 1 + (cane::hypot(dx, dy) / length - 1) * mix_rotate; m[w] *= scale; m[w + 1] *= scale; }
    }
    double cosine, sine, turn = 0;
    const int tangent = rotate_mode == PathRotate::tangent ? 0 : state.spaces[i] == 0 ? 4 : -1;
    const double tx = tangent < 0 ? dx : p[tangent + 2], ty = tangent < 0 ? dy : p[tangent + 3];
    const bool direct = mix_rotate == 1 && rotation == 0;
    const double a = m[w], b = m[w + 1], norm = direct ? std::sqrt((a * a + b * b) * (tx * tx + ty * ty)) : 0;
    if (norm > 0 && std::isfinite(norm)) { cosine = (a * tx + b * ty) / norm; sine = (a * ty - b * tx) / norm; }
    else {
      const double target = std::atan2(ty, tx);
      turn = wrap_angle((target + rotation - std::atan2(m[w + 1], m[w])) * rad) * deg;
      cosine = std::cos(turn); sine = std::sin(turn);
    }
    if (rotate_mode == PathRotate::chain && rotation == 0) {
      const double length = s.data->lengths[bone];
      p[4] += (length * (m[w] * cosine - m[w + 1] * sine) - dx) * mix_rotate;
      p[5] += (length * (m[w] * sine + m[w + 1] * cosine) - dy) * mix_rotate;
    }
    if (mix_rotate != 1) { cosine = std::cos(turn * mix_rotate); sine = std::sin(turn * mix_rotate); }
    for (int column = 0; column < 4; column += 2) {
      const double ax = m[w + column], ay = m[w + column + 1]; m[w + column] = ax * cosine - ay * sine; m[w + column + 1] = ax * sine + ay * cosine;
    }
  }
  for (int bone : c.bones) s.invalidate_local(bone);
}

}
