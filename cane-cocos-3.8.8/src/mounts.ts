import { isValid, Mask, Node, UISkew, UITransform } from "cc";
import type { Graphics } from "cc";
import { ClippingBoundary } from "@cane-runtime/core";
import type { Skeleton } from "@cane-runtime/core";

export interface SlotOptions {
  before?: boolean;
  followAttachment?: boolean;
  clip?: boolean;
}

/** The object keeps its own local transform; only the owned anchor follows the bone. */
export class SlotMount {
  readonly root = new Node("Cane slot");
  readonly anchor = new Node("Cane bone");
  readonly before: boolean;
  visible = true;
  private readonly skew: UISkew;
  private readonly boundary = new ClippingBoundary();
  private mask: Mask | null = null;

  constructor(readonly slot: number, readonly object: Node, parent: Node, readonly options: SlotOptions) {
    this.before = options.before ?? false;
    this.root.layer = this.anchor.layer = parent.layer;
    this.root.addComponent(UITransform);
    this.skew = this.anchor.addComponent(UISkew);
    this.skew.rotational = true;
    this.root.addChild(this.anchor);
    // Configure skew before activation: JSB synchronizes its mode in onEnable.
    parent.addChild(this.root);
    this.anchor.addChild(object);
  }

  update(skeleton: Skeleton): void {
    const frame = skeleton.frame!, bone = frame.data.slots[this.slot]!.bone;
    const visible = frame.active[this.slot] && (!this.options.followAttachment || frame.slots[this.slot]!.attachment >= 0);
    const clipped = this.options.clip !== false && frame.clipping(this.slot, this.before, this.boundary);
    this.visible = !!visible && (!clipped || this.boundary.inverse || this.boundary.polygonCount > 0);
    if (!this.visible) return;
    const p = bone * 6, world = skeleton.world;
    const a = world[p]!, b = world[p + 1]!, c = world[p + 2]!, d = world[p + 3]!;
    this.anchor.setPosition(world[p + 4]!, world[p + 5]!, 0);
    this.anchor.setScale(Math.hypot(a, b), Math.hypot(c, d), 1);
    this.skew.setSkew(Math.atan2(c, d) * 180 / Math.PI, Math.atan2(b, a) * 180 / Math.PI);
    if (clipped && this.boundary.polygonCount) {
      this.mask ??= this.root.addComponent(Mask);
      this.mask.type = Mask.Type.GRAPHICS_STENCIL;
      this.mask.enabled = true; this.mask.inverted = this.boundary.inverse;
      const graphics = this.mask.subComp as Graphics, vertices = this.boundary.vertices;
      graphics.clear();
      graphics.moveTo(vertices[0]!, vertices[1]!);
      for (let i = 2; i < vertices.length; i += 2) graphics.lineTo(vertices[i]!, vertices[i + 1]!);
      graphics.close(); graphics.fill();
    } else if (this.mask) this.mask.enabled = false;
  }

  detach(): void {
    if (isValid(this.object) && this.object.parent === this.anchor) this.object.setParent(this.root.parent);
    this.root.removeFromParent(); this.root.destroy();
  }
}

/** Optional insertion points; the ordinary renderer does no slot traversal without mounts. */
export class SlotMounts {
  readonly items: SlotMount[] = [];
  readonly breaks = new Set<number>();
  readonly ordered: SlotMount[] = [];
  readonly positions: number[] = [];

  update(skeleton: Skeleton): void {
    for (const item of this.items) if (isValid(item.object)) item.update(skeleton);
  }

  plan(skeleton: Skeleton): void {
    this.breaks.clear(); this.ordered.length = this.positions.length = 0;
    if (!this.items.length) return;
    const frame = skeleton.frame!;
    let draw = 0;
    for (const slot of frame.appliedOrder) {
      this.insert(slot, true, draw);
      while (draw < frame.draws.length && frame.draws[draw]!.slot === slot) draw++;
      this.insert(slot, false, draw);
    }
  }

  private insert(slot: number, before: boolean, draw: number): void {
    for (const item of this.items) {
      if (item.slot !== slot || item.before !== before || !isValid(item.object)) continue;
      if (!item.visible || !item.root.active) continue;
      this.breaks.add(draw); this.positions.push(draw); this.ordered.push(item);
    }
  }

  remove(object: Node): void {
    const index = this.items.findIndex(item => item.object === object);
    if (index >= 0) this.items.splice(index, 1)[0]!.detach();
  }

  clear(): void {
    for (const item of this.items) item.detach();
    this.items.length = this.ordered.length = this.positions.length = 0;
    this.breaks.clear();
  }
}
