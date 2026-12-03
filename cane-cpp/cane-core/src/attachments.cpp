#include <cane/attachments.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace cane {

const SequenceFrame& Sequence::frame(int index) const {
  return frames[std::max(0, std::min(static_cast<int>(frames.size()) - 1, index < 0 ? setup_index : index))];
}

void place_vertices(const MeshAttachment& mesh, std::vector<float>& vertices, double scale_x, double scale_y) {
  if (!mesh.placement) return;
  const double dx = (*mesh.placement)[0] * scale_x, dy = (*mesh.placement)[1] * scale_y;
  for (std::size_t i = 0; i < vertices.size(); i += 2) {
    vertices[i] = static_cast<float>(vertices[i] + dx); vertices[i + 1] = static_cast<float>(vertices[i + 1] + dy);
  }
}

Attachment region_attachment(std::string name, const AtlasRegion& r, double width, double height, double x, double y, double rotation) {
  const double left = (r.offset_x / r.original_width - .5) * width, bottom = (r.offset_y / r.original_height - .5) * height;
  const double right = left + r.width / r.original_width * width, top = bottom + r.height / r.original_height * height;
  std::vector<double> positions{left, bottom, right, bottom, right, top, left, top};
  const double angle = rotation * deg, cosine = std::cos(angle), sine = std::sin(angle);
  for (std::size_t i = 0; i < 8; i += 2) {
    const double px = positions[i], py = positions[i + 1];
    positions[i] = x + px * cosine - py * sine; positions[i + 1] = y + px * sine + py * cosine;
  }
  MeshAttachment mesh; mesh.texture = r.texture; mesh.indices = {0, 1, 2, 2, 3, 0};
  for (Point uv : {Point{0, 1}, Point{1, 1}, Point{1, 0}, Point{0, 0}}) {
    for (int turn = 0; turn < r.rotation; turn += 90) uv = {1 - uv[1], uv[0]};
    mesh.uvs.push_back(static_cast<float>(r.u + uv[0] * (r.u2 - r.u)));
    mesh.uvs.push_back(static_cast<float>(r.v + uv[1] * (r.v2 - r.v)));
  }
  return {std::move(name), std::make_shared<Geometry>(std::move(positions)), std::move(mesh)};
}

AttachmentFrame::AttachmentFrame(const Appearance& appearance, std::vector<int> constrained_slots, bool constrained_order)
    : data(appearance), attachments(data.attachments), slots(data.slots.size()), bindings(data.keys.size(), -1),
      overrides(data.slots.size(), -2), order(data.slots.size()), active(data.slots.size(), 1),
      constrained_slots_(std::move(constrained_slots)), local_slots_(data.slots.size()), constrained_order_(constrained_order) {
  std::iota(order.begin(), order.end(), 0);
  if (constrained_order) applied_order_ = order;
  for (int slot : constrained_slots_) local_slots_[slot] = std::make_unique<AttachmentState>();
  for (std::size_t i = 0; i < slots.size(); ++i) slots[i].draw.slot = static_cast<int>(i);
  draws.reserve(slots.size());
  set_skins({});
}

AttachmentState& AttachmentFrame::pose_slot(int i) { return local_slots_[i] ? *local_slots_[i] : slots[i]; }
const std::vector<int>& AttachmentFrame::applied_order() const { return constrained_order_ ? applied_order_ : order; }
std::vector<int>& AttachmentFrame::applied_order() { return constrained_order_ ? applied_order_ : order; }

void AttachmentFrame::set_skins(const std::vector<const Skin*>& skins) {
  std::fill(bindings.begin(), bindings.end(), -1);
  for (const auto& [key, attachment] : data.default_bindings) bindings[key] = attachment;
  for (const auto* skin : skins) for (const auto& [key, attachment] : skin->bindings) bindings[key] = attachment;
}

void AttachmentFrame::setup_pose() {
  std::fill(overrides.begin(), overrides.end(), -2);
  for (std::size_t i = 0; i < slots.size(); ++i) {
    order[i] = static_cast<int>(i); auto& state = pose_slot(static_cast<int>(i));
    std::fill(state.deform.begin(), state.deform.end(), 0); state.sequence_index = -1;
  }
}

std::vector<double>* AttachmentFrame::deform(int slot, bool applied) {
  auto& state = applied ? slots[slot] : pose_slot(slot);
  if (!state.geometry) return nullptr;
  if (state.deform.size() != state.geometry->positions.size()) state.deform.assign(state.geometry->positions.size(), 0);
  return &state.deform;
}

const Attachment* AttachmentFrame::resolve(int slot, int key, bool local) {
  auto& state = local ? pose_slot(slot) : slots[slot];
  const int override = overrides[slot];
  const int attachment = !active[slot] ? -1 : override == -2 ? (key < 0 ? -1 : bindings[key]) : override;
  state.attachment = attachment;
  if (attachment < 0) { state.geometry.reset(); state.sequence.reset(); state.sequence_index = -1; return nullptr; }
  const auto* result = attachments[attachment].get();
  const auto* mesh = std::get_if<MeshAttachment>(&result->content);
  const auto sequence = mesh ? mesh->sequence : nullptr;
  if (state.sequence != sequence) { state.sequence = sequence; state.sequence_index = -1; }
  auto geometry = result->geometry;
  if (sequence && sequence->frame(state.sequence_index).geometry) geometry = sequence->frame(state.sequence_index).geometry;
  if (state.geometry != geometry) {
    state.geometry = std::move(geometry); state.deform.clear();
    state.vertices.resize(state.geometry->vertex_count() * 2);
  }
  return result;
}

void AttachmentFrame::begin_constraints(const double* pose, int offset) {
  if (constrained_order_) applied_order_ = order;
  for (int slot : constrained_slots_) {
    resolve(slot, static_cast<int>(pose[offset + slot * 8]), true);
    const auto& from = pose_slot(slot); auto& to = slots[slot];
    to.attachment = from.attachment; to.geometry = from.geometry; to.sequence = from.sequence; to.sequence_index = from.sequence_index;
    to.deform = from.deform; to.vertices.resize(from.geometry ? from.geometry->vertex_count() * 2 : 0);
  }
}

void AttachmentFrame::update(const double* pose, int offset, const double* world, const std::array<double, 4>& tint,
                              double scale_x, double scale_y) {
  draws.clear(); clipper_.active = false;
  for (int index : applied_order()) {
    const auto& slot = data.slots[index]; auto& state = slots[index]; const auto* p = pose + offset + index * 8;
    const auto* attachment = resolve(index, static_cast<int>(p[0]));
    if (!attachment) { clipper_.finish(index); continue; }
    auto& draw = state.draw;
    state.geometry->write_world(world, slot.bone, state.deform.empty() ? nullptr : state.deform.data(), state.vertices.data());
    draw.vertices = state.vertices.data(); draw.vertex_count = state.geometry->vertex_count();
    if (const auto* clip = std::get_if<ClippingAttachment>(&attachment->content))
      clipper_.start(state.vertices.data(), draw.vertex_count, clip->end_slot, clip->convex, clip->inverse);
    const auto* mesh = std::get_if<MeshAttachment>(&attachment->content);
    if (!mesh) { clipper_.finish(index); continue; }
    place_vertices(*mesh, state.vertices, scale_x, scale_y);
    draw.attachment = state.attachment; draw.texture = mesh->texture; draw.blend = slot.blend;
    draw.uvs = mesh->uvs.data(); draw.indices = mesh->indices.data(); draw.index_count = mesh->indices.size();
    if (mesh->sequence) { const auto& frame = mesh->sequence->frame(state.sequence_index); draw.texture = frame.texture; draw.uvs = frame.uvs.data(); }
    draw.clipped = clipper_.active;
    if (clipper_.active) {
      if (!state.clipped) state.clipped = std::make_unique<MeshBuffer>();
      auto& clipped = *state.clipped;
      clipper_.clip(state.vertices.data(), draw.uvs, draw.indices, draw.index_count, clipped);
      draw.vertices = clipped.vertices.data(); draw.uvs = clipped.uvs.data(); draw.indices = clipped.indices.data();
      draw.vertex_count = clipped.vertices.size() / 2; draw.index_count = clipped.indices.size();
    }
    for (int i = 0; i < 4; ++i) draw.light[i] = static_cast<float>(p[1 + i] * tint[i] * mesh->color[i]);
    for (int i = 0; i < 3; ++i) draw.dark[i] = static_cast<float>(p[5 + i]);
    draw.dark[3] = slot.dark ? 1.0f : 0.0f;
    if (draw.index_count) draws.push_back(&draw);
    clipper_.finish(index);
  }
}

std::optional<Bounds> AttachmentFrame::bounds(int slot) const {
  const auto& state = slots[slot];
  if (state.attachment < 0) return std::nullopt;
  const bool mesh = std::holds_alternative<MeshAttachment>(attachments[state.attachment]->content);
  if (mesh && !state.draw.index_count) return std::nullopt;
  return cane::bounds(state.draw.vertices, state.draw.vertex_count);
}

bool AttachmentFrame::contains_point(int slot, double x, double y) const {
  const auto& state = slots[slot];
  if (state.attachment < 0) return false;
  if (!std::holds_alternative<MeshAttachment>(attachments[state.attachment]->content))
    return cane::contains_point(state.vertices.data(), state.vertices.size() / 2, x, y);
  const auto& draw = state.draw; const auto* v = draw.vertices;
  for (std::size_t i = 0; i < draw.index_count; i += 3) {
    const auto a = draw.indices[i] * 2, b = draw.indices[i + 1] * 2, c = draw.indices[i + 2] * 2;
    const double ab = (double(v[b]) - v[a]) * (y - v[a + 1]) - (double(v[b + 1]) - v[a + 1]) * (x - v[a]);
    const double bc = (double(v[c]) - v[b]) * (y - v[b + 1]) - (double(v[c + 1]) - v[b + 1]) * (x - v[b]);
    const double ca = (double(v[a]) - v[c]) * (y - v[c + 1]) - (double(v[a + 1]) - v[c + 1]) * (x - v[c]);
    if (((ab >= 0 && bc >= 0 && ca >= 0) || (ab <= 0 && bc <= 0 && ca <= 0)) && (ab != 0 || bc != 0 || ca != 0)) return true;
  }
  return false;
}

std::optional<SegmentHit> AttachmentFrame::intersect_segment(int slot, double ax, double ay, double bx, double by) const {
  const auto& state = slots[slot]; if (state.attachment < 0) return std::nullopt;
  if (contains_point(slot, ax, ay)) return SegmentHit{0, ax, ay, 0, 0};
  const bool mesh = std::holds_alternative<MeshAttachment>(attachments[state.attachment]->content);
  const auto& draw = state.draw; const auto* vertices = mesh ? draw.vertices : state.vertices.data();
  const auto count = mesh ? draw.index_count : state.vertices.size() / 2;
  double time = std::numeric_limits<double>::infinity(), nx = 0, ny = 0;
  for (std::size_t i = 0; i < count; ++i) {
    const auto a = (mesh ? draw.indices[i] : i) * 2, b = (mesh ? draw.indices[i - i % 3 + (i + 1) % 3] : (i + 1) % count) * 2;
    const auto hit = segment_intersection(ax, ay, bx, by, vertices[a], vertices[a + 1], vertices[b], vertices[b + 1]);
    if (hit && *hit < time) { time = *hit; nx = double(vertices[b + 1]) - vertices[a + 1]; ny = double(vertices[a]) - vertices[b]; }
  }
  if (!std::isfinite(time)) return std::nullopt;
  const double length = cane::hypot(nx, ny), sign = nx * (bx - ax) + ny * (by - ay) > 0 ? -1 : 1;
  return SegmentHit{time, ax + (bx - ax) * time, ay + (by - ay) * time, length ? nx / length * sign : 0, length ? ny / length * sign : 0};
}

bool AttachmentFrame::clipping(int slot, bool before, ClippingBoundary& out) const {
  int clipping_slot = -1, end = -1;
  for (int index : applied_order()) {
    const int attachment = slots[index].attachment;
    if (attachment < 0 && end == index) clipping_slot = -1;
    if (index == slot && before) break;
    if (clipping_slot < 0 && attachment >= 0) if (const auto* clip = std::get_if<ClippingAttachment>(&attachments[attachment]->content)) {
      clipping_slot = index; end = clip->end_slot;
    }
    if (index == slot) break;
    if (end == index) clipping_slot = -1;
  }
  if (clipping_slot < 0) return false;
  const auto& state = slots[clipping_slot];
  const auto* clip = std::get_if<ClippingAttachment>(&attachments[state.attachment]->content);
  if (!clip) return false;
  out.slot = clipping_slot; out.attachment = state.attachment; out.inverse = clip->inverse; out.clipper.active = false;
  out.clipper.start(state.vertices.data(), state.vertices.size() / 2, -1, clip->convex, clip->inverse);
  return true;
}

std::size_t AttachmentFrame::clipping_polygon_count() const {
  Clipper clipper; std::size_t count = 0;
  for (int slot : applied_order()) {
    const auto& state = slots[slot];
    if (!clipper.active && state.attachment >= 0) if (const auto* clip = std::get_if<ClippingAttachment>(&attachments[state.attachment]->content)) {
      clipper.start(state.vertices.data(), state.vertices.size() / 2, clip->end_slot, clip->convex, clip->inverse);
      count += clipper.polygon_count();
    }
    clipper.finish(slot);
  }
  return count;
}

}
