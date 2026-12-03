#include "solvers.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

namespace cane {

Skeleton::Skeleton(std::shared_ptr<const SkeletonData> data)
    : data(std::move(data)), pose(this->data->setup), world(this->data->parents.size() * 6),
      frame(this->data->appearance, this->data->slider_slots, this->data->slider_order),
      active_bones(this->data->parents.size()), active_constraints(this->data->constraints.size()),
      working_(this->data->constraints.empty() ? 0 : pose.size()),
      local_bases_(this->data->parents.size() * 9, std::numeric_limits<double>::quiet_NaN()),
      dirty_local_(this->data->parents.size()), sliders_(this->data->constraints.size()), paths_(sliders_.size()), physics_(sliders_.size()) {
  std::size_t longest = 0;
  for (std::size_t i = 0; i < this->data->constraints.size(); ++i) {
    const auto& c = this->data->constraints[i].content;
    if (const auto* slider = std::get_if<Slider>(&c)) sliders_[i] = std::make_unique<SliderState>(*slider->animation);
    if (const auto* path = std::get_if<Path>(&c)) paths_[i] = std::make_unique<PathState>(path->bones.size());
    if (std::holds_alternative<Physics>(c)) physics_[i] = std::make_unique<PhysicsState>();
    if (const auto* ik = std::get_if<Ik>(&c)) longest = std::max(longest, ik->bones.size());
  }
  if (longest > 2) ik_pose.resize(longest * 3);
  set_skins({}); update_world(0, PhysicsMode::reset); update_geometry();
}
Skeleton::~Skeleton() = default;

void Skeleton::setup_pose() { std::copy(data->setup.begin(), data->setup.end(), pose.begin()); frame.setup_pose(); }
void Skeleton::set_skins(std::vector<Skin> skins) {
  host_skins_ = std::move(skins); skin_override_ = -2;
  std::vector<const Skin*> selected; for (const auto& skin : host_skins_) selected.push_back(&skin);
  apply_skins(selected);
}
void Skeleton::set_animation_skin(int skin) {
  if (skin == skin_override_) return;
  skin_override_ = skin;
  std::vector<const Skin*> selected;
  if (skin == -2) for (const auto& s : host_skins_) selected.push_back(&s);
  if (skin >= 0) selected.push_back(&data->appearance.skins[skin]);
  apply_skins(selected);
}
void Skeleton::apply_skins(const std::vector<const Skin*>& skins) {
  const auto previous = active_constraints;
  frame.set_skins(skins);
  for (std::size_t i = 0; i < active_bones.size(); ++i) active_bones[i] = !data->skin_required[i];
  for (std::size_t i = 0; i < active_constraints.size(); ++i) active_constraints[i] = !data->constraints[i].skin_required;
  for (const auto* skin : skins) {
    for (int bone : skin->bones) for (int b = bone; b >= 0; b = data->parents[b]) active_bones[b] = 1;
    for (int c : skin->constraints) active_constraints[c] = 1;
  }
  for (std::size_t i = 0; i < active_constraints.size(); ++i) {
    const int source = std::visit([&](const auto& c) -> int {
      using T = std::decay_t<decltype(c)>;
      if constexpr (std::is_same_v<T, Ik>) return c.target;
      else if constexpr (std::is_same_v<T, Transform>) return c.source;
      else if constexpr (std::is_same_v<T, Path>) return data->appearance.slots[c.slot].bone;
      else if constexpr (std::is_same_v<T, Physics>) return c.bone;
      else return c.source ? c.source->bone : -1;
    }, data->constraints[i].content);
    if (source >= 0 && !active_bones[source]) active_constraints[i] = 0;
    if (active_constraints[i] && !previous[i] && physics_[i]) physics_[i]->reset();
  }
  for (std::size_t i = 0; i < frame.active.size(); ++i) frame.active[i] = active_bones[frame.data.slots[i].bone];
  rebuild_schedule();
}
int Skeleton::add_attachment(std::shared_ptr<const Attachment> attachment) {
  const int index = static_cast<int>(frame.attachments.size());
  const bool path = std::holds_alternative<PathAttachment>(attachment->content);
  frame.attachments.push_back(std::move(attachment));
  if (path) rebuild_schedule();
  return index;
}
void Skeleton::rebuild_schedule() {
  schedule_ = frame.attachments.size() == frame.data.attachments.size() ? data->schedule :
    constraint_schedule(data->parents, data->constraints, data->appearance, frame.attachments);
  schedule_.erase(std::remove_if(schedule_.begin(), schedule_.end(), [&](int step) {
    if (step >= 0) return !active_bones[step];
    const auto index = static_cast<std::size_t>(~step);
    return index < active_constraints.size() ? !active_constraints[index] : !active_bones[index - active_constraints.size()];
  }), schedule_.end());
}
void Skeleton::update_world(double delta) { update_world(delta, delta == 0 ? PhysicsMode::pose : PhysicsMode::update); }
void Skeleton::update_world(double delta, PhysicsMode mode) {
  if (!data->constraints.empty()) std::copy(pose.begin(), pose.end(), working_.begin());
  std::fill(dirty_local_.begin(), dirty_local_.end(), std::uint8_t{0});
  if (!data->slider_slots.empty() || data->slider_order) frame.begin_constraints(pose.data(), data->slot_offset);
  for (int step : schedule_) {
    if (step >= 0) update_bone(step);
    else if (static_cast<std::size_t>(~step) >= data->constraints.size()) ensure_local(~step - static_cast<int>(data->constraints.size()));
    else {
      const int i = ~step, offset = data->constraint_offsets[i];
      std::visit([&](const auto& c) {
        using T = std::decay_t<decltype(c)>;
        if constexpr (std::is_same_v<T, Ik>) solve_ik(*this, c, offset);
        else if constexpr (std::is_same_v<T, Transform>) solve_transform(*this, c, offset);
        else if constexpr (std::is_same_v<T, Slider>) solve_slider(*this, c, offset, *sliders_[i]);
        else if constexpr (std::is_same_v<T, Path>) solve_path(*this, c, offset, *paths_[i]);
        else solve_physics(*this, c, offset, *physics_[i], delta, mode);
      }, data->constraints[i].content);
    }
  }
}
void Skeleton::update_bone(int bone) { cane::update_bone(bone, data->parents[bone], working(), world.data(), local_bases_.data(), scale_x, scale_y, x, y); }
void Skeleton::sync_bone(int bone) {
  dirty_local_[bone] = 0;
  cane::sync_bone(bone, data->parents[bone], working(), world.data(), scale_x, scale_y, x, y);
}
void Skeleton::ensure_local(int bone) { if (dirty_local_[bone]) sync_bone(bone); }
const double* Skeleton::applied() {
  for (std::size_t i = 0; i < dirty_local_.size(); ++i) ensure_local(static_cast<int>(i));
  return working();
}
void Skeleton::update_geometry() { frame.update(working(), data->slot_offset, world.data(), tint, scale_x, scale_y); }
std::array<double, 4> Skeleton::slot_color(int slot) const {
  const auto* p = working() + data->slot_offset + slot * 8 + 1;
  return {p[0] * tint[0], p[1] * tint[1], p[2] * tint[2], p[3] * tint[3]};
}
PhysicsState* Skeleton::physics(int constraint) { return physics_[constraint].get(); }
std::optional<std::array<double, 6>> Skeleton::matched_transform_offsets(int constraint) {
  const auto* transform = std::get_if<Transform>(&data->constraints[constraint].content);
  return transform ? cane::matched_transform_offsets(*this, *transform) : std::nullopt;
}
std::optional<Skeleton::SliderSample> Skeleton::slider_sample(int constraint) const {
  const auto* state = sliders_[constraint].get();
  if (!active_constraints[constraint] || !state || !state->sampled) return std::nullopt;
  return SliderSample{state->source_value, state->time};
}
const std::vector<double>* Skeleton::path_points(int constraint) {
  const auto* state = paths_[constraint].get();
  return active_constraints[constraint] && state && state->point_count ? &paths_[constraint]->points() : nullptr;
}
bool Skeleton::path_sample_at(int constraint, double position, std::array<double, 3>& out) const {
  const auto* state = paths_[constraint].get(); const auto* path = std::get_if<Path>(&data->constraints[constraint].content);
  if (!active_constraints[constraint] || !state || !state->point_count || !path) return false;
  state->sample_point(position * (path->position_mode == PathPosition::percent ? state->total : 1), out); return true;
}
std::optional<std::pair<double, bool>> Skeleton::path_extent(int constraint) const {
  const auto* state = paths_[constraint].get();
  if (!active_constraints[constraint] || !state || !state->point_count) return std::nullopt;
  return std::pair<double, bool>{state->total, state->closed};
}
Point Skeleton::local_to_world(int bone, double px, double py) const { return cane::local_to_world(world.data(), bone, px, py); }
std::optional<Point> Skeleton::world_to_local(int bone, double px, double py) const { return cane::world_to_local(world.data(), bone, px, py); }
void Skeleton::attachment_vertices(int slot, int attachment, const double* deform, std::vector<float>& out) const {
  const auto& a = *frame.attachments[attachment]; out.resize(a.geometry->vertex_count() * 2);
  a.geometry->write_world(world.data(), frame.data.slots[slot].bone, deform, out.data());
  if (const auto* mesh = std::get_if<MeshAttachment>(&a.content)) place_vertices(*mesh, out, scale_x, scale_y);
}
double Skeleton::point_rotation(int bone, double rotation) const {
  const auto* w = world.data() + bone * 6; const double r = rotation * deg, c = std::cos(r), s = std::sin(r);
  return std::atan2(w[1] * c + w[3] * s, w[0] * c + w[2] * s) * rad;
}
std::optional<std::array<double, 3>> Skeleton::attachment_point(int slot, int attachment) const {
  const auto& a = *frame.attachments[attachment]; const auto* point = std::get_if<PointAttachment>(&a.content);
  if (!point) return std::nullopt;
  const int bone = frame.data.slots[slot].bone; Point position{};
  a.geometry->write_world(world.data(), bone, nullptr, position.data());
  return std::array<double, 3>{position[0], position[1], point_rotation(bone, point->rotation)};
}
std::optional<std::array<double, 3>> Skeleton::point(int slot) const {
  const auto& state = frame.slots[slot]; if (state.attachment < 0) return std::nullopt;
  const auto* point = std::get_if<PointAttachment>(&frame.attachments[state.attachment]->content);
  if (!point) return std::nullopt;
  return std::array<double, 3>{state.vertices[0], state.vertices[1], point_rotation(frame.data.slots[slot].bone, point->rotation)};
}

}
