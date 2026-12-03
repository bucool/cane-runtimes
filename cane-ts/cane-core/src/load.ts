import { Animation, Timeline } from "./animation.js";
import { readBinary, types } from "./binary.js";
import { readJsonBuffer } from "./json.js";
import { SkeletonData } from "./data.js";
import { Geometry } from "./geometry.js";
import { DeformTimeline } from "./deform.js";
import { SequenceTimeline } from "./sequence.js";
import { DrawOrderTimeline } from "./draw-order.js";
import type { Attachment, Slot } from "./attachments.js";
import type { Constraint } from "./constraints.js";
import type { Sequence } from "./sequence.js";
import type { RuntimeDocument, RuntimeModel, TimelineData, TextureData, ConstraintData } from "./format.js";

const kinds = ["number", "angle", "scale", "discrete", "attachment"] as const;
function check(valid: boolean, message: string): asserts valid {
  if (!valid) throw new Error(message);
}
function index(i: number, count: number): number {
  if (!Number.isInteger(i) || i < 0 || i >= count) throw new Error(`Runtime index ${i} out of range ${count}`);
  return i;
}

/** Decode export tables before compiling, so hosts can start their resource loads. */
export function decode(input: RuntimeDocument | string | ArrayBuffer | Uint8Array): RuntimeDocument {
  if (typeof input === "string") return JSON.parse(input) as RuntimeDocument;
  if (!(input instanceof ArrayBuffer || input instanceof Uint8Array)) return input;
  const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
  return bytes[0] === 0x43 ? readBinary(bytes) : JSON.parse(new TextDecoder().decode(bytes)) as RuntimeDocument;
}

export interface RuntimeAsset {
  data: SkeletonData; textures: readonly TextureData[]; animations: readonly Animation[];
  boneIds: readonly string[]; slotIds: readonly string[]; attachmentIds: readonly string[];
  skinIds: readonly string[]; constraintIds: readonly string[]; animationIds: readonly string[];
}

/** Load a Cane JSON document or binary. Dense tables retain typed views over the
 * input file; packed buffers expand once and dependencies are resolved once. */
export function load(input: RuntimeDocument | string | ArrayBuffer | Uint8Array): RuntimeAsset {
  const document = decode(input), m = document.model;
  check(document.version === 2, "Unsupported runtime export version");
  const buffers = document.buffers.map(b => {
    if ("encoding" in b) return readJsonBuffer(b);
    const Type = types[b.type]; check(!!Type, "Unknown runtime buffer type");
    return b.data instanceof Type ? b.data : new Type(b.data);
  });
  const buffer = <K extends keyof typeof types>(i: number, kind: K): InstanceType<typeof types[K]> => {
    const b = buffers[i];
    if (!(b instanceof types[kind])) throw new Error(`Expected ${kind} buffer ${i}`);
    return b as InstanceType<typeof types[K]>;
  };
  m.bones.forEach((b, i) => {
    if (b.parent !== null) index(b.parent, i);
    check(b.setup.length === 8, "Bone setup must have 8 channels"); index(b.setup[7]!, 5);
  });
  const bone = (i: number) => index(i, m.bones.length), slot = (i: number) => index(i, m.slots.length);
  const geometries = m.geometries.map(g => {
    const positions = buffer(g.positions, "f64");
    check(positions.length % 2 === 0, "Odd geometry coordinate count");
    if (!g.weights) return new Geometry(positions);
    const w = g.weights, bones = buffer(w.bones, "u32"), values = buffer(w.values, "f64"), starts = buffer(w.starts, "u32");
    check(bones.length === values.length && bones.length * 2 === positions.length &&
      starts[0] === 0 && starts.at(-1) === bones.length &&
      starts.every((v, i) => i === 0 || v > starts[i - 1]!), "Invalid weighted geometry");
    bones.forEach(bone);
    return new Geometry(positions, bones, values, starts);
  });
  const geometry = (i: number) => geometries[index(i, geometries.length)]!;
  const sequences: Sequence[] = m.sequences.map(s => {
    index(s.setupIndex, s.frames.length);
    return {setupIndex: s.setupIndex, frames: s.frames.map(f => ({texture: index(f.texture, m.textures.length),
      uvs: buffer(f.uvs, "f32"), ...(f.geometry === null ? {} : {geometry: geometry(f.geometry)})}))};
  });
  const attachments: Attachment[] = m.attachments.map(a => {
    const g = geometry(a.geometry), common = {name: a.name, geometry: g};
    switch (a.type) {
      case "mesh": {
        const uvs = buffer(a.uvs, "f32"), indices = buffer(a.indices, "u32");
        check(uvs.length === g.vertexCount * 2 && indices.length % 3 === 0, "Invalid mesh indices or UVs");
        indices.forEach(i => index(i, g.vertexCount));
        const sequence = a.sequence === null ? undefined : sequences[index(a.sequence, sequences.length)]!;
        if (sequence) for (const frame of sequence.frames) check(frame.uvs.length === uvs.length &&
          (!frame.geometry || frame.geometry.vertexCount === g.vertexCount), "Sequence changes mesh topology");
        return {...common, kind: "mesh", texture: index(a.texture, m.textures.length), uvs, indices, color: a.color,
          ...(sequence ? {sequence} : {}), ...(a.placement[0] || a.placement[1] ? {placement: a.placement} : {})};
      }
      case "point": check(g.vertexCount === 1, "Point must have one vertex"); return {...common, kind: "point", rotation: a.rotation};
      case "bounding": return {...common, kind: "bounding"};
      case "clipping": return {...common, kind: "clipping", convex: a.convex, inverse: a.inverse,
        ...(a.endSlot === null ? {} : {endSlot: slot(a.endSlot)})};
      case "path": {
        const count = g.vertexCount;
        check(count === 0 || count >= (a.closed ? 3 : 4) && (count - (a.closed ? 0 : 1)) % 3 === 0, "Invalid cubic path layout");
        check(a.constantSpeed || a.lengths.length >= Math.floor(count / 3), "Missing path lengths");
        return {...common, kind: "path", closed: a.closed, constantSpeed: a.constantSpeed, lengths: Float64Array.from(a.lengths)};
      }
    }
  });
  const slots: Slot[] = m.slots.map(s => ({name: s.name, bone: bone(s.bone), color: s.color, blend: index(s.blend, 4),
    ...(s.dark === null ? {} : {dark: s.dark}), ...(s.attachment === null ? {} : {attachment: index(s.attachment, m.keys.length)})}));
  m.keys.forEach(k => slot(k.slot));
  const bindings = (values: [number, number][]) => {
    for (const [key, attachment] of values) { index(key, m.keys.length); if (attachment !== -1) index(attachment, attachments.length); }
    return values;
  };
  const skins = m.skins.map(s => {
    s.bones.forEach(bone); s.constraints.forEach(i => index(i, m.constraints.length));
    return {name: s.name, bindings: bindings(s.bindings), bones: s.bones, constraints: s.constraints};
  });
  const appearance = {slots, keys: m.keys, attachments, skins, defaultBindings: bindings(m.defaultBindings)};
  const channels = m.bones.length * 8 + slots.length * 8 + m.constraints.reduce((n, c) => n +
    (c.type === "slider" ? 2 : c.type === "path" ? 5 : c.type === "physics" ? 7 : 6), 0);
  const curves = buffer(m.curves, "f64");
  const timeline = (t: TimelineData, channelsCount = channels) => {
    const channel = index(t[0], channelsCount), kind = kinds[index(t[1], kinds.length)]!;
    const offset = index(t[2], curves.length + 1), count = t[3], stride = t[4];
    check((stride === 2 || stride === 8) && Number.isInteger(count) && count >= 0 &&
      offset + count * (1 + stride) <= curves.length, "Invalid timeline");
    const times = curves.subarray(offset, offset + count);
    const coefficients = curves.subarray(offset + count, offset + count * (1 + stride));
    for (let i = 1; i < count; i++) check(times[i]! > times[i - 1]!, "Invalid timeline");
    return new Timeline(channel, {times, coefficients, stride}, kind);
  };
  const animations = m.animations.map(a => new Animation(a.name, a.timelines.map(t => timeline(t)), {
    duration: a.duration,
    skins: (a.skins??[]).map(k=>({time:k.time,skin:k.skin===null?null:index(k.skin,skins.length)})),
    deforms: a.deforms.map(d => {
      const g = geometry(d.geometry), timing = timeline(d.timing, Math.max(channels, 1));
      const frames = buffer(d.frames, "u32"), vertices = d.vertices.map(i => buffer(i, "f64"));
      check(frames.length === timing.times.length && vertices.every(v => v.length === g.positions.length), "Invalid deform frames");
      frames.forEach(i => index(i, vertices.length));
      const offset = d.offset ? {timing: timeline(d.offset.timing, Math.max(channels, 1)), direction: buffer(d.offset.direction, "f64")} : null;
      check(!offset || offset.direction.length === g.positions.length, "Invalid deform offset direction");
      return new DeformTimeline(slot(d.slot), g, {timing, frames, vertices, offset});
    }),
    sequences: a.sequences.map(s => {
      s.keys.forEach(k => index(k.mode, 7));
      return new SequenceTimeline(slot(s.slot), sequences[index(s.sequence, sequences.length)]!, s.keys);
    }),
    drawOrders: a.drawOrders.map(o => {
      const sorted = [...o.slots].sort((a, b) => a - b); sorted.forEach(slot);
      check(new Set(sorted).size === sorted.length, "Duplicate draw order group member");
      for (const k of o.keys) {
        const order = [...k.order].sort((a, b) => a - b);
        check(order.length === sorted.length && order.every((v, i) => v === sorted[i]), "Draw order key is not a permutation");
      }
      return new DrawOrderTimeline(o.slots, slots.length, o.keys);
    }),
    physicsResets: a.physicsResets.map(k => {
      if (k.constraint !== null) check(m.constraints[index(k.constraint, m.constraints.length)]!.type === "physics", "Reset targets non-physics constraint");
      return {time: k.time, constraint: k.constraint ?? -1};
    }),
    events: a.events.map(({audio, ...e}) => ({...e, ...(audio === null ? {} : {audio})})),
  }));
  const values = <T extends ConstraintData>({id, type, ...values}: T) => ({...values, kind: type as T["type"]});
  const constraints: Constraint[] = m.constraints.map(c => {
    switch (c.type) {
      case "ik":
        c.bones.forEach(bone);bone(c.target);
        check(c.bones.length>0&&c.bones.every((b,i)=>i===0||m.bones[b]!.parent===c.bones[i-1]),"IK chain is empty or disconnected");
        return values(c);
      case "transform":
        return {...values(c), source: bone(c.source), bones: c.bones.map(bone),
          mappings: c.mappings.map(({limit, ...p}) => ({...p, from: index(p.from, 6), to: index(p.to, 6),
            ...(limit === null ? {} : {limit})}))};
      case "path": return {...values(c), slot: slot(c.slot), bones: c.bones.map(bone), positionMode: index(c.positionMode, 2),
        spacingMode: index(c.spacingMode, 4), rotateMode: index(c.rotateMode, 3)};
      case "physics":
        check(Number.isFinite(c.step) && c.step > 0, "Physics step must be positive");
        bone(c.bone);
        return values(c);
      case "slider": {
        const {animation, looped, source, ...settings} = values(c);
        return {...settings, animation: animations[index(animation, animations.length)]!, loop: looped,
          ...(source === null ? {} : {source: {...source, bone: bone(source.bone), property: index(source.property, 6)}})};
      }
    }
  });
  const bones = m.bones.map(b => ({name: b.name, parent: b.parent ?? -1, length: b.length, skinRequired: b.skinRequired,
    x: b.setup[0]!, y: b.setup[1]!, rotation: b.setup[2]!, scaleX: b.setup[3]!, scaleY: b.setup[4]!,
    shearX: b.setup[5]!, shearY: b.setup[6]!, inherit: b.setup[7]!}));
  return {data: new SkeletonData(bones, animations, constraints, appearance, m.referenceScale), textures: m.textures, animations,
    boneIds: m.bones.map(b => b.id), slotIds: m.slots.map(s => s.id), attachmentIds: m.attachments.map(a => a.id),
    skinIds: m.skins.map(s => s.id), constraintIds: m.constraints.map(c => c.id), animationIds: m.animations.map(a => a.id)};
}
