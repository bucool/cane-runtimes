#pragma once

#include <cane/animation.hpp>
#include <cane/attachments.hpp>
#include <limits>

namespace cane {

class Skeleton;
struct TrackEntry {
  const std::shared_ptr<const Animation> animation;
  bool loop, additive = false, reverse = false, shortest_rotation = false;
  double time = 0, speed = 1, alpha = 1, start = 0, end, mix_time = 0, mix_duration;
  double event_threshold = 0, attachment_threshold = 0, alpha_attachment_threshold = 0, draw_order_threshold = 0;
  double delay = 0, track_end = std::numeric_limits<double>::infinity();
  std::shared_ptr<const Timeline> mix_curve;
  TrackEntry(std::shared_ptr<const Animation> animation, bool loop, double mix_duration);
  double sample_time() const;
  double mix() const;
  void seek(double time, bool emit_events = false);
  void reset_rotation_directions() { ++rotation_version; }

  // Evaluation cursors and event clock are instance state, not shared animation data.
  std::vector<int> cursors, deform_cursors, sequence_cursors, order_cursors;
  std::uint64_t rotation_version = 0;
  double event_time = -std::numeric_limits<double>::epsilon();
};
enum class EventType { start, interrupt, end, dispose, complete, event };
struct RuntimeEvent {
  EventType type;
  int track;
  std::shared_ptr<TrackEntry> entry;
  const EventKey* key = nullptr; // Kept alive by entry->animation.
};
struct QueuedEntry { std::shared_ptr<TrackEntry> entry; double delay; };
struct AnimationTrack;

class AnimationState {
public:
  double speed = 1;
  // Consume in order and clear; evaluation never calls host code.
  std::vector<RuntimeEvent> events;
  AnimationState();
  ~AnimationState();
  std::shared_ptr<TrackEntry> current(std::size_t track) const;
  std::size_t track_count() const { return tracks_.size(); }
  const std::vector<QueuedEntry>& queued(std::size_t track) const;
  bool remove_queued(std::size_t track, std::size_t index);
  std::shared_ptr<TrackEntry> set(std::size_t track, std::shared_ptr<const Animation> animation, bool loop = false, double mix = 0);
  std::shared_ptr<TrackEntry> add(std::size_t track, std::shared_ptr<const Animation> animation, bool loop = false, double delay = -1, double mix = 0);
  void clear(std::size_t track);
  void update(double delta);
  void apply(Skeleton& skeleton);
  void apply_pose(double* pose, const double* setup);

private:
  struct DeformTarget {
    int slot; std::shared_ptr<const Geometry> geometry;
    bool operator==(const DeformTarget& b) const { return slot == b.slot && geometry == b.geometry; }
  };
  struct SequenceTarget {
    int slot; std::shared_ptr<const Sequence> sequence;
    bool operator==(const SequenceTarget& b) const { return slot == b.slot && sequence == b.sequence; }
  };
  std::vector<std::unique_ptr<AnimationTrack>> tracks_;
  std::vector<int> owned_, reset_once_, physics_resets_;
  std::vector<DeformTarget> owned_deforms_, reset_deforms_;
  std::vector<SequenceTarget> owned_sequences_, reset_sequences_;
  std::vector<std::shared_ptr<const DrawOrderGroup>> owned_orders_, reset_orders_;
  bool skin_tracks_ = false;
  void emit(EventType type, std::size_t track, const std::shared_ptr<TrackEntry>& entry);
  void finish(std::size_t track, const std::shared_ptr<TrackEntry>& entry);
  void bind_channels();
};

}
