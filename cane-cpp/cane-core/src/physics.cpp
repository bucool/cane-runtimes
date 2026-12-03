#include "solvers.hpp"
#include <algorithm>
#include <cmath>

namespace cane {

void PhysicsState::reset() { offset.fill(0); velocity.fill(0); lag.fill(0); remaining = 0; initialized = false; }
void PhysicsState::translate(double x, double y) { for (int i = 0; i < 6; i += 2) { previous[i] -= x; previous[i + 1] -= y; } }
void PhysicsState::rotate(double x, double y, double degrees) {
  const double cosine = std::cos(-degrees * deg), sine = std::sin(-degrees * deg);
  for (int i = 0; i < 6; i += 2) {
    const double dx = previous[i] - x, dy = previous[i + 1] - y;
    previous[i] = x + dx * cosine - dy * sine; previous[i + 1] = y + dx * sine + dy * cosine;
  }
}

void solve_physics(Skeleton& s, const Physics& c, int offset, PhysicsState& state, double delta, PhysicsMode mode) {
  if (mode == PhysicsMode::none) return;
  auto* m = s.world.data(); const int w = c.bone * 6; const auto* pose = s.working(); const double length = s.data->lengths[c.bone];
  const double x = m[w + 4], y = m[w + 5], tip_x = x + m[w] * length, tip_y = y + m[w + 1] * length;
  if (mode == PhysicsMode::reset || delta < 0) state.reset();
  auto& previous = state.previous;
  if (!state.initialized) {
    previous[0] = previous[2] = x; previous[1] = previous[3] = y; previous[4] = tip_x; previous[5] = tip_y; state.initialized = true;
  }
  if (mode == PhysicsMode::reset || delta < 0) return;
  const double px = c.x, py = c.y, rotation = c.rotate, shear = c.shear_x, scale_x = c.scale_x;
  auto& q = state.offset; auto& v = state.velocity;
  const double h = c.step, angle = std::atan2(m[w + 1], m[w]), world_length = length * cane::hypot(m[w], m[w + 1]);
  const double inertia = pose[offset], strength = pose[offset + 1], mass = pose[offset + 3], mix = pose[offset + 6], old_lag = 1 - state.remaining / h;
  double steps = 0, damping = 1, fx = 0, fy = 0, limit = 0;
  const bool advance = mode == PhysicsMode::update && delta > 0;
  if (advance) {
    limit = c.limit * delta;
    const double dx = std::clamp(x - previous[0], -limit * std::abs(s.scale_x), limit * std::abs(s.scale_x));
    const double dy = std::clamp(y - previous[1], -limit * std::abs(s.scale_y), limit * std::abs(s.scale_y));
    if (px != 0) q[0] -= dx * inertia;
    if (py != 0) q[1] -= dy * inertia;
    previous[0] = x; previous[1] = y;
    const double time = state.remaining + delta; steps = std::floor(time / h + 1e-10);
    state.remaining = std::max(0.0, time - steps * h);
    damping = std::pow(pose[offset + 2], 60 * h); const double wind = pose[offset + 4], gravity = pose[offset + 5];
    fx = wind * s.wind[0] + gravity * s.gravity[0]; fy = wind * s.wind[1] + gravity * s.gravity[1];
    for (double step = 0; step < steps; ++step) for (int axis = 0; axis < 2; ++axis) {
      if (axis == 0 ? px == 0 : py == 0) continue;
      const double force = (axis == 0 ? fx * std::abs(s.scale_x) : fy * std::abs(s.scale_y)) * s.data->reference_scale;
      v[axis] += (force - strength * q[axis]) * mass * h;
      state.lag[axis] = v[axis] * h; q[axis] += state.lag[axis]; v[axis] *= damping;
    }
  }
  const double lag = 1 - state.remaining / h;
  m[w + 4] = x + (q[0] - state.lag[0] * lag) * px * mix; m[w + 5] = y + (q[1] - state.lag[1] * lag) * py * mix;
  if (advance && world_length != 0 && (rotation != 0 || shear != 0 || scale_x != 0)) {
    const double dx = std::clamp(previous[2] - m[w + 4], -limit * std::abs(s.scale_x), limit * std::abs(s.scale_x));
    const double dy = std::clamp(previous[3] - m[w + 5], -limit * std::abs(s.scale_y), limit * std::abs(s.scale_y));
    const double previous_turn = (q[2] - state.lag[2] * old_lag) * (rotation + shear) * mix;
    if (rotation != 0 || shear != 0) {
      const double target = std::atan2(previous[5] - previous[3] + dy, previous[4] - previous[2] + dx);
      q[2] += wrap_angle((target - angle - previous_turn) * rad) * deg * inertia;
    }
    if (scale_x != 0) {
      const double a = angle + (q[2] - state.lag[2] * old_lag) * (rotation + shear) * mix;
      q[3] += (dx * std::cos(a) + dy * std::sin(a)) * inertia / world_length;
    }
    for (double step = 0; step < steps; ++step) {
      const double a = angle + q[2] * (rotation + shear) * mix, cosine = std::cos(a), sine = std::sin(a);
      for (int axis = 2; axis < 4; ++axis) {
        if (axis == 2 ? rotation == 0 && shear == 0 : scale_x == 0) continue;
        const double force = axis == 2 ? (fy * cosine - fx * sine) * length / s.data->reference_scale : fx * cosine + fy * sine;
        v[axis] += (force - strength * q[axis]) * mass * h;
        state.lag[axis] = v[axis] * h; q[axis] += state.lag[axis]; v[axis] *= damping;
      }
    }
  }
  const double turn = (q[2] - state.lag[2] * lag) * mix;
  for (int column = 0; column < 4; column += 2) {
    const double radians = turn * (column == 0 ? rotation + shear : rotation), cosine = std::cos(radians), sine = std::sin(radians);
    const double a = m[w + column], b = m[w + column + 1]; m[w + column] = a * cosine - b * sine; m[w + column + 1] = a * sine + b * cosine;
  }
  const double scale = 1 + (q[3] - state.lag[3] * lag) * scale_x * mix;
  m[w] *= scale; m[w + 1] *= scale;
  const double scale_y = c.scale_y == ScaleYMode::aspect ? scale : c.scale_y == ScaleYMode::area && scale != 0 ? 1 / scale : 1;
  m[w + 2] *= scale_y; m[w + 3] *= scale_y;
  if (advance) {
    previous[2] = m[w + 4]; previous[3] = m[w + 5]; previous[4] = previous[2] + m[w] * length; previous[5] = previous[3] + m[w + 1] * length;
  }
  s.invalidate_local(c.bone);
}

}
