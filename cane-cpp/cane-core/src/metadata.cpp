// Generated from specification/runtime/BINARY_LAYOUT.json.
#include "document.hpp"

namespace cane::format {
static Value read_Model(BinaryReader& r);
static Value read_Bone(BinaryReader& r);
static Value read_Slot(BinaryReader& r);
static Value read_RGB(BinaryReader& r);
static Value read_Key(BinaryReader& r);
static Value read_Geometry(BinaryReader& r);
static Value read_Weights(BinaryReader& r);
static Value read_Attachment(BinaryReader& r);
static Value read_Sequence(BinaryReader& r);
static Value read_SequenceFrame(BinaryReader& r);
static Value read_Skin(BinaryReader& r);
static Value read_Texture(BinaryReader& r);
static Value read_ColorSpace(BinaryReader& r);
static Value read_AlphaMode(BinaryReader& r);
static Value read_Filter(BinaryReader& r);
static Value read_Wrap(BinaryReader& r);
static Value read_Constraint(BinaryReader& r);
static Value read_Mapping(BinaryReader& r);
static Value read_SliderSource(BinaryReader& r);
static Value read_Animation(BinaryReader& r);
static Value read_Timeline(BinaryReader& r);
static Value read_Deform(BinaryReader& r);
static Value read_DeformOffset(BinaryReader& r);
static Value read_SequenceTimeline(BinaryReader& r);
static Value read_SequenceKey(BinaryReader& r);
static Value read_DrawOrder(BinaryReader& r);
static Value read_DrawKey(BinaryReader& r);
static Value read_PhysicsReset(BinaryReader& r);
static Value read_Event(BinaryReader& r);
static Value read_SkinKey(BinaryReader& r);
static Value read_View(BinaryReader& r);
static Value read_Type(BinaryReader& r);
static Value read_Encoding(BinaryReader& r);

static Value read_Model(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("referenceScale", Value(r.number()));
  out.emplace_back("bones", r.list([](BinaryReader& r) { return read_Bone(r); }));
  out.emplace_back("constraints", r.list([](BinaryReader& r) { return read_Constraint(r); }));
  out.emplace_back("slots", r.list([](BinaryReader& r) { return read_Slot(r); }));
  out.emplace_back("keys", r.list([](BinaryReader& r) { return read_Key(r); }));
  out.emplace_back("geometries", r.list([](BinaryReader& r) { return read_Geometry(r); }));
  out.emplace_back("attachments", r.list([](BinaryReader& r) { return read_Attachment(r); }));
  out.emplace_back("sequences", r.list([](BinaryReader& r) { return read_Sequence(r); }));
  out.emplace_back("skins", r.list([](BinaryReader& r) { return read_Skin(r); }));
  out.emplace_back("defaultBindings", r.list([](BinaryReader& r) { return Value(Value::Array{Value(r.integer()), Value(r.integer())}); }));
  out.emplace_back("animations", r.list([](BinaryReader& r) { return read_Animation(r); }));
  out.emplace_back("curves", Value(r.uint()));
  out.emplace_back("textures", r.list([](BinaryReader& r) { return read_Texture(r); }));
  return Value(std::move(out));
}

static Value read_Bone(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("parent", (r.boolean() ? Value(r.uint()) : Value{}));
  out.emplace_back("length", Value(r.number()));
  out.emplace_back("setup", Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number())}));
  out.emplace_back("skinRequired", Value(r.boolean()));
  return Value(std::move(out));
}

static Value read_Slot(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("bone", Value(r.uint()));
  out.emplace_back("attachment", (r.boolean() ? Value(r.uint()) : Value{}));
  out.emplace_back("color", Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number())}));
  out.emplace_back("dark", (r.boolean() ? read_RGB(r) : Value{}));
  out.emplace_back("blend", Value(r.uint()));
  return Value(std::move(out));
}

static Value read_RGB(BinaryReader& r) {
  return Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number())});
}

static Value read_Key(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("slot", Value(r.uint()));
  out.emplace_back("name", Value(r.string()));
  return Value(std::move(out));
}

static Value read_Geometry(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("positions", Value(r.uint()));
  out.emplace_back("weights", (r.boolean() ? read_Weights(r) : Value{}));
  return Value(std::move(out));
}

static Value read_Weights(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("bones", Value(r.uint()));
  out.emplace_back("values", Value(r.uint()));
  out.emplace_back("starts", Value(r.uint()));
  return Value(std::move(out));
}

static Value read_Attachment(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("geometry", Value(r.uint()));
  switch (r.uint()) {
    case 0:
      out.emplace_back("type", Value("mesh"));
      out.emplace_back("texture", Value(r.uint()));
      out.emplace_back("uvs", Value(r.uint()));
      out.emplace_back("indices", Value(r.uint()));
      out.emplace_back("color", Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number())}));
      out.emplace_back("sequence", (r.boolean() ? Value(r.uint()) : Value{}));
      out.emplace_back("placement", Value(Value::Array{Value(r.number()), Value(r.number())}));
      break;
    case 1:
      out.emplace_back("type", Value("bounding"));
      break;
    case 2:
      out.emplace_back("type", Value("point"));
      out.emplace_back("rotation", Value(r.number()));
      break;
    case 3:
      out.emplace_back("type", Value("path"));
      out.emplace_back("closed", Value(r.boolean()));
      out.emplace_back("constantSpeed", Value(r.boolean()));
      out.emplace_back("lengths", r.list([](BinaryReader& r) { return Value(r.number()); }));
      break;
    case 4:
      out.emplace_back("type", Value("clipping"));
      out.emplace_back("endSlot", (r.boolean() ? Value(r.uint()) : Value{}));
      out.emplace_back("convex", Value(r.boolean()));
      out.emplace_back("inverse", Value(r.boolean()));
      break;
    default: r.error();
  }
  return Value(std::move(out));
}

static Value read_Sequence(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("setupIndex", Value(r.uint()));
  out.emplace_back("frames", r.list([](BinaryReader& r) { return read_SequenceFrame(r); }));
  return Value(std::move(out));
}

static Value read_SequenceFrame(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("texture", Value(r.uint()));
  out.emplace_back("uvs", Value(r.uint()));
  out.emplace_back("geometry", (r.boolean() ? Value(r.uint()) : Value{}));
  return Value(std::move(out));
}

static Value read_Skin(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("bindings", r.list([](BinaryReader& r) { return Value(Value::Array{Value(r.integer()), Value(r.integer())}); }));
  out.emplace_back("bones", r.list([](BinaryReader& r) { return Value(r.uint()); }));
  out.emplace_back("constraints", r.list([](BinaryReader& r) { return Value(r.uint()); }));
  return Value(std::move(out));
}

static Value read_Texture(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("path", Value(r.string()));
  out.emplace_back("width", Value(r.uint()));
  out.emplace_back("height", Value(r.uint()));
  out.emplace_back("colorSpace", read_ColorSpace(r));
  out.emplace_back("alphaMode", read_AlphaMode(r));
  out.emplace_back("minFilter", read_Filter(r));
  out.emplace_back("magFilter", read_Filter(r));
  out.emplace_back("mipmapFilter", (r.boolean() ? read_Filter(r) : Value{}));
  out.emplace_back("wrapU", read_Wrap(r));
  out.emplace_back("wrapV", read_Wrap(r));
  return Value(std::move(out));
}

static Value read_ColorSpace(BinaryReader& r) {
  return Value(r.enumeration({"srgb", "linear"}));
}

static Value read_AlphaMode(BinaryReader& r) {
  return Value(r.enumeration({"straight", "premultiplied"}));
}

static Value read_Filter(BinaryReader& r) {
  return Value(r.enumeration({"nearest", "linear"}));
}

static Value read_Wrap(BinaryReader& r) {
  return Value(r.enumeration({"clamp", "repeat", "mirror"}));
}

static Value read_Constraint(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("skinRequired", Value(r.boolean()));
  switch (r.uint()) {
    case 0:
      out.emplace_back("type", Value("ik"));
      out.emplace_back("bones", r.list([](BinaryReader& r) { return Value(r.uint()); }));
      out.emplace_back("target", Value(r.uint()));
      out.emplace_back("mix", Value(r.number()));
      out.emplace_back("bend", Value(r.number()));
      out.emplace_back("softness", Value(r.number()));
      out.emplace_back("compress", Value(r.boolean()));
      out.emplace_back("stretch", Value(r.boolean()));
      out.emplace_back("scaleY", Value(r.uint()));
      break;
    case 1:
      out.emplace_back("type", Value("transform"));
      out.emplace_back("source", Value(r.uint()));
      out.emplace_back("bones", r.list([](BinaryReader& r) { return Value(r.uint()); }));
      out.emplace_back("localSource", Value(r.boolean()));
      out.emplace_back("localTarget", Value(r.boolean()));
      out.emplace_back("additive", Value(r.boolean()));
      out.emplace_back("offsets", Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number())}));
      out.emplace_back("mix", Value(Value::Array{Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number()), Value(r.number())}));
      out.emplace_back("mappings", r.list([](BinaryReader& r) { return read_Mapping(r); }));
      break;
    case 2:
      out.emplace_back("type", Value("path"));
      out.emplace_back("slot", Value(r.uint()));
      out.emplace_back("bones", r.list([](BinaryReader& r) { return Value(r.uint()); }));
      out.emplace_back("positionMode", Value(r.uint()));
      out.emplace_back("spacingMode", Value(r.uint()));
      out.emplace_back("rotateMode", Value(r.uint()));
      out.emplace_back("position", Value(r.number()));
      out.emplace_back("spacing", Value(r.number()));
      out.emplace_back("mixRotate", Value(r.number()));
      out.emplace_back("mixX", Value(r.number()));
      out.emplace_back("mixY", Value(r.number()));
      out.emplace_back("offsetRotation", Value(r.number()));
      break;
    case 3:
      out.emplace_back("type", Value("physics"));
      out.emplace_back("bone", Value(r.uint()));
      out.emplace_back("x", Value(r.number()));
      out.emplace_back("y", Value(r.number()));
      out.emplace_back("rotate", Value(r.number()));
      out.emplace_back("shearX", Value(r.number()));
      out.emplace_back("scaleX", Value(r.number()));
      out.emplace_back("scaleY", Value(r.uint()));
      out.emplace_back("step", Value(r.number()));
      out.emplace_back("limit", Value(r.number()));
      out.emplace_back("inertia", Value(r.number()));
      out.emplace_back("strength", Value(r.number()));
      out.emplace_back("damping", Value(r.number()));
      out.emplace_back("massInverse", Value(r.number()));
      out.emplace_back("wind", Value(r.number()));
      out.emplace_back("gravity", Value(r.number()));
      out.emplace_back("mix", Value(r.number()));
      break;
    case 4:
      out.emplace_back("type", Value("slider"));
      out.emplace_back("animation", Value(r.uint()));
      out.emplace_back("time", Value(r.number()));
      out.emplace_back("mix", Value(r.number()));
      out.emplace_back("additive", Value(r.boolean()));
      out.emplace_back("looped", Value(r.boolean()));
      out.emplace_back("source", (r.boolean() ? read_SliderSource(r) : Value{}));
      break;
    default: r.error();
  }
  return Value(std::move(out));
}

static Value read_Mapping(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("from", Value(r.uint()));
  out.emplace_back("to", Value(r.uint()));
  out.emplace_back("fromOffset", Value(r.number()));
  out.emplace_back("offset", Value(r.number()));
  out.emplace_back("scale", Value(r.number()));
  out.emplace_back("limit", (r.boolean() ? Value(r.number()) : Value{}));
  return Value(std::move(out));
}

static Value read_SliderSource(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("bone", Value(r.uint()));
  out.emplace_back("property", Value(r.uint()));
  out.emplace_back("local", Value(r.boolean()));
  out.emplace_back("fromOffset", Value(r.number()));
  out.emplace_back("offset", Value(r.number()));
  out.emplace_back("scale", Value(r.number()));
  return Value(std::move(out));
}

static Value read_Animation(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("id", Value(r.string()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("duration", Value(r.number()));
  out.emplace_back("timelines", r.list([](BinaryReader& r) { return read_Timeline(r); }));
  out.emplace_back("deforms", r.list([](BinaryReader& r) { return read_Deform(r); }));
  out.emplace_back("sequences", r.list([](BinaryReader& r) { return read_SequenceTimeline(r); }));
  out.emplace_back("drawOrders", r.list([](BinaryReader& r) { return read_DrawOrder(r); }));
  out.emplace_back("physicsResets", r.list([](BinaryReader& r) { return read_PhysicsReset(r); }));
  out.emplace_back("events", r.list([](BinaryReader& r) { return read_Event(r); }));
  out.emplace_back("skins", r.list([](BinaryReader& r) { return read_SkinKey(r); }));
  return Value(std::move(out));
}

static Value read_Timeline(BinaryReader& r) {
  return Value(Value::Array{Value(r.uint()), Value(r.uint()), Value(r.uint()), Value(r.uint()), Value(r.uint())});
}

static Value read_Deform(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("slot", Value(r.uint()));
  out.emplace_back("geometry", Value(r.uint()));
  out.emplace_back("timing", read_Timeline(r));
  out.emplace_back("frames", Value(r.uint()));
  out.emplace_back("vertices", r.list([](BinaryReader& r) { return Value(r.uint()); }));
  out.emplace_back("offset", (r.boolean() ? read_DeformOffset(r) : Value{}));
  return Value(std::move(out));
}

static Value read_DeformOffset(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("timing", read_Timeline(r));
  out.emplace_back("direction", Value(r.uint()));
  return Value(std::move(out));
}

static Value read_SequenceTimeline(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("slot", Value(r.uint()));
  out.emplace_back("sequence", Value(r.uint()));
  out.emplace_back("keys", r.list([](BinaryReader& r) { return read_SequenceKey(r); }));
  return Value(std::move(out));
}

static Value read_SequenceKey(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("time", Value(r.number()));
  out.emplace_back("index", Value(r.integer()));
  out.emplace_back("mode", Value(r.uint()));
  out.emplace_back("delay", Value(r.number()));
  return Value(std::move(out));
}

static Value read_DrawOrder(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("slots", r.list([](BinaryReader& r) { return Value(r.uint()); }));
  out.emplace_back("keys", r.list([](BinaryReader& r) { return read_DrawKey(r); }));
  return Value(std::move(out));
}

static Value read_DrawKey(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("time", Value(r.number()));
  out.emplace_back("order", r.list([](BinaryReader& r) { return Value(r.uint()); }));
  return Value(std::move(out));
}

static Value read_PhysicsReset(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("time", Value(r.number()));
  out.emplace_back("constraint", (r.boolean() ? Value(r.uint()) : Value{}));
  return Value(std::move(out));
}

static Value read_Event(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("time", Value(r.number()));
  out.emplace_back("name", Value(r.string()));
  out.emplace_back("integer", Value(r.integer()));
  out.emplace_back("number", Value(r.number()));
  out.emplace_back("text", Value(r.string()));
  out.emplace_back("audio", (r.boolean() ? Value(r.string()) : Value{}));
  out.emplace_back("volume", Value(r.number()));
  out.emplace_back("balance", Value(r.number()));
  return Value(std::move(out));
}

static Value read_SkinKey(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("time", Value(r.number()));
  out.emplace_back("skin", (r.boolean() ? Value(r.uint()) : Value{}));
  return Value(std::move(out));
}

static Value read_View(BinaryReader& r) {
  Value::Object out;
  out.emplace_back("type", read_Type(r));
  out.emplace_back("encoding", read_Encoding(r));
  out.emplace_back("offset", Value(r.uint()));
  out.emplace_back("length", Value(r.uint()));
  out.emplace_back("bytes", Value(r.uint()));
  return Value(std::move(out));
}

static Value read_Type(BinaryReader& r) {
  return Value(r.enumeration({"f64", "f32", "u32"}));
}

static Value read_Encoding(BinaryReader& r) {
  return Value(r.enumeration({"f64", "f32", "u32", "u8", "u16", "packed", "curves"}));
}

Metadata read_metadata(BinaryReader& r) {
  auto model = read_Model(r);
  auto views = r.list(read_View);
  return {std::move(model), std::move(views)};
}

}
