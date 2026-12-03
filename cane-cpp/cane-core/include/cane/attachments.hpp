#pragma once

#include <cane/geometry.hpp>
#include <memory>
#include <string>
#include <variant>

namespace cane {

enum class BlendMode { normal, additive, multiply, screen };
enum SlotChannel { attachment_key, red, green, blue, alpha, dark_red, dark_green, dark_blue };
struct Slot {
  std::string name;
  int bone = 0, attachment = -1;
  std::array<double, 4> color{1, 1, 1, 1};
  std::optional<std::array<double, 3>> dark;
  BlendMode blend = BlendMode::normal;
};
struct AttachmentKey { int slot; std::string name; };
struct Skin {
  std::string name;
  std::vector<std::pair<int, int>> bindings;
  std::vector<int> bones, constraints;
};
struct SequenceFrame {
  int texture = 0;
  std::vector<float> uvs;
  std::shared_ptr<const Geometry> geometry;
};
struct Sequence {
  std::vector<SequenceFrame> frames;
  int setup_index = 0;
  const SequenceFrame& frame(int index) const;
};
struct MeshAttachment {
  int texture = 0;
  std::vector<float> uvs;
  std::vector<std::uint32_t> indices;
  std::array<double, 4> color{1, 1, 1, 1};
  std::shared_ptr<const Sequence> sequence;
  std::optional<Point> placement;
};
struct BoundingAttachment {};
struct PointAttachment { double rotation = 0; };
struct PathAttachment { bool closed = false, constant_speed = true; std::vector<double> lengths; };
struct ClippingAttachment { int end_slot = -1; bool convex = false, inverse = false; };
struct Attachment {
  std::string name;
  std::shared_ptr<const Geometry> geometry;
  std::variant<MeshAttachment, BoundingAttachment, PointAttachment, PathAttachment, ClippingAttachment> content;
};
struct Appearance {
  std::vector<Slot> slots;
  std::vector<AttachmentKey> keys;
  std::vector<std::shared_ptr<const Attachment>> attachments;
  std::vector<Skin> skins;
  std::vector<std::pair<int, int>> default_bindings;
};
struct AtlasRegion {
  int texture = 0;
  double u = 0, v = 0, u2 = 1, v2 = 1;
  double original_width = 0, original_height = 0, width = 0, height = 0, offset_x = 0, offset_y = 0;
  int rotation = 0;
};
Attachment region_attachment(std::string name, const AtlasRegion& region, double width, double height,
                              double x = 0, double y = 0, double rotation = 0);
void place_vertices(const MeshAttachment& mesh, std::vector<float>& vertices, double scale_x, double scale_y);

// Borrowed final geometry, valid until the next geometry update or instance destruction.
struct Draw {
  int slot = -1, attachment = -1, texture = 0;
  BlendMode blend = BlendMode::normal;
  const float* vertices = nullptr;
  const float* uvs = nullptr;
  const std::uint32_t* indices = nullptr;
  std::size_t vertex_count = 0, index_count = 0;
  bool clipped = false;
  std::array<float, 4> light{}, dark{};
};
struct AttachmentState {
  int attachment = -1, sequence_index = -1;
  std::shared_ptr<const Geometry> geometry;
  std::shared_ptr<const Sequence> sequence;
  std::vector<double> deform;
  std::vector<float> vertices;
  std::unique_ptr<MeshBuffer> clipped;
  Draw draw;
};
struct ClippingBoundary {
  int slot = -1, attachment = -1;
  bool inverse = false;
  Clipper clipper;
};

class AttachmentFrame {
public:
  const Appearance& data;
  std::vector<std::shared_ptr<const Attachment>> attachments;
  std::vector<AttachmentState> slots;
  std::vector<int> bindings, overrides, order;
  std::vector<std::uint8_t> active;
  std::vector<const Draw*> draws;

  AttachmentFrame(const Appearance& appearance, std::vector<int> constrained_slots = {}, bool constrained_order = false);
  AttachmentState& pose_slot(int index);
  const std::vector<int>& applied_order() const;
  std::vector<int>& applied_order();
  void set_skins(const std::vector<const Skin*>& skins);
  void setup_pose();
  // -2 restores the skin placeholder; -1 hides the slot; other values select an attachment.
  void set_attachment(int slot, int attachment) { overrides[slot] = attachment; }
  std::vector<double>* deform(int slot, bool applied = false);
  const Attachment* resolve(int slot, int key, bool local = false);
  void begin_constraints(const double* pose, int offset);
  void update(const double* pose, int offset, const double* world, const std::array<double, 4>& tint,
              double scale_x = 1, double scale_y = 1);
  std::optional<Bounds> bounds(int slot) const;
  bool contains_point(int slot, double x, double y) const;
  std::optional<SegmentHit> intersect_segment(int slot, double ax, double ay, double bx, double by) const;
  bool clipping(int slot, bool before, ClippingBoundary& out) const;
  std::size_t clipping_polygon_count() const;

private:
  std::vector<int> constrained_slots_, applied_order_;
  std::vector<std::unique_ptr<AttachmentState>> local_slots_;
  bool constrained_order_;
  Clipper clipper_;
};

}
