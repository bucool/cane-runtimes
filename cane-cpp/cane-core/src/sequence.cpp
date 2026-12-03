#include <cane/animation.hpp>
#include <cane/attachments.hpp>
#include <algorithm>
#include <cmath>

namespace cane {

SequenceTimeline::SequenceTimeline(int slot, std::shared_ptr<const Sequence> sequence, std::vector<SequenceKey> keys)
    : slot(slot), sequence(std::move(sequence)), keys(std::move(keys)), timing(0, {}) {
  std::vector<Key> input;
  for (std::size_t i = 0; i < this->keys.size(); ++i) input.push_back({this->keys[i].time, static_cast<double>(i)});
  timing = Timeline(0, input, ChannelKind::discrete);
}

int SequenceTimeline::value(double time, int key) const {
  const auto& k = keys[static_cast<std::size_t>(timing.value(time, key))];
  const int count = static_cast<int>(sequence->frames.size());
  if (k.mode == SequenceMode::hold) return k.index;
  const double index = k.index + (k.delay > 0 ? std::floor((time - k.time) / k.delay + 1e-9) : 0);
  if (k.mode == SequenceMode::once) return static_cast<int>(std::min(double(count - 1), index));
  if (k.mode == SequenceMode::once_reverse) return static_cast<int>(std::max(0.0, count - 1 - index));
  const int loop = static_cast<int>(std::fmod(std::fmod(index, count) + count, count));
  if (k.mode == SequenceMode::loop) return loop;
  if (k.mode == SequenceMode::loop_reverse) return count - 1 - loop;
  const int period = count * 2 - 2;
  if (period == 0) return 0;
  const double phase = index + (k.mode == SequenceMode::ping_pong_reverse ? count - 1 : 0);
  const int frame = static_cast<int>(std::fmod(std::fmod(phase, period) + period, period));
  return frame < count ? frame : period - frame;
}

DrawOrderGroup::DrawOrderGroup(std::vector<int> slots, int slot_count) : slots(std::move(slots)), members(slot_count) {
  std::sort(this->slots.begin(), this->slots.end());
  for (int slot : this->slots) members[slot] = 1;
}
void DrawOrderGroup::reorder(std::vector<int>& out, const std::vector<int>& order) const {
  std::size_t k = 0;
  for (auto& slot : out) if (k < order.size() && members[slot]) slot = order[k++];
}
DrawOrderTimeline::DrawOrderTimeline(std::vector<int> slots, int slot_count, std::vector<DrawOrderKey> keys)
    : group(std::move(slots), slot_count), keys(std::move(keys)), timing(0, {}) {
  std::vector<Key> input;
  for (std::size_t i = 0; i < this->keys.size(); ++i) input.push_back({this->keys[i].time, static_cast<double>(i)});
  timing = Timeline(0, input, ChannelKind::discrete);
}
void DrawOrderTimeline::apply(std::vector<int>& out, int key) const {
  group.reorder(out, keys[static_cast<std::size_t>(timing.value(timing.time(key), key))].order);
}

}
