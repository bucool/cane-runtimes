#include <cane/state.hpp>
#include <cane/skeleton.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace cane {

TrackEntry::TrackEntry(std::shared_ptr<const Animation> animation, bool loop, double mix_duration)
    : animation(std::move(animation)), loop(loop), end(this->animation ? this->animation->duration : 0), mix_duration(mix_duration),
      cursors(this->animation ? this->animation->timelines.size() : 0),
      deform_cursors(this->animation ? this->animation->deforms.size() : 0),
      sequence_cursors(this->animation ? this->animation->sequences.size() : 0),
      order_cursors(this->animation ? this->animation->draw_orders.size() : 0) {
  if (!this->animation) track_end = mix_duration;
}
double TrackEntry::sample_time() const {
  const double duration = std::max(0.0, end - start);
  const double t = loop && duration > 0 ? std::fmod(std::fmod(time, duration) + duration, duration) : std::max(0.0, std::min(duration, time));
  return reverse ? start + duration - t : start + t;
}
double TrackEntry::mix() const {
  if (delay > 0) return 0;
  const double ratio = mix_duration == 0 ? 1 : std::clamp(mix_time / mix_duration, 0.0, 1.0);
  const int key = mix_curve ? mix_curve->locate(ratio) : -1;
  return key >= 0 ? mix_curve->value(ratio, key) : ratio;
}
void TrackEntry::seek(double value, bool emit_events) {
  time = value; reset_rotation_directions(); if (!emit_events) event_time = value;
}

struct DeformBinding {
  int slot; std::shared_ptr<const Geometry> geometry;
  std::vector<int> timelines;
  std::size_t first;
  bool lower = false;
};
struct AnimationTrack {
  std::vector<std::shared_ptr<TrackEntry>> entries, bound_entries;
  std::vector<QueuedEntry> queue;
  std::vector<ChannelBinding> bindings;
  std::vector<std::uint8_t> lower;
  std::vector<double> rotations, times, mixes;
  std::vector<DeformBinding> deforms;

  void bind() {
    auto previous = std::move(bindings); auto history = std::move(rotations);
    std::vector<const Animation*> animations; for (const auto& e : entries) animations.push_back(e->animation.get());
    bindings = bind_timelines(animations); lower.assign(bindings.size(), 0);
    if (!history.empty()) {
      std::unordered_map<int, std::size_t> channels;
      for (std::size_t i = 0; i < previous.size(); ++i) channels.emplace(previous[i].channel, i);
      rotations.assign(bindings.size() * entries.size() * 3, std::numeric_limits<double>::quiet_NaN());
      for (std::size_t b = 0; b < bindings.size(); ++b) {
        const auto old = channels.find(bindings[b].channel); if (old == channels.end()) continue;
        for (std::size_t e = 0; e < entries.size(); ++e) {
          const auto found = std::find(bound_entries.begin(), bound_entries.end(), entries[e]); if (found == bound_entries.end()) continue;
          const auto from = (old->second * bound_entries.size() + (found - bound_entries.begin())) * 3, to = (b * entries.size() + e) * 3;
          std::copy_n(history.data() + from, 3, rotations.data() + to);
        }
      }
    } else rotations.clear();
    deforms.clear();
    for (std::size_t e = 0; e < entries.size(); ++e) if (const auto& animation = entries[e]->animation) {
      for (std::size_t t = 0; t < animation->deforms.size(); ++t) {
        const auto& timeline = animation->deforms[t];
        auto binding = std::find_if(deforms.begin(), deforms.end(), [&](const auto& b) { return b.slot == timeline.slot && b.geometry == timeline.geometry; });
        if (binding == deforms.end()) {
          deforms.push_back({timeline.slot, timeline.geometry, std::vector<int>(entries.size(), -1), e});
          binding = deforms.end() - 1;
        }
        binding->timelines[e] = static_cast<int>(t);
      }
    }
    times.resize(entries.size()); mixes.resize(entries.size()); bound_entries = entries;
  }
  double blend(std::size_t b, std::size_t index, double from, double to, double alpha, bool incoming = true) {
    const auto& binding = bindings[b]; const auto& entry = *entries[index];
    if (binding.kind == ChannelKind::angle && entry.shortest_rotation && !lower[b] && index == static_cast<std::size_t>(binding.first)) return from + (to - from) * alpha;
    if (binding.kind != ChannelKind::angle || entry.shortest_rotation || alpha == 0 || alpha == 1) return mix_value(from, to, alpha, binding.kind, incoming);
    if (rotations.empty()) rotations.assign(bindings.size() * entries.size() * 3, std::numeric_limits<double>::quiet_NaN());
    auto* history = rotations.data() + (b * entries.size() + index) * 3;
    if (history[2] != static_cast<double>(entry.rotation_version)) {
      history[0] = history[1] = std::numeric_limits<double>::quiet_NaN(); history[2] = static_cast<double>(entry.rotation_version);
    }
    const double raw = rotation_delta(to - from), turn = std::isnan(history[0]) ? raw : history[1] + wrap_angle(raw - history[0]);
    history[0] = raw; history[1] = turn; return from + turn * alpha;
  }
  double contribution(const std::vector<int>& timelines, std::size_t index, bool discrete = false) const {
    const auto& entry = *entries[index]; double alpha = entry.alpha * mixes[index];
    if (index + 1 < entries.size()) {
      const auto& next = *entries[index + 1]; const double mix = mixes[index + 1];
      if (!entry.additive && !discrete && !next.additive && timelines[index + 1] >= 0) {
        const double keep = 1 - mix * next.alpha;
        if (keep > 0) alpha *= (1 - mix) / keep;
        for (std::size_t later = index + 2; later < entries.size(); ++later)
          if (entries[later]->additive || timelines[later] < 0) { alpha *= 1 - mixes[later]; break; }
      } else alpha *= 1 - mix;
    }
    return alpha;
  }
};

namespace {
template<class T> bool contains(const std::vector<T>& values, const T& value) { return std::find(values.begin(), values.end(), value) != values.end(); }
template<class T> void add_unique(std::vector<T>& values, const T& value) { if (!contains(values, value)) values.push_back(value); }

void collect_events(const std::shared_ptr<TrackEntry>& handle, int track, double previous, bool keys_enabled, std::vector<RuntimeEvent>& output) {
  const auto& e = *handle; if (e.time < previous) return;
  const double duration = std::max(0.0, e.end - e.start);
  const double start = duration > 0 && e.loop ? std::floor(std::max(0.0, previous) / duration) : 0;
  const double end = duration > 0 && e.loop ? std::floor(std::max(0.0, e.time) / duration) : 0;
  for (double cycle = start; cycle <= end; ++cycle) {
    if (keys_enabled && e.animation) for (std::size_t i = 0; i < e.animation->events.size(); ++i) {
      const auto& key = e.animation->events[e.reverse ? e.animation->events.size() - 1 - i : i];
      if (key.time < e.start || key.time > e.end) continue;
      const double phase = e.reverse ? e.end - key.time : key.time - e.start, occurrence = cycle * duration + phase;
      if (occurrence > previous && occurrence <= e.time) output.push_back({EventType::event, track, handle, &key});
    }
    const double complete = (cycle + 1) * duration;
    if (complete > previous && complete <= e.time && (duration > 0 || cycle == 0)) output.push_back({EventType::complete, track, handle});
  }
}
void collect_physics_resets(const TrackEntry& e, double previous, std::vector<int>& output) {
  if (e.time < previous || !e.animation) return;
  const double duration = std::max(0.0, e.end - e.start);
  for (const auto& key : e.animation->physics_resets) {
    if (key.time < e.start || key.time > e.end) continue;
    const double phase = e.reverse ? e.end - key.time : key.time - e.start;
    const double occurrence = e.loop && duration > 0 ? phase + std::max(0.0, std::floor((previous - phase) / duration) + 1) * duration : phase;
    if (occurrence > previous && occurrence <= e.time) add_unique(output, key.constraint);
  }
}
}

AnimationState::AnimationState() = default;
AnimationState::~AnimationState() = default;
std::shared_ptr<TrackEntry> AnimationState::current(std::size_t track) const {
  return track < tracks_.size() && !tracks_[track]->entries.empty() ? tracks_[track]->entries.back() : nullptr;
}
const std::vector<QueuedEntry>& AnimationState::queued(std::size_t track) const {
  static const std::vector<QueuedEntry> empty;
  return track < tracks_.size() ? tracks_[track]->queue : empty;
}
bool AnimationState::remove_queued(std::size_t track, std::size_t index) {
  if (track >= tracks_.size() || index >= tracks_[track]->queue.size()) return false;
  auto& queue = tracks_[track]->queue; emit(EventType::dispose, track, queue[index].entry);
  queue.erase(queue.begin() + index); return true;
}
void AnimationState::emit(EventType type, std::size_t track, const std::shared_ptr<TrackEntry>& entry) { events.push_back({type, static_cast<int>(track), entry}); }
void AnimationState::finish(std::size_t track, const std::shared_ptr<TrackEntry>& entry) { emit(EventType::end, track, entry); emit(EventType::dispose, track, entry); }
std::shared_ptr<TrackEntry> AnimationState::set(std::size_t track, std::shared_ptr<const Animation> animation, bool loop, double mix) {
  while (tracks_.size() <= track) tracks_.push_back(std::make_unique<AnimationTrack>());
  auto& target = *tracks_[track]; auto entry = std::make_shared<TrackEntry>(std::move(animation), loop, mix);
  if (!target.entries.empty()) emit(EventType::interrupt, track, target.entries.back());
  for (const auto& queued : target.queue) emit(EventType::dispose, track, queued.entry);
  target.queue.clear();
  if (mix == 0) { for (const auto& old : target.entries) finish(track, old); target.entries.clear(); }
  target.entries.push_back(entry); target.bind(); bind_channels(); emit(EventType::start, track, entry);
  return entry;
}
std::shared_ptr<TrackEntry> AnimationState::add(std::size_t track, std::shared_ptr<const Animation> animation, bool loop, double delay, double mix) {
  const auto current = this->current(track); if (!current) return set(track, std::move(animation), loop, mix);
  auto& target = *tracks_[track]; const auto previous = target.queue.empty() ? current : target.queue.back().entry;
  auto entry = std::make_shared<TrackEntry>(std::move(animation), loop, mix);
  if (delay < 0) {
    const double duration = previous->end - previous->start;
    const double complete = previous->loop && duration > 0 ? (std::floor(previous->time / duration) + 1) * duration : duration;
    delay = std::max(0.0, complete - mix * previous->speed);
  }
  target.queue.push_back({entry, delay}); return entry;
}
void AnimationState::clear(std::size_t track) {
  if (track >= tracks_.size()) return;
  auto& target = *tracks_[track];
  for (const auto& old : target.entries) finish(track, old);
  for (const auto& queued : target.queue) emit(EventType::dispose, track, queued.entry);
  target.entries.clear(); target.queue.clear(); target.bind(); bind_channels();
}
void AnimationState::bind_channels() {
  skin_tracks_ = false;
  std::unordered_set<int> next; std::vector<int> owned;
  std::vector<DeformTarget> deforms; std::vector<SequenceTarget> sequences;
  std::vector<std::shared_ptr<const DrawOrderGroup>> orders;
  for (auto& target : tracks_) {
    auto& track = *target;
    for (std::size_t i = 0; i < track.bindings.size(); ++i) {
      const int channel = track.bindings[i].channel; const bool inserted = next.insert(channel).second;
      track.lower[i] = !inserted; if (inserted) owned.push_back(channel);
    }
    for (auto& binding : track.deforms) {
      const DeformTarget value{binding.slot, binding.geometry}; binding.lower = contains(deforms, value);
      if (!binding.lower) deforms.push_back(value);
    }
    for (const auto& entry : track.entries) if (const auto& a = entry->animation) {
      skin_tracks_ |= !a->skins.empty();
      for (const auto& t : a->sequences) add_unique(sequences, SequenceTarget{t.slot, t.sequence});
      for (const auto& t : a->draw_orders) add_unique(orders, std::shared_ptr<const DrawOrderGroup>(a, &t.group));
    }
  }
  for (int channel : owned_) if (!next.count(channel)) add_unique(reset_once_, channel);
  owned_ = std::move(owned);
  for (const auto& old : owned_deforms_) if (!contains(deforms, old)) reset_deforms_.push_back(old);
  for (const auto& old : owned_sequences_) if (!contains(sequences, old)) reset_sequences_.push_back(old);
  for (const auto& old : owned_orders_) if (!contains(orders, old)) reset_orders_.push_back(old);
  owned_deforms_ = std::move(deforms); owned_sequences_ = std::move(sequences); owned_orders_ = std::move(orders);
}
void AnimationState::update(double delta) {
  delta *= speed; bool changed = false;
  for (std::size_t index = 0; index < tracks_.size(); ++index) {
    auto& track = *tracks_[index];
    for (std::size_t i = 0; i < track.entries.size(); ++i) {
      auto& e = *track.entries[i]; const auto* next = i + 1 < track.entries.size() ? track.entries[i + 1].get() : nullptr;
      const double elapsed = e.delay > 0 ? std::max(0.0, delta - e.delay) : delta; e.delay = std::max(0.0, e.delay - delta);
      if (!next || next->delay > 0 || next->mix_time < next->mix_duration) e.time += elapsed * e.speed;
      e.mix_time += elapsed;
    }
    bool rebound = false;
    while (!track.queue.empty()) {
      const auto current = track.entries.back(); const auto queued = track.queue.front();
      if (current->time < queued.delay || current->speed <= 0) break;
      const double elapsed = (current->time - queued.delay) / current->speed, active = std::max(0.0, elapsed - queued.entry->delay);
      queued.entry->delay = std::max(0.0, queued.entry->delay - elapsed);
      track.queue.erase(track.queue.begin()); queued.entry->time = active * queued.entry->speed; queued.entry->mix_time = active;
      track.entries.push_back(queued.entry); rebound = true; emit(EventType::interrupt, index, current); emit(EventType::start, index, queued.entry);
    }
    for (std::size_t i = 0; i < track.entries.size(); ++i) {
      auto& e = *track.entries[i]; const auto* next = i + 1 < track.entries.size() ? track.entries[i + 1].get() : nullptr;
      if (e.delay > 0) continue;
      collect_events(track.entries[i], static_cast<int>(index), e.event_time, !next || next->delay > 0 || next->mix() < e.event_threshold, events);
      collect_physics_resets(e, e.event_time, physics_resets_); e.event_time = e.time;
    }
    if (track.entries.size() > 1 && std::all_of(track.entries.begin() + 1, track.entries.end(),
        [](const auto& e) { return e->delay == 0 && e->mix_time >= e->mix_duration; })) {
      for (std::size_t i = 0; i + 1 < track.entries.size(); ++i) finish(index, track.entries[i]);
      track.entries.erase(track.entries.begin(), track.entries.end() - 1); rebound = true;
    }
    const auto current = track.entries.empty() ? nullptr : track.entries.back();
    if (current && current->delay == 0 && current->time >= current->track_end && track.queue.empty()) {
      for (const auto& e : track.entries) finish(index, e);
      track.entries.clear(); rebound = true;
    }
    if (rebound) { track.bind(); changed = true; }
  }
  if (changed) bind_channels();
}
void AnimationState::apply_pose(double* pose, const double* setup) {
  for (int channel : reset_once_) pose[channel] = setup[channel]; reset_once_.clear();
  for (auto& target : tracks_) {
    auto& track = *target;
    for (std::size_t i = 0; i < track.entries.size(); ++i) { track.times[i] = track.entries[i]->sample_time(); track.mixes[i] = i == 0 ? 1 : track.entries[i]->mix(); }
    if (track.entries.size() == 1) {
      auto& e = *track.entries[0];
      if (e.delay == 0 && e.alpha == 1 && !e.additive && e.alpha_attachment_threshold == 0) {
        const double time = track.times[0];
        for (std::size_t b = 0; b < track.bindings.size(); ++b) {
          const auto& binding = track.bindings[b]; const int index = binding.timelines[0]; const auto& timeline = e.animation->timelines[index];
          const int key = timeline.locate(time, e.cursors[index]); e.cursors[index] = key;
          if (key >= 0) pose[binding.channel] = timeline.value(time, key);
          else if (!track.lower[b]) pose[binding.channel] = setup[binding.channel];
        }
        continue;
      }
    }
    for (std::size_t b = 0; b < track.bindings.size(); ++b) {
      const auto& binding = track.bindings[b]; const bool lower = track.lower[b] != 0;
      double value = (lower ? pose : setup)[binding.channel];
      for (std::size_t i = 0; i < track.entries.size(); ++i) {
        auto& e = *track.entries[i]; const int index = binding.timelines[i]; if (e.delay > 0 || index < 0) continue;
        const bool outgoing = i + 1 < track.entries.size() && track.entries[i + 1]->delay == 0;
        const double alpha = track.contribution(binding.timelines, i, is_discrete(binding.kind));
        const auto& timeline = e.animation->timelines[index]; const double time = track.times[i];
        const int key = timeline.locate(time, e.cursors[index]); e.cursors[index] = key;
        if (key < 0) {
          if (!lower && !is_discrete(binding.kind) && !e.additive) value = i == static_cast<std::size_t>(binding.first) ? setup[binding.channel] :
            track.blend(b, i, value, setup[binding.channel], alpha, false);
          continue;
        }
        const double sample = timeline.value(time, key);
        if (is_discrete(binding.kind)) {
          if ((!outgoing || track.mixes[i + 1] < e.attachment_threshold) && (binding.kind != ChannelKind::attachment || alpha >= e.alpha_attachment_threshold)) value = sample;
        } else if (e.additive) value += (sample - setup[binding.channel]) * alpha;
        else value = track.blend(b, i, value, sample, alpha, !outgoing);
      }
      pose[binding.channel] = value;
    }
  }
}
void AnimationState::apply(Skeleton& skeleton) {
  apply_pose(skeleton.pose.data(), skeleton.data->setup.data());
  if (skin_tracks_ || skeleton.animation_skin() != -2) {
    int skin = -2;
    for (const auto& target : tracks_) {
      const auto& track = *target;
      for (std::size_t i = 0; i < track.entries.size(); ++i) {
        const auto& e = *track.entries[i]; if (e.delay > 0) continue;
        const bool outgoing = i + 1 < track.entries.size() && track.entries[i + 1]->delay == 0;
        const double mix = outgoing ? track.mixes[i + 1] : 0;
        if ((outgoing && mix >= e.attachment_threshold) || e.alpha * track.mixes[i] * (1 - mix) < e.alpha_attachment_threshold || !e.animation) continue;
        const auto& keys = e.animation->skins;
        const auto key = std::upper_bound(keys.begin(), keys.end(), track.times[i], [](double time, const SkinKey& k) { return time < k.time; });
        if (key != keys.begin()) skin = (key - 1)->skin;
      }
    }
    skeleton.set_animation_skin(skin);
  }
  for (int index : physics_resets_) {
    if (index < 0) {
      for (std::size_t i = 0; i < skeleton.active_constraints.size(); ++i)
        if (skeleton.active_constraints[i]) if (auto* p = skeleton.physics(static_cast<int>(i))) p->reset();
    } else if (skeleton.active_constraints[index]) if (auto* p = skeleton.physics(index)) p->reset();
  }
  physics_resets_.clear();
  auto& frame = skeleton.frame;
  for (const auto& group : reset_orders_) group->reorder(frame.order, group->slots); reset_orders_.clear();
  for (const auto& group : owned_orders_) group->reorder(frame.order, group->slots);
  for (auto& target : tracks_) {
    auto& track = *target;
    for (std::size_t i = 0; i < track.entries.size(); ++i) {
      auto& e = *track.entries[i]; if (e.delay > 0 || !e.animation) continue;
      for (std::size_t t = 0; t < e.animation->draw_orders.size(); ++t) {
        const auto& timeline = e.animation->draw_orders[t];
        if (i + 1 < track.entries.size() && track.entries[i + 1]->delay == 0 &&
            (timeline.group.slots.size() != frame.order.size() || track.mixes[i + 1] >= e.draw_order_threshold)) continue;
        const int key = timeline.timing.locate(track.times[i], e.order_cursors[t]); e.order_cursors[t] = key;
        if (key >= 0) timeline.apply(frame.order, key);
      }
    }
  }
  auto resolve = [&](int slot) -> AttachmentState& {
    frame.resolve(slot, static_cast<int>(skeleton.pose[skeleton.data->slot_offset + slot * 8]), true);
    return frame.pose_slot(slot);
  };
  for (const auto& target : reset_sequences_) { auto& slot = resolve(target.slot); if (slot.sequence == target.sequence) slot.sequence_index = -1; }
  reset_sequences_.clear();
  for (const auto& target : owned_sequences_) { auto& slot = resolve(target.slot); if (slot.sequence == target.sequence) slot.sequence_index = -1; }
  for (auto& target : tracks_) {
    auto& track = *target; int i = static_cast<int>(track.entries.size()) - 1;
    while (i >= 0 && track.entries[i]->delay > 0) --i;
    if (i < 0) continue;
    auto& e = *track.entries[i]; if (!e.animation) continue;
    for (std::size_t t = 0; t < e.animation->sequences.size(); ++t) {
      const auto& timeline = e.animation->sequences[t]; auto& slot = frame.pose_slot(timeline.slot);
      if (slot.sequence != timeline.sequence || slot.attachment < 0) continue;
      const double time = track.times[i]; const int key = timeline.timing.locate(time, e.sequence_cursors[t]); e.sequence_cursors[t] = key;
      if (key >= 0) slot.sequence_index = timeline.value(time, key);
    }
  }
  auto reset_deform = [&](const DeformTarget& target) {
    if (resolve(target.slot).geometry == target.geometry) { auto& values = *frame.deform(target.slot); std::fill(values.begin(), values.end(), 0.0); }
  };
  for (const auto& target : reset_deforms_) reset_deform(target); reset_deforms_.clear();
  for (const auto& target : owned_deforms_) reset_deform(target);
  for (auto& target : tracks_) {
    auto& track = *target;
    for (const auto& binding : track.deforms) {
      if (frame.pose_slot(binding.slot).geometry != binding.geometry) continue;
      auto& out = *frame.deform(binding.slot);
      for (std::size_t i = 0; i < track.entries.size(); ++i) {
        auto& e = *track.entries[i]; const int index = binding.timelines[i]; if (e.delay > 0 || index < 0) continue;
        const auto& timeline = e.animation->deforms[index]; const double time = track.times[i];
        const int key = timeline.timing.locate(time, e.deform_cursors[index]); e.deform_cursors[index] = key;
        const double alpha = track.contribution(binding.timelines, i);
        if (key >= 0) timeline.apply(out, time, key, alpha, e.additive);
        else if (!binding.lower && !e.additive) { const double retain = i == binding.first ? 0 : 1 - alpha; for (auto& v : out) v *= retain; }
      }
    }
  }
}

}
