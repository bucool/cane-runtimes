import { ClippingBoundary } from "@cane-runtime/core";
import type { Skeleton } from "@cane-runtime/core";

export interface SlotOptions { before?: boolean; followAttachment?: boolean; clip?: boolean }

class MountRoot extends Laya.Sprite {
  override destroy(children = true): void {
    if (this.destroyed) return;
    // Detach the mask before Laya frees this node's transform, not during deferred component disposal.
    this.mask = null!;
    super.destroy(children);
  }
}

/** The owned anchor follows the final bone affine; the game's local transform is left intact. */
export class CaneMount {
  readonly root = new MountRoot();
  readonly anchor = new Laya.Sprite();
  private readonly boundary = new ClippingBoundary();
  private readonly polygon: number[] = [];
  private mask: Laya.Sprite | null = null;
  private white: Laya.Texture | null = null;
  private vertices = new Float32Array(0);
  private uvs = new Float32Array(0);
  private indices = new Uint32Array(0);
  private readonly bounds = new Laya.Rectangle();

  constructor(readonly object: Laya.Sprite, readonly bone: number, readonly slot: number,
    readonly options: SlotOptions, parent: Laya.Sprite) {
    parent.addChild(this.root); this.root.addChild(this.anchor); this.anchor.addChild(object);
  }

  update(skeleton: Skeleton): void {
    const frame = skeleton.frame!, slot = this.slot;
    const visible = slot < 0 ? skeleton.activeBones[this.bone] : frame.active[slot] &&
      (!this.options.followAttachment || frame.slots[slot]!.attachment >= 0);
    this.root.visible = !!visible && !this.object.destroyed;
    if (!this.root.visible) return;
    const m = this.bone * 6, world = skeleton.world;
    const a = world[m]!, b = -world[m + 1]!, c = -world[m + 2]!, d = world[m + 3]!;
    this.anchor.pos(world[m + 4]!, -world[m + 5]!);
    this.anchor.scale(Math.hypot(a, b), Math.hypot(c, d));
    this.anchor.skew(Math.atan2(c, d) * 180 / Math.PI, Math.atan2(b, a) * 180 / Math.PI);
    const clipped = slot >= 0 && this.options.clip !== false && frame.clipping(slot, this.options.before ?? false, this.boundary);
    if (!clipped || this.boundary.inverse && !this.boundary.polygonCount) {
      if (this.root.mask) this.root.mask = null!;
      return;
    }
    if (!this.boundary.polygonCount) { this.root.visible = false; return; }
    this.mask ??= new Laya.Sprite();
    const points = this.boundary.vertices;
    for (let i = 0; i < points.length; i += 2) { this.polygon[i] = points[i]!; this.polygon[i + 1] = -points[i + 1]!; }
    this.polygon.length = points.length;
    this.mask.graphics.clear();
    if (this.boundary.inverse) {
      const bounds = this.anchor.getBounds(this.bounds);
      this.mask.graphics.drawRect(bounds.x, bounds.y, bounds.width, bounds.height, "#ffffff");
      // Core supplies the convex boundary for inverse clipping. Erase its triangle fan in the mask pass.
      if (this.vertices.length !== this.polygon.length) {
        this.vertices = new Float32Array(this.polygon.length); this.uvs = new Float32Array(this.polygon.length);
        this.indices = new Uint32Array((this.polygon.length / 2 - 2) * 3);
        for (let i = 0; i < this.indices.length; i += 3) {
          this.indices[i + 1] = i / 3 + 1; this.indices[i + 2] = i / 3 + 2;
        }
      }
      this.vertices.set(this.polygon);
      this.white ??= new Laya.Texture(Laya.Texture2D.whiteTexture);
      this.mask.graphics.drawTriangles(this.white, 0, 0, this.vertices, this.uvs, this.indices, null, 1, "#ffffff", "destinationOut");
    } else {
      this.mask.graphics.drawPoly(0, 0, this.polygon, "#ffffff");
    }
    this.root.mask = this.mask;
  }

  detach(): void {
    if (!this.object.destroyed && this.object.parent === this.anchor) this.root.parent?.addChild(this.object);
    this.root.destroy(true); this.mask?.destroy(true); this.white?.destroy();
  }
}

export class Mounts {
  readonly items: CaneMount[] = [];
  readonly ordered: CaneMount[] = [];
  readonly positions: number[] = [];
  readonly breaks = new Set<number>();

  plan(skeleton: Skeleton): void {
    this.ordered.length = this.positions.length = 0; this.breaks.clear();
    if (!this.items.length) return;
    for (let i = this.items.length - 1; i >= 0; i--) {
      const mount = this.items[i]!;
      if (mount.object.destroyed) { mount.detach(); this.items.splice(i, 1); }
      else mount.update(skeleton);
    }
    const frame = skeleton.frame;
    if (!frame) { this.insert(-1, false, 0); return; }
    let draw = 0;
    for (const slot of frame.appliedOrder) {
      this.insert(slot, true, draw);
      while (draw < frame.draws.length && frame.draws[draw]!.slot === slot) draw++;
      this.insert(slot, false, draw);
    }
    this.insert(-1, false, draw);
  }

  private insert(slot: number, before: boolean, draw: number): void {
    for (const item of this.items) if (item.slot === slot && (item.options.before ?? false) === before && item.root.visible) {
      this.breaks.add(draw); this.ordered.push(item); this.positions.push(draw);
    }
  }

  remove(object: Laya.Sprite): void {
    const index = this.items.findIndex(item => item.object === object);
    if (index >= 0) this.items.splice(index, 1)[0]!.detach();
  }
  clear(): void { for (const item of this.items) item.detach(); this.items.length = 0; }
}
