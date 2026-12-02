/** Runtime v2 export tables. Numeric buffer references are indices, not byte offsets. */
export interface NumericBuffer { type: "f64" | "f32" | "u32"; data: ArrayLike<number> }
export interface EncodedBuffer {
  type: NumericBuffer["type"];
  encoding: "f64" | "f32" | "u32" | "u8" | "u16" | "packed" | "curves";
  length: number;
  data: string;
}
export interface RuntimeDocument { version: 2; model: RuntimeModel; buffers: (NumericBuffer | EncodedBuffer)[] }
export interface Identity { id: string; name: string }
export interface RuntimeModel {
  name: string; referenceScale: number;
  bones: (Identity & {parent: number | null; length: number; setup: number[]; skinRequired: boolean})[];
  constraints: ConstraintData[];
  slots: (Identity & {bone: number; attachment: number | null; color: number[]; dark: number[] | null; blend: number})[];
  keys: {slot: number; name: string}[];
  geometries: {positions: number; weights: {bones: number; values: number; starts: number} | null}[];
  attachments: (Identity & {geometry: number} & AttachmentData)[];
  sequences: {setupIndex: number; frames: {texture: number; uvs: number; geometry: number | null}[]}[];
  skins: (Identity & {bindings: [number, number][]; bones: number[]; constraints: number[]})[];
  defaultBindings: [number, number][];
  animations: AnimationData[];
  curves: number;
  textures: TextureData[];
}
export interface TextureData {
  id: string; path: string; width: number; height: number;
  colorSpace: "srgb" | "linear"; alphaMode: "straight" | "premultiplied";
  minFilter: "nearest" | "linear"; magFilter: "nearest" | "linear";
  mipmapFilter: "nearest" | "linear" | null;
  wrapU: "clamp" | "repeat" | "mirror"; wrapV: "clamp" | "repeat" | "mirror";
}
export type AttachmentData =
  {type: "mesh"; texture: number; uvs: number; indices: number; color: number[]; sequence: number | null; placement: [number, number]} |
  {type: "bounding"} | {type: "point"; rotation: number} |
  {type: "path"; closed: boolean; constantSpeed: boolean; lengths: number[]} |
  {type: "clipping"; endSlot: number | null; convex: boolean; inverse: boolean};
export type ConstraintData = Identity & {skinRequired: boolean} & (
  {type: "ik"; bones: number[]; target: number; mix: number; bend: number; softness: number; compress: boolean; stretch: boolean; scaleY: 0 | 1 | 2} |
  {type: "transform"; source: number; bones: number[]; localSource: boolean; localTarget: boolean; additive: boolean; offsets: number[]; mix: number[];
    mappings: {from: number; to: number; fromOffset: number; offset: number; scale: number; limit: number | null}[]} |
  {type: "path"; slot: number; bones: number[]; positionMode: number; spacingMode: number; rotateMode: number; position: number; spacing: number; mixRotate: number; mixX: number; mixY: number; offsetRotation: number} |
  {type: "physics"; bone: number; x: number; y: number; rotate: number; shearX: number; scaleX: number; scaleY: 0 | 1 | 2; step: number; limit: number; inertia: number; strength: number; damping: number; massInverse: number; wind: number; gravity: number; mix: number} |
  {type: "slider"; animation: number; time: number; mix: number; additive: boolean; looped: boolean;
    source: {bone: number; property: number; local: boolean; fromOffset: number; offset: number; scale: number} | null}
);
/** Channel, kind, pool offset, count, and coefficient stride (2 or 8). */
export type TimelineData = [number, number, number, number, 2 | 8];
export interface AnimationData extends Identity {
  duration: number; timelines: TimelineData[];
  deforms: {slot: number; geometry: number; timing: TimelineData; frames: number; vertices: number[];
    offset: {timing: TimelineData; direction: number} | null}[];
  sequences: {slot: number; sequence: number; keys: {time: number; index: number; mode: number; delay: number}[]}[];
  drawOrders: {slots: number[]; keys: {time: number; order: number[]}[]}[];
  physicsResets: {time: number; constraint: number | null}[];
  skins?: {time: number; skin: number | null}[];
  events: {time: number; name: string; integer: number; number: number; text: string; audio: string | null; volume: number; balance: number}[];
}
