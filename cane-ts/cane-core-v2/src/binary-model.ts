import type { RuntimeModel } from "./format.js";
export interface BinaryView {
  type: "f64" | "f32" | "u32";
  encoding: "f64" | "f32" | "u32" | "u8" | "u16" | "packed" | "curves";
  offset: number;
  length: number;
  bytes: number;
}
const COLOR_SPACE_VALUES = ["srgb", "linear"] as const;
const ALPHA_MODE_VALUES = ["straight", "premultiplied"] as const;
const FILTER_VALUES = ["nearest", "linear"] as const;
const WRAP_VALUES = ["clamp", "repeat", "mirror"] as const;
const TYPE_VALUES = ["f64", "f32", "u32"] as const;
const ENCODING_VALUES = ["f64", "f32", "u32", "u8", "u16", "packed", "curves"] as const;
function check(valid: unknown): asserts valid {
  if (!valid)
    throw new Error("Invalid or truncated runtime metadata");
}
/** Read fixed records directly, without rebuilding generic JSON object shapes. */
export function readMetadata(bytes: Uint8Array, view: DataView, at: number, limit: number, strings: string[]): {
  model: RuntimeModel;
  buffers: BinaryView[];
} {
  function u() {
    let value = bytes[at++]!;
    if (value < 128)
      return value;
    check(value !== undefined);
    let n = value & 127, shift = 7;
    do {
      check(at < limit && shift <= 28);
      value = bytes[at++]!;
      check(shift < 28 || value < 16);
      n |= (value & 127) << shift;
      shift += 7;
    } while (value & 128);
    return n >>> 0;
  }
  function i() { const v = n(); check(Number.isSafeInteger(v)); return v; }
  function b() { const v = bytes[at++]!; check(v === 0 || v === 1); return v === 1; }
  function s() { const v = u(); check(v < strings.length); return strings[v]!; }
  function n() {
    const tag = bytes[at++]!;
    if (tag >= 16)
      return tag - 16;
    if (tag === 8)
      return u();
    if (tag === 9)
      return -u();
    check(tag === 3 || tag === 4);
    const width = tag === 3 ? 4 : 8;
    check(at + width <= limit);
    const v = width === 4 ? view.getFloat32(at, true) : view.getFloat64(at, true);
    at += width;
    check(Number.isFinite(v));
    return v;
  }
  function list<T>(read: () => T): T[] {
    const length = u();
    check(length <= limit - at);
    const out = new Array<T>(length);
    for (let j = 0; j < length; j++)
      out[j] = read();
    return out;
  }
  function optional<T>(read: () => T): T | null { return b() ? read() : null; }
  function enumeration<T extends string>(values: readonly T[]): T { const v = u(); check(v < values.length); return values[v]!; }
  function Model() {
    return {
      name: s(),
      referenceScale: n(),
      bones: list(Bone),
      constraints: list(Constraint),
      slots: list(Slot),
      keys: list(Key),
      geometries: list(Geometry),
      attachments: list(Attachment),
      sequences: list(Sequence),
      skins: list(Skin),
      defaultBindings: list(() => [i(), i()]),
      animations: list(Animation),
      curves: u(),
      textures: list(Texture)
    };
  }
  function Bone() { return { id: s(), name: s(), parent: optional(u), length: n(), setup: [n(), n(), n(), n(), n(), n(), n(), n()], skinRequired: b() }; }
  function Slot() { return { id: s(), name: s(), bone: u(), attachment: optional(u), color: [n(), n(), n(), n()], dark: optional(RGB), blend: u() }; }
  function RGB() { return [n(), n(), n()]; }
  function Key() { return { slot: u(), name: s() }; }
  function Geometry() { return { positions: u(), weights: optional(Weights) }; }
  function Weights() { return { bones: u(), values: u(), starts: u() }; }
  function Attachment() {
    const id = s();
    const name = s();
    const geometry = u();
    switch (u()) {
      case 0: return {
        id,
        name,
        geometry,
        type: "mesh",
        texture: u(),
        uvs: u(),
        indices: u(),
        color: [n(), n(), n(), n()],
        sequence: optional(u),
        placement: [n(), n()]
      };
      case 1: return { id, name, geometry, type: "bounding", };
      case 2: return { id, name, geometry, type: "point", rotation: n() };
      case 3: return { id, name, geometry, type: "path", closed: b(), constantSpeed: b(), lengths: list(n) };
      case 4: return { id, name, geometry, type: "clipping", endSlot: optional(u), convex: b(), inverse: b() };
      default: throw Error('Unknown Attachment type');
    }
  }
  function Sequence() { return { setupIndex: u(), frames: list(SequenceFrame) }; }
  function SequenceFrame() { return { texture: u(), uvs: u(), geometry: optional(u) }; }
  function Skin() { return { id: s(), name: s(), bindings: list(() => [i(), i()]), bones: list(u), constraints: list(u) }; }
  function Texture() {
    return {
      id: s(),
      path: s(),
      width: u(),
      height: u(),
      colorSpace: ColorSpace(),
      alphaMode: AlphaMode(),
      minFilter: Filter(),
      magFilter: Filter(),
      mipmapFilter: optional(Filter),
      wrapU: Wrap(),
      wrapV: Wrap()
    };
  }
  function ColorSpace() { return enumeration(COLOR_SPACE_VALUES); }
  function AlphaMode() { return enumeration(ALPHA_MODE_VALUES); }
  function Filter() { return enumeration(FILTER_VALUES); }
  function Wrap() { return enumeration(WRAP_VALUES); }
  function Constraint() {
    const id = s();
    const name = s();
    const skinRequired = b();
    switch (u()) {
      case 0: return {
        id,
        name,
        skinRequired,
        type: "ik",
        bones: list(u),
        target: u(),
        mix: n(),
        bend: n(),
        softness: n(),
        compress: b(),
        stretch: b(),
        scaleY: u()
      };
      case 1: return {
        id,
        name,
        skinRequired,
        type: "transform",
        source: u(),
        bones: list(u),
        localSource: b(),
        localTarget: b(),
        additive: b(),
        offsets: [n(), n(), n(), n(), n(), n()],
        mix: [n(), n(), n(), n(), n(), n()],
        mappings: list(Mapping)
      };
      case 2: return {
        id,
        name,
        skinRequired,
        type: "path",
        slot: u(),
        bones: list(u),
        positionMode: u(),
        spacingMode: u(),
        rotateMode: u(),
        position: n(),
        spacing: n(),
        mixRotate: n(),
        mixX: n(),
        mixY: n(),
        offsetRotation: n()
      };
      case 3: return {
        id,
        name,
        skinRequired,
        type: "physics",
        bone: u(),
        x: n(),
        y: n(),
        rotate: n(),
        shearX: n(),
        scaleX: n(),
        scaleY: u(),
        step: n(),
        limit: n(),
        inertia: n(),
        strength: n(),
        damping: n(),
        massInverse: n(),
        wind: n(),
        gravity: n(),
        mix: n()
      };
      case 4: return { id, name, skinRequired, type: "slider", animation: u(), time: n(), mix: n(), additive: b(), looped: b(), source: optional(SliderSource) };
      default: throw Error('Unknown Constraint type');
    }
  }
  function Mapping() { return { from: u(), to: u(), fromOffset: n(), offset: n(), scale: n(), limit: optional(n) }; }
  function SliderSource() { return { bone: u(), property: u(), local: b(), fromOffset: n(), offset: n(), scale: n() }; }
  function Animation() {
    return {
      id: s(),
      name: s(),
      duration: n(),
      timelines: list(Timeline),
      deforms: list(Deform),
      sequences: list(SequenceTimeline),
      drawOrders: list(DrawOrder),
      physicsResets: list(PhysicsReset),
      events: list(Event),
      skins: list(SkinKey)
    };
  }
  function Timeline() { return [u(), u(), u(), u(), u()]; }
  function Deform() { return { slot: u(), geometry: u(), timing: Timeline(), frames: u(), vertices: list(u), offset: optional(DeformOffset) }; }
  function DeformOffset() { return { timing: Timeline(), direction: u() }; }
  function SequenceTimeline() { return { slot: u(), sequence: u(), keys: list(SequenceKey) }; }
  function SequenceKey() { return { time: n(), index: i(), mode: u(), delay: n() }; }
  function DrawOrder() { return { slots: list(u), keys: list(DrawKey) }; }
  function DrawKey() { return { time: n(), order: list(u) }; }
  function PhysicsReset() { return { time: n(), constraint: optional(u) }; }
  function Event() { return { time: n(), name: s(), integer: i(), number: n(), text: s(), audio: optional(s), volume: n(), balance: n() }; }
  function SkinKey() { return { time: n(), skin: optional(u) }; }
  function View() { return { type: Type(), encoding: Encoding(), offset: u(), length: u(), bytes: u() }; }
  function Type() { return enumeration(TYPE_VALUES); }
  function Encoding() { return enumeration(ENCODING_VALUES); }
  const model = Model(), buffers = list(View);
  check(at === limit);
  return { model: model as RuntimeModel, buffers };
}
