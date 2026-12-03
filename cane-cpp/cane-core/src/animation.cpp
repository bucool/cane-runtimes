#include <cane/animation.hpp>
#include <cane/math.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace cane {

bool is_discrete(ChannelKind kind) { return kind == ChannelKind::discrete || kind == ChannelKind::attachment; }
double rotation_delta(double value) {
  const double delta = wrap_angle(value);
  return delta == -180 && value > 0 ? 180 : delta;
}
double mix_value(double from, double to, double alpha, ChannelKind kind, bool incoming) {
  if (alpha == 0) return from;
  if (alpha == 1 || is_discrete(kind)) return to;
  if (kind == ChannelKind::scale) {
    if (incoming) from = std::abs(from) * (to == 0 ? (from < 0 ? -1 : 1) : to < 0 ? -1 : 1);
    else to = std::abs(to) * (from < 0 ? -1 : 1);
  }
  return from + (kind == ChannelKind::angle ? rotation_delta(to - from) : to - from) * alpha;
}

Timeline::Timeline(int channel, std::shared_ptr<const std::vector<double>> pool,
                   std::size_t offset, int count, int stride, ChannelKind kind)
    : channel(channel), kind(kind), pool_(std::move(pool)), offset_(offset), count_(count), stride_(stride) {
  if (!pool_ || count < 0 || (stride != 2 && stride != 8) || offset > pool_->size() ||
      static_cast<std::size_t>(count) > (pool_->size() - offset) / (stride + 1))
    throw std::invalid_argument("Invalid compiled timeline range");
}

Timeline::Timeline(int channel, const std::vector<Key>& keys, ChannelKind kind) : channel(channel), kind(kind) {
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (!std::isfinite(keys[i].time) || !std::isfinite(keys[i].value) || (i && keys[i].time < keys[i - 1].time))
      throw std::invalid_argument("Timeline keys must have finite values and ordered times");
    if (i + 1 == keys.size() || keys[i + 1].time != keys[i].time) ++count_;
  }
  auto pool = std::make_shared<std::vector<double>>(static_cast<std::size_t>(count_) * 9);
  pool_ = pool;
  int written = 0;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const auto& key = keys[i];
    const auto* next = i + 1 < keys.size() ? &keys[i + 1] : nullptr;
    if (next && next->time == key.time) continue;
    (*pool)[written] = key.time;
    auto* c = pool->data() + count_ + written++ * 8;
    c[0] = key.value;
    if (!next || is_discrete(kind) || key.curve == CurveKind::stepped) continue;
    const double dt = next->time - key.time, dv = next->value - key.value;
    if (key.curve == CurveKind::linear || (key.curve == CurveKind::normalized && dv == 0)) {
      c[5] = dv / dt;
      continue;
    }
    const auto& control = key.controls;
    const double x1 = control[0], x2 = control[2];
    const double y1 = key.curve == CurveKind::normalized ? control[1] * dv : control[1];
    const double y2 = key.curve == CurveKind::normalized ? control[3] * dv : dv + control[3];
    c[1] = (x1 >= 0 && x1 <= 1 && x2 >= 0 && x2 <= 1 ? 1 : -1) / dt;
    c[2] = 3 * x1; c[3] = 3 * x2 - 6 * x1; c[4] = 1 + 3 * x1 - 3 * x2;
    c[5] = 3 * y1; c[6] = 3 * y2 - 6 * y1; c[7] = dv + 3 * y1 - 3 * y2;
  }
}

int Timeline::locate(double value, int cursor) const {
  if (!count_ || value < time(0)) return -1;
  const auto* times = pool_->data() + offset_;
  cursor = std::max(0, std::min(count_ - 1, cursor));
  if (value >= times[cursor] && (cursor + 1 == count_ || value < times[cursor + 1])) return cursor;
  if (cursor + 1 < count_ && value >= times[cursor + 1] && (cursor + 2 == count_ || value < times[cursor + 2])) return cursor + 1;
  return static_cast<int>(std::upper_bound(times, times + count_, value) - times) - 1;
}

static double bracketed_curve_time(double x, double a, double b, double d, bool monotone) {
  double low = 0, high = 1;
  if (!monotone) {
    double first = 1, second = 1;
    if (a == 0) { if (b != 0) first = -d / (2 * b); }
    else {
      const double discriminant = b * b - 3 * a * d;
      if (discriminant > 0) {
        const double root = std::sqrt(discriminant);
        first = (-b - root) / (3 * a); second = (-b + root) / (3 * a);
        if (first > second) std::swap(first, second);
      }
    }
    for (double cut : {first, second, 1.0}) if (cut > 0 && cut <= 1) {
      if (((a * cut + b) * cut + d) * cut >= x) { high = cut; break; }
      low = cut;
    }
  }
  double u = x > low && x < high ? x : (low + high) / 2;
  for (int n = 0; n < 64; ++n) {
    const double error = ((a * u + b) * u + d) * u - x;
    if (error == 0) break;
    if (error > 0) high = u; else low = u;
    double next = u - error / ((3 * a * u + 2 * b) * u + d);
    if (!(next > low && next < high)) next = (low + high) / 2;
    if (std::abs(next - u) < 1e-12) { u = next; break; }
    u = next;
  }
  return u;
}

static double curve_time(double x, double a, double b, double d, bool monotone) {
  if (x == 0) return 0;
  if (monotone) {
    double u = x;
    for (int n = 0; n < 8; ++n) {
      const double error = ((a * u + b) * u + d) * u - x;
      if (error == 0) return u;
      const double slope = (3 * a * u + 2 * b) * u + d;
      const double next = u - error * slope / (slope * slope - error * (3 * a * u + b));
      if (!(next > 0 && next < 1)) break;
      if (std::abs(error) < 1e-12 * std::abs(slope)) return next;
      u = next;
    }
  }
  return bracketed_curve_time(x, a, b, d, monotone);
}

double Timeline::value(double value, int cursor) const {
  const double dt = value - time(cursor);
  const auto* c = pool_->data() + offset_ + count_ + cursor * stride_;
  if (stride_ == 2) return c[0] + dt * c[1];
  if (c[1] == 0) return c[0] + dt * c[5];
  const double u = curve_time(dt * std::abs(c[1]), c[4], c[3], c[2], c[1] > 0);
  return c[0] + ((c[7] * u + c[6]) * u + c[5]) * u;
}

std::vector<ChannelBinding> bind_timelines(const std::vector<const Animation*>& animations) {
  std::unordered_map<int, std::size_t> channels;
  std::vector<ChannelBinding> result;
  for (std::size_t e = 0; e < animations.size(); ++e) if (animations[e]) {
    const auto& timelines = animations[e]->timelines;
    for (std::size_t t = 0; t < timelines.size(); ++t) {
      const auto& timeline = timelines[t];
      auto [found, inserted] = channels.emplace(timeline.channel, result.size());
      if (inserted) result.push_back({timeline.channel, timeline.kind, std::vector<int>(animations.size(), -1), static_cast<int>(e)});
      result[found->second].timelines[e] = static_cast<int>(t);
    }
  }
  return result;
}

Animation::Animation(std::string name, std::vector<Timeline> timelines, AnimationOptions options)
    : name(std::move(name)), timelines(std::move(timelines)), events(std::move(options.events)), deforms(std::move(options.deforms)),
      sequences(std::move(options.sequences)), draw_orders(std::move(options.draw_orders)), physics_resets(std::move(options.physics_resets)),
      skins(std::move(options.skins)), duration(options.duration.value_or(0)) {
  bindings = bind_timelines({this});
  std::stable_sort(skins.begin(), skins.end(), [](auto a, auto b) { return a.time < b.time; });
  if (!options.duration) {
    for (const auto& t : this->timelines) duration = std::max(duration, t.duration());
    for (const auto& t : deforms) duration = std::max(duration, t.timing.duration());
    for (const auto& t : sequences) duration = std::max(duration, t.timing.duration());
    for (const auto& t : draw_orders) duration = std::max(duration, t.timing.duration());
    if (!events.empty()) duration = std::max(duration, events.back().time);
    if (!skins.empty()) duration = std::max(duration, skins.back().time);
    if (!physics_resets.empty()) duration = std::max(duration, physics_resets.back().time);
  }
}

void Animation::apply(double* pose, const double* setup, double time, double alpha, bool additive, bool loop, int* cursors) const {
  if (loop && duration > 0) time = std::fmod(std::fmod(time, duration) + duration, duration);
  if (alpha == 1 && !additive) {
    for (std::size_t i = 0; i < timelines.size(); ++i) {
      const auto& timeline = timelines[i]; const int frame = timeline.locate(time, cursors ? cursors[i] : 0);
      if (cursors) cursors[i] = frame;
      if (frame >= 0) pose[timeline.channel] = timeline.value(time, frame);
    }
    return;
  }
  for (std::size_t i = 0; i < timelines.size(); ++i) {
    const auto& timeline = timelines[i]; const int frame = timeline.locate(time, cursors ? cursors[i] : 0);
    if (cursors) cursors[i] = frame;
    if (frame < 0) continue;
    const int channel = timeline.channel; const double value = timeline.value(time, frame);
    pose[channel] = is_discrete(timeline.kind) ? value : additive ? pose[channel] + (value - setup[channel]) * alpha :
      mix_value(pose[channel], value, alpha, timeline.kind);
  }
}

}
