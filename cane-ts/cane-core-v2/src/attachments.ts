import { Geometry, bounds, containsPoint, segmentIntersection, type SegmentHit } from "./geometry.js";
import { Clipper, MeshBuffer } from "./clipping.js";
import type { Sequence } from "./sequence.js";
import {sequenceFrame} from "./sequence.js";
import { SkinningFrame, type Skinning } from "./skinning.js";

export enum BlendMode { Normal, Additive, Multiply, Screen }
export enum SlotChannel { Attachment, R, G, B, A, DarkR, DarkG, DarkB }
export interface Slot {
  name: string; bone: number; attachment?: number;
  color?: readonly number[]; dark?: readonly number[]; blend?: BlendMode;
}
export interface AttachmentKey { slot: number; name: string }
export interface Skin {
  name: string;
  /** Global placeholder key -> attachment index. Later skins override earlier ones. */
  bindings: readonly (readonly [number, number])[];
  bones?: readonly number[];
  constraints?: readonly number[];
}

/** Reused query scratch; no world geometry or pose is sampled by this output. */
export class ClippingBoundary {
  slot = -1;
  attachment = -1;
  inverse = false;
  private readonly clipper = new Clipper();
  get vertices(): ArrayLike<number> { return this.clipper.boundary; }
  get polygonCount(): number { return this.clipper.polygonCount; }
  prepare(vertices: Float32Array, convex: boolean, inverse: boolean): void {
    this.inverse = inverse; this.clipper.active = false;
    this.clipper.start(vertices,-1,convex,inverse);
  }
}
export interface MeshAttachment {
  kind: "mesh"; name: string; geometry: Geometry;
  texture: number; uvs: Float32Array; indices: Uint32Array; color?: readonly number[];
  sequence?: Sequence;
  /** Skeleton-space translation after skinning, before clipping. */
  placement?: readonly [number, number];
}

export function placeVertices(mesh: MeshAttachment, vertices: Float32Array, scaleX: number, scaleY: number): void {
  if (!mesh.placement) return;
  const dx = mesh.placement[0] * scaleX, dy = mesh.placement[1] * scaleY;
  for (let i = 0; i < vertices.length; i += 2) {
    vertices[i]! += dx; vertices[i + 1]! += dy;
  }
}
export type ShapeAttachment = {kind:"bounding";name:string;geometry:Geometry} |
  {kind:"point";name:string;geometry:Geometry;rotation?:number};
export interface ClippingAttachment { kind: "clipping"; name: string; geometry: Geometry; endSlot?: number; convex?: boolean; inverse?: boolean }
/** Open paths have 3n+1 control points; closed paths have 3n, with a cyclic end. */
export interface PathAttachment { kind: "path"; name: string; geometry: Geometry; closed?: boolean; constantSpeed?: boolean; lengths?: Float64Array }
export type Attachment = MeshAttachment | ShapeAttachment | ClippingAttachment | PathAttachment;
export interface Appearance {
  slots: readonly Slot[]; keys: readonly AttachmentKey[]; attachments: readonly Attachment[];
  skins?: readonly Skin[]; defaultBindings?: readonly (readonly [number, number])[];
}

/** Unrotated pixel dimensions. Trim offsetY is measured from the image bottom. */
export interface AtlasRegion {
  texture: number; u: number; v: number; u2: number; v2: number;
  originalWidth: number; originalHeight: number;
  width: number; height: number; offsetX: number; offsetY: number;
  /** Clockwise packing rotation. */
  rotation?: 0 | 90 | 180 | 270;
}

export function regionAttachment(name: string, region: AtlasRegion, width = region.originalWidth,
  height = region.originalHeight, x = 0, y = 0, rotation = 0): MeshAttachment {
  const left = (region.offsetX / region.originalWidth - 0.5) * width;
  const bottom = (region.offsetY / region.originalHeight - 0.5) * height;
  const right = left + region.width / region.originalWidth * width;
  const top = bottom + region.height / region.originalHeight * height;
  const positions = new Float64Array([left,bottom,right,bottom,right,top,left,top]);
  const angle = rotation * Math.PI / 180, cosine = Math.cos(angle), sine = Math.sin(angle);
  for (let i = 0; i < 8; i += 2) {
    const px = positions[i]!, py = positions[i + 1]!;
    positions[i] = x + px * cosine - py * sine; positions[i + 1] = y + px * sine + py * cosine;
  }
  const uv = [[0,1],[1,1],[1,0],[0,0]], uvs = new Float32Array(8);
  for (let i = 0; i < 4; i++) {
    let [u,v] = uv[i]!;
    for (let turn = 0; turn < (region.rotation ?? 0); turn += 90) [u,v] = [1-v!,u!];
    uvs[i * 2] = region.u + u! * (region.u2 - region.u); uvs[i * 2 + 1] = region.v + v! * (region.v2 - region.v);
  }
  return {kind:"mesh",name,geometry:new Geometry(positions),texture:region.texture,uvs,indices:new Uint32Array([0,1,2,2,3,0])};
}

export interface Draw {
  slot: number; attachment: number; texture: number; blend: BlendMode;
  vertices: Float32Array; uvs: Float32Array; indices: Uint32Array;
  vertexCount: number; indexCount: number;
  /** Clipping rewrites the index buffer in place. Unclipped indices are shared immutable data. */
  clipped: boolean;
  light: Float32Array; dark: Float32Array;
  /** Optional Core-owned GPU projection. CPU vertices remain readable. */
  skinning?: Skinning | null;
}

// Empty buffers have no mutable elements; real storage belongs to the instance.
const emptyDeform=new Float64Array(0),emptyVertices=new Float32Array(0),emptyIndices=new Uint32Array(0);

class AttachmentDraw implements Draw {
  attachment = -1; texture = 0; blend = BlendMode.Normal;
  private output: Float32Array = emptyVertices;
  uvs: Float32Array = emptyVertices;
  indices = emptyIndices;
  vertexCount = 0; indexCount = 0; clipped = false;
  readonly light = new Float32Array(4);
  readonly dark = new Float32Array(4);
  skinning: Skinning | null = null;
  constructor(private readonly state: AttachmentState, readonly slot: number) {}
  get vertices(): Float32Array { this.state.materialize(); return this.output; }
  set vertices(value: Float32Array) { this.output = value; }
}

class AttachmentState {
  attachment = -1;
  geometry: Geometry | null = null;
  sequence: Sequence | null=null;
  sequenceIndex=-1;
  deform = emptyDeform;
  buffer: Float32Array = emptyVertices;
  private pending = false;
  private bone = 0;
  private dx = 0;
  private dy = 0;
  private placed = false;
  private skin: Skinning | null = null;
  private skinGeometry: Geometry | null = null;
  clipped: MeshBuffer | null = null;
  readonly draw: Draw;
  constructor(slot: number) { this.draw = new AttachmentDraw(this,slot); }
  get vertices(): Float32Array { this.materialize(); return this.buffer; }
  set vertices(value: Float32Array) { this.pending = false; this.buffer = value; }
  prepare(frame: SkinningFrame | null, bone: number, mesh: MeshAttachment | null, scaleX: number, scaleY: number): void {
    this.pending = frame !== null;
    if (!frame) { this.draw.skinning = null; return; }
    if (this.skinGeometry !== this.geometry || this.bone !== bone) {
      const bindings = this.geometry!.skinning(bone);
      if (this.skin) this.skin.bindings = bindings;
      else this.skin = {bindings,frame,placement:new Float32Array(2)};
      this.skinGeometry = this.geometry;
    }
    this.bone = bone; this.dx = (mesh?.placement?.[0] ?? 0) * scaleX; this.dy = (mesh?.placement?.[1] ?? 0) * scaleY;
    this.placed = !!mesh?.placement;
    const skin = this.skin!; skin.frame = frame;
    skin.placement[0] = this.dx; skin.placement[1] = this.dy; this.draw.skinning = skin;
  }
  materialize(): void {
    if (!this.pending) return;
    this.pending = false;
    this.geometry!.writeWorld(this.skin!.frame.world, this.bone, null, this.buffer);
    if (this.placed) for (let i = 0; i < this.buffer.length; i += 2) {
      this.buffer[i]! += this.dx; this.buffer[i + 1]! += this.dy;
    }
  }
}

/** Reusable final geometry. Linked meshes share Geometry and therefore retain deformation. */
export class AttachmentFrame {
  readonly draws: Draw[] = [];
  readonly slots: AttachmentState[];
  /** Unconstrained attachment pose; aliases final slots unless a Slider writes it. */
  readonly poseSlots: AttachmentState[];
  readonly bindings: Int32Array;
  readonly overrides: Int32Array;
  readonly order: Int32Array;
  readonly appliedOrder: Int32Array;
  readonly active: Uint8Array;
  attachments: readonly Attachment[];
  private readonly clipper = new Clipper();
  private skinningFrame: SkinningFrame | null = null;

  constructor(readonly data: Appearance, private readonly constrainedSlots:Int32Array=new Int32Array(0), constrainedOrder=false) {
    this.attachments=data.attachments;
    this.active=new Uint8Array(data.slots.length).fill(1);
    this.bindings = new Int32Array(data.keys.length);
    this.overrides = new Int32Array(data.slots.length).fill(-2);
    this.order = Int32Array.from(data.slots, (_, i) => i);
    this.appliedOrder=constrainedOrder?this.order.slice():this.order;
    this.slots = data.slots.map((_, i) => new AttachmentState(i));
    this.poseSlots=constrainedSlots.length?this.slots.slice():this.slots;
    for(const slot of constrainedSlots)this.poseSlots[slot]=new AttachmentState(slot);
    this.setSkins([]);
  }

  setSkins(skins: readonly Skin[]): void {
    this.bindings.fill(-1);
    for (const [key, attachment] of this.data.defaultBindings ?? []) this.bindings[key] = attachment;
    for (const skin of skins) for (const [key, attachment] of skin.bindings) this.bindings[key] = attachment;
  }

  setupPose():void {
    this.overrides.fill(-2);
    for(let i=0;i<this.poseSlots.length;i++) {this.order[i]=i;this.poseSlots[i]!.deform.fill(0);this.poseSlots[i]!.sequenceIndex=-1;}
  }

  /** undefined restores the skin placeholder, null hides the slot. */
  setAttachment(slot: number, attachment: number | null | undefined): void {
    this.overrides[slot] = attachment === undefined ? -2 : attachment ?? -1;
  }

  deform(slot: number, applied=false): Float64Array | null {
    const state = (applied?this.slots:this.poseSlots)[slot]!;
    if (!state.geometry) return null;
    if (state.deform.length !== state.geometry.positions.length) state.deform = new Float64Array(state.geometry.positions.length);
    return state.deform;
  }

  /** Resolve selection before constraints or deformation sample the attachment. */
  resolve(slot: number, key: number, local=false): Attachment | null {
    const state=(local?this.poseSlots:this.slots)[slot]!,override=this.overrides[slot]!;
    const attachment=!this.active[slot]?-1:override===-2?(key<0?-1:this.bindings[key]!):override;
    state.attachment=attachment;
    if(attachment<0) {state.geometry=null;state.sequence=null;state.sequenceIndex=-1;return null;}
    const data=this.attachments[attachment]!;
    const sequence=data.kind==="mesh"?data.sequence??null:null;
    if(state.sequence!==sequence) {state.sequence=sequence;state.sequenceIndex=-1;}
    const geometry=sequence?sequenceFrame(sequence,state.sequenceIndex).geometry??data.geometry:data.geometry;
    if(state.geometry!==geometry) {
      state.geometry=geometry;state.deform=emptyDeform;
      const vertices=geometry.vertexCount*2;
      if(state.buffer.length!==vertices)state.vertices=new Float32Array(vertices);
    }
    return data;
  }

  /** Only Slider-owned attachment channels need an applied copy. */
  beginConstraints(pose:Float64Array,offset:number):void {
    if(this.appliedOrder!==this.order)this.appliedOrder.set(this.order);
    for(const slot of this.constrainedSlots) {
      this.resolve(slot,pose[offset+slot*8]!,true);
      const from=this.poseSlots[slot]!,to=this.slots[slot]!;
      to.attachment=from.attachment;to.geometry=from.geometry;
      to.sequence=from.sequence;to.sequenceIndex=from.sequenceIndex;
      if(to.deform.length!==from.deform.length)to.deform=new Float64Array(from.deform.length);
      to.deform.set(from.deform);
      const count=from.geometry?.vertexCount??0;
      if(to.buffer.length!==count*2)to.vertices=new Float32Array(count*2);
    }
  }

  update(pose: Float64Array, offset: number, world: Float64Array, tint: ArrayLike<number>, scaleX=1, scaleY=1, maxInfluences=0): void {
    this.draws.length = 0;
    this.clipper.active = false;
    if (maxInfluences) (this.skinningFrame ??= new SkinningFrame(world.length / 6)).update(world);
    const order = this.appliedOrder;
    for (let i = 0; i < order.length; i++) {
      const index = order[i]!;
      const slot = this.data.slots[index]!, state = this.slots[index]!, p = offset + index * 8;
      const data=this.resolve(index,pose[p]!);
      if(!data) {this.clipper.finish(index);continue;}
      const draw=state.draw;
      const deferred = data.kind === "mesh" && !this.clipper.active && !state.deform.length && state.geometry!.influences <= maxInfluences;
      state.prepare(deferred ? this.skinningFrame : null, slot.bone, data.kind === "mesh" ? data : null, scaleX, scaleY);
      if (!deferred) state.geometry!.writeWorld(world, slot.bone, state.deform.length ? state.deform : null, state.buffer);
      draw.vertices = state.buffer; draw.vertexCount = state.geometry!.vertexCount;
      if (data.kind === "clipping") this.clipper.start(state.vertices, data.endSlot ?? -1, data.convex, data.inverse);
      if (data.kind !== "mesh") { this.clipper.finish(index); continue; }
      if (!deferred) placeVertices(data, state.buffer, scaleX, scaleY);
      draw.attachment = state.attachment; draw.texture = data.texture; draw.blend = slot.blend ?? BlendMode.Normal;
      draw.uvs = data.uvs; draw.indices = data.indices;
      if(data.sequence) {
        const selected=sequenceFrame(data.sequence,state.sequenceIndex);
        draw.texture=selected.texture;draw.uvs=selected.uvs;
      }
      draw.indexCount = data.indices.length;
      draw.clipped = this.clipper.active;
      if (this.clipper.active) {
        const clipped = state.clipped ??= new MeshBuffer();
        this.clipper.clip(state.vertices, draw.uvs, data.indices, clipped);
        draw.vertices = clipped.vertices; draw.uvs = clipped.uvs; draw.indices = clipped.indices;
        draw.vertexCount = clipped.vertexCount; draw.indexCount = clipped.indexCount;
      }
      for (let i = 0; i < 4; i++) draw.light[i] = pose[p + 1 + i]! * tint[i]! * (data.color?.[i] ?? 1);
      for (let i = 0; i < 3; i++) draw.dark[i] = pose[p + 5 + i]!;
      draw.dark[3] = slot.dark ? 1 : 0;
      if (draw.indexCount) this.draws.push(draw);
      this.clipper.finish(index);
    }
  }

  bounds(slot: number): [number,number,number,number] | null {
    const state = this.slots[slot]!;
    if (state.attachment < 0) return null;
    const mesh = this.attachments[state.attachment]!.kind === "mesh";
    return mesh && !state.draw.indexCount ? null : bounds(state.draw.vertices, state.draw.vertexCount);
  }

  /** Last effective boundary before/after a slot. Hidden end slots finish before
   * either query; visible end slots remain inside the interval. */
  clipping(slot: number, before: boolean, out: ClippingBoundary): boolean {
    let active = -1, end = -1;
    for (const index of this.appliedOrder) {
      const attachment = this.slots[index]!.attachment;
      if (attachment < 0 && end === index) active = -1;
      if (index === slot && before) break;
      if (active < 0 && attachment >= 0) {
        const data = this.attachments[attachment]!;
        if (data.kind === "clipping") { active = index; end = data.endSlot ?? -1; }
      }
      if (index === slot) break;
      if (end === index) active = -1;
    }
    if (active < 0) return false;
    const attachment = this.slots[active]!.attachment, data = this.attachments[attachment]!;
    if (data.kind !== "clipping") return false;
    out.slot = active; out.attachment = attachment;
    out.prepare(this.slots[active]!.vertices,data.convex ?? false,data.inverse ?? false);
    return true;
  }

  /** Convex clip pieces for diagnostics; ordinary evaluation does no extra work. */
  clippingPolygonCount(): number {
    const clipper = new Clipper();
    let count = 0;
    for (const slot of this.appliedOrder) {
      const attachment = this.slots[slot]!.attachment;
      if (!clipper.active && attachment >= 0) {
        const data = this.attachments[attachment]!;
        if (data.kind === "clipping") {
          clipper.start(this.slots[slot]!.vertices,data.endSlot ?? -1,data.convex,data.inverse);
          count += clipper.polygonCount;
        }
      }
      clipper.finish(slot);
    }
    return count;
  }

  containsPoint(slot: number, x: number, y: number): boolean {
    const state = this.slots[slot]!;
    if (state.attachment < 0) return false;
    if (this.attachments[state.attachment]!.kind !== "mesh") return containsPoint(state.vertices, x, y);
    const draw = state.draw, v = draw.vertices;
    for (let i = 0; i < draw.indexCount; i += 3) {
      const a=draw.indices[i]!*2,b=draw.indices[i+1]!*2,c=draw.indices[i+2]!*2;
      const ab=(v[b]!-v[a]!)*(y-v[a+1]!)-(v[b+1]!-v[a+1]!)*(x-v[a]!);
      const bc=(v[c]!-v[b]!)*(y-v[b+1]!)-(v[c+1]!-v[b+1]!)*(x-v[b]!);
      const ca=(v[a]!-v[c]!)*(y-v[c+1]!)-(v[a+1]!-v[c+1]!)*(x-v[c]!);
      if ((ab>=0&&bc>=0&&ca>=0||ab<=0&&bc<=0&&ca<=0) && (ab!==0||bc!==0||ca!==0)) return true;
    }
    return false;
  }

  /** Queries final, already clipped geometry. A segment starting inside hits at zero. */
  intersectSegment(slot:number,ax:number,ay:number,bx:number,by:number):SegmentHit|null {
    const state=this.slots[slot]!;if(state.attachment<0)return null;
    if(this.containsPoint(slot,ax,ay))return {time:0,x:ax,y:ay,normalX:0,normalY:0};
    const mesh=this.attachments[state.attachment]!.kind==="mesh",draw=state.draw;
    const vertices=mesh?draw.vertices:state.vertices,count=mesh?draw.indexCount:vertices.length/2;
    let time=Infinity,nx=0,ny=0;
    for(let i=0;i<count;i++) {
      const a=(mesh?draw.indices[i]!:i)*2,b=(mesh?draw.indices[i-i%3+(i+1)%3]!:(i+1)%count)*2;
      const hit=segmentIntersection(ax,ay,bx,by,vertices[a]!,vertices[a+1]!,vertices[b]!,vertices[b+1]!);
      if(hit!==null&&hit<time) {time=hit;nx=vertices[b+1]!-vertices[a+1]!;ny=vertices[a]!-vertices[b]!;}
    }
    if(time===Infinity)return null;
    const length=Math.hypot(nx,ny),sign=nx*(bx-ax)+ny*(by-ay)>0?-1:1;
    return {time,x:ax+(bx-ax)*time,y:ay+(by-ay)*time,normalX:length?nx/length*sign:0,normalY:length?ny/length*sign:0};
  }
}
