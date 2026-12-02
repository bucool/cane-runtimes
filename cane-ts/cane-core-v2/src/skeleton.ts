import { SkeletonData } from "./data.js";
import { DEG, RAD, localToWorld, updateBone, syncBone, worldToLocal } from "./math.js";
import { solveIk } from "./ik.js";
import { matchedTransformOffsets, solveTransform } from "./transform.js";
import { SliderState, solveSlider } from "./slider.js";
import { AttachmentFrame, placeVertices } from "./attachments.js";
import { PathPosition, PathState, solvePath } from "./path.js";
import { PhysicsMode, PhysicsState, solvePhysics } from "./physics.js";
import { constraintSchedule } from "./constraints.js";
import type { Attachment, Skin } from "./attachments.js";

/** One instance owns all mutable state. Matrices stay valid until updateWorld is called again. */
export class Skeleton {
  readonly pose: Float64Array;
  readonly world: Float64Array;
  /** @internal Local workspace; use applied for a fully resolved pose. */
  readonly working: Float64Array;
  private readonly dirtyLocal: Uint8Array;
  private readonly localBases: Float64Array;
  /** @internal Reused initial rotations/scales for the longest IK chain. */
  readonly ikPose: Float64Array;
  private readonly sliders: (SliderState | null)[];
  private readonly paths: (PathState | null)[];
  readonly physics: (PhysicsState | null)[];
  readonly wind=new Float64Array([1,0]);
  readonly gravity=new Float64Array([0,-1]);
  /** Reused by constraints, never retained by shared data. */
  readonly sourceTransform = new Float64Array(6);
  readonly tint = new Float64Array([1,1,1,1]);
  readonly frame: AttachmentFrame | null;
  readonly activeBones: Uint8Array;
  readonly activeConstraints: Uint8Array;
  private hostSkins: readonly Skin[]=[];
  private skinOverride=-2;
  private schedule: Int32Array;
  x = 0; y = 0; scaleX = 1; scaleY = 1;

  constructor(readonly data: SkeletonData) {
    this.pose = data.setup.slice(); this.world = new Float64Array(data.parents.length * 6);
    this.dirtyLocal=new Uint8Array(data.parents.length);
    this.localBases = new Float64Array(data.parents.length * 9).fill(NaN);
    this.ikPose=new Float64Array(data.constraints.reduce((n,c)=>c.kind==="ik"&&c.bones.length>2?Math.max(n,c.bones.length*3):n,0));
    this.working = data.constraints.length ? new Float64Array(this.pose.length) : this.pose;
    this.sliders = data.constraints.map(c => c.kind === "slider" ? new SliderState(c.animation) : null);
    this.frame = data.appearance ? new AttachmentFrame(data.appearance,data.sliderSlots,data.sliderOrder) : null;
    this.paths = data.constraints.map(c=>c.kind==="path"?new PathState(c.bones.length):null);
    this.physics=data.constraints.map(c=>c.kind==="physics"?new PhysicsState():null);
    this.activeBones=new Uint8Array(data.parents.length);
    this.activeConstraints=new Uint8Array(data.constraints.length);
    this.schedule=data.schedule;
    this.setSkins([]);
    this.updateWorld(0,PhysicsMode.Reset);
    this.updateGeometry();
  }

  setupPose(): void { this.pose.set(this.data.setup);this.frame?.setupPose(); }

  setSkins(skins: readonly Skin[]): void {
    this.hostSkins=skins.slice();this.skinOverride=-2;
    this.applySkins(skins);
  }

  /** -2 uses host skins, -1 the default, otherwise a shared skin index. */
  get animationSkin(): number {return this.skinOverride;}

  /** @internal Changes only when an animation key changes the selected skin. */
  setAnimationSkin(skin: number): void {
    if(skin===this.skinOverride)return;
    this.skinOverride=skin;
    this.applySkins(skin===-2?this.hostSkins:skin===-1?[]:[this.data.appearance!.skins![skin]!]);
  }

  private applySkins(skins: readonly Skin[]): void {
    const previous=this.activeConstraints.slice();
    this.frame?.setSkins(skins);
    for(let i=0;i<this.activeBones.length;i++)this.activeBones[i]=1-this.data.skinRequired[i]!;
    for(let i=0;i<this.activeConstraints.length;i++)this.activeConstraints[i]=this.data.constraints[i]!.skinRequired?0:1;
    for(const skin of skins) {
      for(const bone of skin.bones??[])for(let b=bone;b>=0;b=this.data.parents[b]!)this.activeBones[b]=1;
      for(const c of skin.constraints??[])this.activeConstraints[c]=1;
    }
    for(let i=0;i<this.activeConstraints.length;i++) {
      const c=this.data.constraints[i]!,source=c.kind==="ik"?c.target:c.kind==="path"?this.data.appearance!.slots[c.slot]!.bone:
        c.kind==="physics"?c.bone:c.kind==="transform"?c.source:c.source?.bone;
      if(source!==undefined&&!this.activeBones[source])this.activeConstraints[i]=0;
      if(this.activeConstraints[i]&&!previous[i])this.physics[i]?.reset();
    }
    if(this.frame)for(let i=0;i<this.frame.active.length;i++)this.frame.active[i]=this.activeBones[this.frame.data.slots[i]!.bone]!;
    this.rebuildSchedule();
  }

  /** Adds a runtime-created attachment to this instance, without changing shared data. */
  addAttachment(attachment: Attachment): number {
    const frame=this.frame!,index=frame.attachments.length;
    frame.attachments=[...frame.attachments,attachment];
    if(attachment.kind==="path")this.rebuildSchedule();
    return index;
  }

  private rebuildSchedule(): void {
    const frame=this.frame;
    const plan=frame&&frame.attachments!==frame.data.attachments?
      constraintSchedule(this.data.parents,this.data.constraints,{...frame.data,attachments:frame.attachments}):this.data.schedule;
    this.schedule=this.activeBones.every(Boolean)&&this.activeConstraints.every(Boolean)?plan:
      plan.filter(step=>step>=0?this.activeBones[step]!==0:~step<this.data.constraints.length?
        this.activeConstraints[~step]!==0:this.activeBones[~step-this.data.constraints.length]!==0);
  }

  updateWorld(delta=0,mode=delta===0?PhysicsMode.Pose:PhysicsMode.Update): void {
    if (this.data.constraints.length) this.working.set(this.pose);
    this.dirtyLocal.fill(0);
    if(this.data.sliderSlots.length||this.data.sliderOrder)this.frame?.beginConstraints(this.pose,this.data.slotOffset);
    const schedule = this.schedule;
    for (let i = 0; i < schedule.length; i++) {
      const step = schedule[i]!;
      if (step >= 0) this.updateBone(step);
      else if(~step>=this.data.constraints.length)this.ensureLocal(~step-this.data.constraints.length);
      else {
        const c = this.data.constraints[~step]!, offset = this.data.constraintOffsets[~step]!;
        if (c.kind === "ik") solveIk(this, c, offset);
        else if (c.kind === "transform") solveTransform(this, c, offset);
        else if(c.kind === "slider") solveSlider(this, c, offset, this.sliders[~step]!);
        else if(c.kind==="path") solvePath(this,c,offset,this.paths[~step]!);
        else solvePhysics(this,c,offset,this.physics[~step]!,delta,mode);
      }
    }
  }

  updateBone(i: number): void {
    updateBone(i, this.data.parents[i]!, this.working, this.world, this.localBases, this.scaleX, this.scaleY, this.x, this.y);
  }

  get applied(): Float64Array {
    for(let i=0;i<this.dirtyLocal.length;i++)this.ensureLocal(i);
    return this.working;
  }

  /** @internal A world-space constraint defers local decomposition until needed. */
  invalidateLocal(i:number):void {this.dirtyLocal[i]=1;}
  /** @internal Resolve only compiled local dependencies or an explicit query. */
  ensureLocal(i:number):void {if(this.dirtyLocal[i])this.syncBone(i);}

  syncBone(i: number): void {
    this.dirtyLocal[i]=0;
    syncBone(i, this.data.parents[i]!, this.working, this.world, this.scaleX, this.scaleY, this.x, this.y);
  }

  /** A positive limit permits deferred GPU skinning; CPU vertex queries still return final geometry. */
  updateGeometry(maxInfluences=0): void {
    this.frame?.update(this.working, this.data.slotOffset, this.world, this.tint, this.scaleX, this.scaleY, maxInfluences);
  }

  localToWorld(bone: number, x: number, y: number): [number, number] {
    return localToWorld(this.world, bone, x, y);
  }

  worldToLocal(bone: number, x: number, y: number): [number, number] | null {
    return worldToLocal(this.world, bone, x, y);
  }

  /** Offsets preserving the first constrained bone: rotation, X, Y, scale X,
   * scale Y, shear Y. Null means the mapping or collapsed source cannot match. */
  matchedTransformOffsets(constraint: number): Float64Array | null {
    const data = this.data.constraints[constraint]!;
    return data.kind === "transform" ? matchedTransformOffsets(this, data) : null;
  }

  /** Last actual source value (null for manual time) and resolved animation time. */
  sliderSample(constraint: number): [number | null, number] | null {
    const state = this.sliders[constraint];
    return this.activeConstraints[constraint] && state?.sampled ? [state.sourceValue, state.time] : null;
  }

  /** Base geometry, including inactive attachments. Deform uses binding space per
   * influence. Selection, sequence, clipping and instance state stay unchanged. */
  attachmentVertices(slot: number, attachment: number, deform: Float64Array | null, out: Float32Array): void {
    const frame = this.frame!, data = frame.attachments[attachment]!;
    data.geometry.writeWorld(this.world, frame.data.slots[slot]!.bone, deform, out);
    if (data.kind === "mesh") placeVertices(data, out, this.scaleX, this.scaleY);
  }

  /** Last path targets as [world x, world y, tangent radians] triples. */
  pathPoints(constraint: number): Float64Array | null {
    const path = this.paths[constraint];
    return this.activeConstraints[constraint] && path?.pointCount ? path.points() : null;
  }

  /** Samples the last path in its fixed/percent units without changing the pose. */
  pathSampleAt(constraint: number, position: number, out: Float64Array): boolean {
    const path = this.paths[constraint], data = this.data.constraints[constraint]!;
    if (!this.activeConstraints[constraint] || !path?.pointCount || data.kind !== "path") return false;
    path.samplePoint(position * (data.positionMode === PathPosition.Percent ? path.total : 1), out);
    return true;
  }

  /** Last world length and whether the path wraps. */
  pathExtent(constraint: number): [number, boolean] | null {
    const path = this.paths[constraint];
    return this.activeConstraints[constraint] && path?.pointCount ? [path.total, path.closed] : null;
  }

  /** Base point position and orientation, including inactive attachments. */
  attachmentPoint(slot: number, attachment: number): [number,number,number] | null {
    const frame = this.frame, point = frame?.attachments[attachment];
    if (!frame || point?.kind !== "point") return null;
    const bone = frame.data.slots[slot]!.bone, position = new Float64Array(2);
    point.geometry.writeWorld(this.world, bone, null, position);
    return [position[0]!, position[1]!, this.pointRotation(bone, point.rotation ?? 0)];
  }

  private pointRotation(bone: number, rotation: number): number {
    const w=bone*6,r=rotation*DEG,c=Math.cos(r),s=Math.sin(r);
    return Math.atan2(this.world[w+1]!*c+this.world[w+3]!*s,this.world[w]!*c+this.world[w+2]!*s)*RAD;
  }

  /** Position and orientation from the last evaluated point attachment. */
  point(slot: number): [number,number,number] | null {
    const frame=this.frame,state=frame?.slots[slot];
    if(!frame||!state||state.attachment<0)return null;
    const point=frame.attachments[state.attachment]!;if(point.kind!=="point")return null;
    return [state.vertices[0]!,state.vertices[1]!,this.pointRotation(frame.data.slots[slot]!.bone,point.rotation??0)];
  }
}
