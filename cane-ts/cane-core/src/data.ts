import type { Animation } from "./animation.js";
import { constraintSchedule } from "./constraints.js";
import type { Constraint } from "./constraints.js";
import type { Appearance } from "./attachments.js";

export enum Inherit { Normal, Translation, NoRotationOrReflection, NoScale, NoScaleOrReflection }
export enum BoneChannel { X, Y, Rotation, ScaleX, ScaleY, ShearX, ShearY, Inherit }

export interface Bone {
  name: string;
  /** Parent-first numeric indices. -1 is a root. */
  parent: number;
  length?: number;
  x?: number; y?: number; rotation?: number;
  scaleX?: number; scaleY?: number; shearX?: number; shearY?: number;
  inherit?: Inherit;
  skinRequired?: boolean;
}
type PackedBone = Pick<Bone, "name" | "length" | "skinRequired"> & {parent: number | null; setup: readonly number[]};

/** Shared compiled data. Names are used only for host lookup, never during evaluation. */
export class SkeletonData {
  readonly parents: Int32Array;
  readonly lengths: Float64Array;
  readonly setup: Float64Array;
  readonly boneNames: ReadonlyMap<string, number>;
  readonly animations: ReadonlyMap<string, Animation>;
  readonly schedule: Int32Array;
  readonly constraintOffsets: Int32Array;
  readonly constraints: readonly Constraint[];
  readonly slotOffset: number;
  readonly skinRequired: Uint8Array;
  readonly sliderSlots: Int32Array;
  readonly sliderOrder: boolean;

  constructor(bones: readonly (Bone | PackedBone)[], animations: readonly Animation[] = [], constraints: readonly Constraint[] = [], readonly appearance?: Appearance, readonly referenceScale=100) {
    constraints = constraints.map(c => c.kind === "transform" ? {...c, bones:[...c.bones].sort((a,b)=>a-b)} : c);
    this.constraints = constraints;
    this.parents = new Int32Array(bones.length);
    this.skinRequired = new Uint8Array(bones.length);
    this.lengths = new Float64Array(bones.length);
    let channels = bones.length * 8;
    this.constraintOffsets = Int32Array.from(constraints, c => { const offset = channels; channels += c.kind === "slider" ? 2 : c.kind === "path" ? 5 : c.kind==="physics"?7:6; return offset; });
    this.slotOffset = channels;
    const sliderSlots=new Set<number>();let sliderOrder=false;
    for(const c of constraints)if(c.kind==="slider") {
      for(const t of c.animation.timelines)if(t.kind==="attachment")sliderSlots.add((t.channel-channels)/8);
      for(const t of c.animation.deforms)sliderSlots.add(t.slot);
      for(const t of c.animation.sequences)sliderSlots.add(t.slot);
      sliderOrder ||= c.animation.drawOrders.length>0;
    }
    this.sliderSlots=Int32Array.from(sliderSlots);this.sliderOrder=sliderOrder;
    this.setup = new Float64Array(channels + (appearance ? appearance.slots.length * 8 : 0));
    const names = new Map<string, number>();
    for (let i = 0; i < bones.length; i++) {
      const b = bones[i]!, p = i * 8;
      names.set(b.name, i);
      this.parents[i] = b.parent ?? -1;
      this.skinRequired[i] = b.skinRequired ? 1 : 0;
      this.lengths[i] = b.length ?? 0;
      if ("setup" in b) this.setup.set(b.setup, p);
      else this.setup.set([b.x ?? 0, b.y ?? 0, b.rotation ?? 0, b.scaleX ?? 1, b.scaleY ?? 1,
        b.shearX ?? 0, b.shearY ?? 0, b.inherit ?? Inherit.Normal], p);
    }
    this.boneNames = names;
    this.animations = new Map(animations.map(a => [a.name, a]));
    for (let i = 0; i < constraints.length; i++) {
      const c = constraints[i]!;
      this.setup.set(c.kind === "ik" ? [c.mix ?? 1, c.bend ?? 1, c.softness ?? 0, c.compress ? 1 : 0,
        c.stretch ? 1 : 0, c.scaleY ?? 0] : c.kind === "slider" ? [c.time ?? 0, c.mix ?? 1]
        : c.kind === "path" ? [c.position??0,c.spacing??0,c.mixRotate??1,c.mixX??1,c.mixY??1]
        : c.kind==="physics"?[c.inertia??.5,c.strength??100,c.damping??.85,c.massInverse??1,c.wind??0,c.gravity??0,c.mix??1]
        : (c.mix ?? [1, 1, 1, 1, 1, 1]), this.constraintOffsets[i]!);
    }
    this.schedule = constraintSchedule(this.parents, constraints, appearance);
    if (appearance) {
      for (let i = 0; i < appearance.slots.length; i++) {
        const s = appearance.slots[i]!, p = channels + i * 8;
        this.setup[p] = s.attachment ?? -1;
        for (let component = 0; component < 4; component++) this.setup[p + 1 + component] = s.color?.[component] ?? 1;
        for (let component = 0; component < 3; component++) this.setup[p + 5 + component] = s.dark?.[component] ?? 0;
      }
    }
  }
}
