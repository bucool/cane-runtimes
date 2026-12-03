#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace cane {

enum class ChannelKind { number, angle, scale, discrete, attachment };
enum class CurveKind { linear, stepped, normalized, value };
struct Key {
  double time = 0, value = 0;
  CurveKind curve = CurveKind::linear;
  std::array<double, 4> controls{};
};

bool is_discrete(ChannelKind kind);
double rotation_delta(double value);
double mix_value(double from, double to, double alpha, ChannelKind kind, bool incoming = true);

class Timeline {
public:
  int channel = 0;
  ChannelKind kind = ChannelKind::number;

  Timeline(int channel, const std::vector<Key>& keys, ChannelKind kind = ChannelKind::number);
  Timeline(int channel, std::shared_ptr<const std::vector<double>> pool,
           std::size_t offset, int count, int stride, ChannelKind kind = ChannelKind::number);
  int locate(double time, int cursor = 0) const;
  double value(double time, int cursor) const;
  int size() const { return count_; }
  double time(int key) const { return (*pool_)[offset_ + key]; }
  double duration() const { return count_ ? time(count_ - 1) : 0; }

private:
  std::shared_ptr<const std::vector<double>> pool_;
  std::size_t offset_ = 0;
  int count_ = 0, stride_ = 8;
};

class Geometry;
struct Sequence;
struct DeformKey {
  double time;
  std::vector<double> vertices;
  CurveKind curve = CurveKind::linear;
  std::array<double, 4> controls{};
};
struct DeformOffset { Timeline timing; std::vector<double> direction; };
class DeformTimeline {
public:
  int slot;
  std::shared_ptr<const Geometry> geometry;
  Timeline timing;
  std::vector<std::uint32_t> frames;
  std::vector<std::vector<double>> vertices;
  std::optional<DeformOffset> offset;
  DeformTimeline(int slot, std::shared_ptr<const Geometry> geometry, const std::vector<DeformKey>& keys);
  DeformTimeline(int slot, std::shared_ptr<const Geometry> geometry, Timeline timing,
                 std::vector<std::uint32_t> frames, std::vector<std::vector<double>> vertices,
                 std::optional<DeformOffset> offset = {});
  void apply(std::vector<double>& out, double time, int key, double alpha, bool additive) const;
};
enum class SequenceMode { hold, once, loop, ping_pong, once_reverse, loop_reverse, ping_pong_reverse };
struct SequenceKey { double time; int index; SequenceMode mode; double delay; };
class SequenceTimeline {
public:
  int slot;
  std::shared_ptr<const Sequence> sequence;
  std::vector<SequenceKey> keys;
  Timeline timing;
  SequenceTimeline(int slot, std::shared_ptr<const Sequence> sequence, std::vector<SequenceKey> keys);
  int value(double time, int key) const;
};
struct DrawOrderKey { double time; std::vector<int> order; };
struct DrawOrderGroup {
  std::vector<int> slots;
  std::vector<std::uint8_t> members;
  DrawOrderGroup(std::vector<int> slots, int slot_count);
  void reorder(std::vector<int>& out, const std::vector<int>& order) const;
};
class DrawOrderTimeline {
public:
  DrawOrderGroup group;
  std::vector<DrawOrderKey> keys;
  Timeline timing;
  DrawOrderTimeline(std::vector<int> slots, int slot_count, std::vector<DrawOrderKey> keys);
  void apply(std::vector<int>& out, int key) const;
};

struct EventKey {
  double time = 0;
  std::string name;
  int integer = 0;
  double number = 0;
  std::string text, audio;
  double volume = 1, balance = 0;
};
struct PhysicsResetKey { double time; int constraint; }; // -1 addresses all active Physics constraints.
struct SkinKey { double time; int skin; }; // -1 selects default bindings.
struct ChannelBinding {
  int channel;
  ChannelKind kind;
  std::vector<int> timelines;
  int first;
};
struct AnimationOptions {
  std::optional<double> duration;
  std::vector<EventKey> events;
  std::vector<DeformTimeline> deforms;
  std::vector<SequenceTimeline> sequences;
  std::vector<DrawOrderTimeline> draw_orders;
  std::vector<PhysicsResetKey> physics_resets;
  std::vector<SkinKey> skins;
};
class Animation {
public:
  std::string name;
  std::vector<Timeline> timelines;
  std::vector<EventKey> events;
  std::vector<DeformTimeline> deforms;
  std::vector<SequenceTimeline> sequences;
  std::vector<DrawOrderTimeline> draw_orders;
  std::vector<PhysicsResetKey> physics_resets;
  std::vector<SkinKey> skins;
  std::vector<ChannelBinding> bindings;
  double duration;
  Animation(std::string name, std::vector<Timeline> timelines, AnimationOptions options = {});
  void apply(double* pose, const double* setup, double time, double alpha = 1, bool additive = false,
             bool loop = false, int* cursors = nullptr) const;
};
std::vector<ChannelBinding> bind_timelines(const std::vector<const Animation*>& animations);

}
