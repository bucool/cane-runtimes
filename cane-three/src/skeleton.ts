import { AnimationState, Skeleton, type RuntimeEvent } from "@cane-runtime/core-v2";
import { Group, Matrix4, Object3D } from "three";
import type { CaneAsset } from "./asset.js";
import { CaneBatch } from "./batch.js";
import { SlotMount, type SlotOptions } from "./mount.js";

/** A Y-up skeleton in the local XY plane of a Three scene object. */
export class CaneSkeleton extends Group {
  readonly skeleton: Skeleton;
  readonly state = new AnimationState();
  beforeWorldUpdate?: (skeleton: Skeleton) => void;
  afterGeometryUpdate?: (skeleton: Skeleton) => void;
  onEvent?: (event: RuntimeEvent) => void;
  private readonly batches: CaneBatch[] = [];
  private readonly slots = new Map<number, SlotMount>();
  private readonly bones = new Map<number, Object3D>();
  private readonly motion: Matrix4 | null;
  private previousWorld: Matrix4 | null = null;

  constructor(readonly asset: CaneAsset) {
    super();
    this.skeleton = new Skeleton(asset.runtime.data);
    this.motion = this.skeleton.physics.some(Boolean) ? new Matrix4() : null;
    this.refresh();
  }

  update(deltaSeconds: number): void {
    this.state.update(deltaSeconds);
    this.state.apply(this.skeleton);
    this.beforeWorldUpdate?.(this.skeleton);
    if (this.motion) this.applyHostMotion(this.motion);
    this.skeleton.updateWorld(deltaSeconds);
    this.skeleton.updateGeometry();
    this.afterGeometryUpdate?.(this.skeleton);
    this.refresh();
    try { if (this.onEvent) for (const event of this.state.events) this.onEvent(event); }
    finally { this.state.events.length = 0; }
  }

  /** Project a pose already evaluated by the Core, without advancing animation or physics. */
  refresh(): void {
    for (const [bone, anchor] of this.bones) this.poseAnchor(anchor, bone);
    const frame = this.skeleton.frame;
    if (!frame) return;
    const draws = frame.draws;
    if (!this.slots.size) { this.batch(0).apply(draws, 0, draws.length); return; }
    let start = 0, at = 0, batch = 0, order = 0;
    const segment = (end: number) => {
      if (end > start) {
        const mesh = this.batch(batch++);
        mesh.renderOrder = order++; mesh.apply(draws, start, end);
      }
      start = end;
    };
    for (const slot of frame.appliedOrder) {
      const before = at;
      if (draws[at]?.slot === slot) at++;
      const mount = this.slots.get(slot);
      if (!mount) continue;
      segment(mount.options.before ? before : at);
      this.poseAnchor(mount.anchor, frame.data.slots[slot]!.bone);
      mount.update(this.skeleton, order++, this.renderOrder);
    }
    segment(draws.length);
    for (; batch < this.batches.length; batch++) this.batches[batch]!.visible = false;
  }

  /** Attach ordinary Three objects to this anchor; their local transforms remain game-owned. */
  boneAnchor(bone: number): Object3D {
    let anchor = this.bones.get(bone);
    if (!anchor) {
      if (!Number.isInteger(bone) || bone < 0 || bone >= this.skeleton.activeBones.length) throw new RangeError("Unknown Cane bone");
      anchor = new Object3D(); anchor.matrixAutoUpdate = false;
      this.add(anchor); this.bones.set(bone, anchor); this.poseAnchor(anchor, bone);
    }
    return anchor;
  }

  setSlotObject(slot: number, object: Object3D | null, options: SlotOptions = {}): Object3D | null {
    if (!this.skeleton.frame?.slots[slot]) throw new RangeError("Unknown Cane slot");
    const previous = this.slots.get(slot);
    if (previous) { previous.dispose(); this.slots.delete(slot); }
    if (object) {
      this.slots.set(slot, new SlotMount(this, slot, object, options, () => this.setSlotObject(slot, null)));
    }
    if (!this.slots.size) {
      for (const mesh of this.batches.splice(1)) { mesh.removeFromParent(); mesh.geometry.dispose(); }
      if (this.batches[0]) this.batches[0].renderOrder = 0;
    }
    this.refresh();
    return previous?.object ?? null;
  }

  /** Start a new motion reference on the next update, e.g. after teleporting. */
  resetHostMotion(): void { this.previousWorld = null; }

  private applyHostMotion(change: Matrix4): void {
    this.updateWorldMatrix(true, false);
    const current = this.matrixWorld, previous = this.previousWorld;
    if (previous?.equals(current)) return;
    if (current.determinant() === 0) { this.previousWorld = null; return; }
    if (!previous) { this.previousWorld = current.clone(); return; }
    const m = change.copy(current).invert().multiply(previous).elements;
    const angle = -Math.atan2(m[1], m[0]) * 180 / Math.PI;
    for (const spring of this.skeleton.physics) if (spring) {
      if (angle) spring.rotate(0, 0, angle);
      spring.translate(-m[12], -m[13]);
    }
    previous.copy(current);
  }

  private poseAnchor(anchor: Object3D, bone: number): void {
    const m = this.skeleton.world, i = bone * 6;
    anchor.matrix.set(m[i]!, m[i + 2]!, 0, m[i + 4]!, m[i + 1]!, m[i + 3]!, 0, m[i + 5]!, 0, 0, 1, 0, 0, 0, 0, 1);
    anchor.matrixWorldNeedsUpdate = true;
    anchor.visible = !!this.skeleton.activeBones[bone];
  }

  private batch(index: number): CaneBatch {
    if (!this.batches[index]) { const mesh = new CaneBatch(this.asset); this.add(mesh); this.batches.push(mesh); }
    const mesh = this.batches[index]!;
    mesh.castShadow = this.castShadow; mesh.receiveShadow = this.receiveShadow;
    return mesh;
  }

  dispose(): void {
    for (const mount of this.slots.values()) mount.dispose();
    for (const anchor of this.bones.values()) { anchor.clear(); anchor.removeFromParent(); }
    for (const mesh of this.batches) { mesh.geometry.dispose(); mesh.removeFromParent(); }
    this.slots.clear(); this.bones.clear(); this.batches.length = 0;
    this.removeFromParent();
  }
}
