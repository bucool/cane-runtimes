import { AnimationState, Skeleton, SkeletonData, type RuntimeAsset, type RuntimeEvent, type TextureData } from "@cane-runtime/core";
import { Container, Matrix, type Ticker, type Texture } from "pixi.js";
import { CaneView, type BlendColorSpace } from "./view.js";
import { SlotMask } from "./slot-mask.js";

interface SlotObject { container: Container; followAttachment: boolean; before: boolean; mask: SlotMask }

/** Animation host plus a thin projection of the kernel's final draws. */
export class Cane extends Container {
  readonly skeleton: Skeleton;
  readonly state = new AnimationState();
  readonly view: CaneView;
  beforeWorldUpdate?: (skeleton: Skeleton) => void;
  afterGeometryUpdate?: (skeleton: Skeleton) => void;
  /** Delivered after the frame is evaluated. Events are consumed on every update. */
  onEvent?: (event: RuntimeEvent) => void;
  private readonly views: CaneView[];
  private readonly textureData: readonly TextureData[];
  private readonly slotObjects = new Map<number, SlotObject>();
  private readonly matrix = new Matrix();
  private ticker: Ticker | null = null;

  constructor(asset: RuntimeAsset | SkeletonData, readonly textures: readonly Texture[]) {
    super({label: "Cane"});
    this.skeleton = new Skeleton(asset instanceof SkeletonData ? asset : asset.data);
    const twoColor = this.skeleton.data.appearance?.slots.some(slot => !!slot.dark) ?? false;
    this.textureData = asset instanceof SkeletonData ? [] : asset.textures;
    this.view = new CaneView(textures, twoColor, this.textureData);
    this.views = [this.view];
    this.addChild(this.view);
    this.refresh();
  }

  get blendColorSpace(): BlendColorSpace { return this.view.blendColorSpace; }
  set blendColorSpace(value: BlendColorSpace) {
    for (const view of this.views) view.blendColorSpace = value;
  }

  update(delta: number): void {
    this.state.update(delta);
    this.state.apply(this.skeleton);
    this.beforeWorldUpdate?.(this.skeleton);
    this.skeleton.updateWorld(delta);
    this.skeleton.updateGeometry();
    this.afterGeometryUpdate?.(this.skeleton);
    this.refresh();
    const onEvent = this.onEvent;
    if (onEvent) for (const event of this.state.events) onEvent(event);
    this.state.events.length = 0;
  }

  /** Reuses evaluated geometry; does not sample animation or advance Physics. */
  refresh(): void {
    const frame = this.skeleton.frame;
    if (!frame) return;
    const draws = frame.draws;
    if (!this.slotObjects.size) {
      this.view.apply(draws);
      return;
    }
    let at = 0, start = 0, viewIndex = 0, childIndex = 0;
    const segment = (end: number) => {
      let view = this.views[viewIndex++];
      if (!view) {
        view = new CaneView(this.textures, this.view.twoColor, this.textureData);
        view.blendColorSpace = this.blendColorSpace;
        this.views.push(view);
        this.addChild(view);
      }
      this.setChildIndex(view, childIndex++);
      view.apply(draws, start, end);
      start = end;
    };
    for (const slot of frame.appliedOrder) {
      const startOfSlot = at;
      if (draws[at]?.slot === slot) at++;
      const object = this.slotObjects.get(slot);
      if (!object) continue;
      segment(object.before ? startOfSlot : at);
      const container = object.container;
      this.setChildIndex(container, childIndex++);
      const bone = frame.data.slots[slot]!.bone * 6, world = this.skeleton.world;
      container.setFromMatrix(this.matrix.set(world[bone]!, -world[bone + 1]!, -world[bone + 2]!,
        world[bone + 3]!, world[bone + 4]!, -world[bone + 5]!));
      container.visible = !!frame.active[slot] && (!object.followAttachment || frame.slots[slot]!.attachment >= 0);
      container.alpha = this.skeleton.applied[this.skeleton.data.slotOffset + slot * 8 + 4]! * this.skeleton.tint[3]!;
      object.mask.update(frame,slot,container,object.before);
    }
    segment(at);
    for (; viewIndex < this.views.length; viewIndex++) this.views[viewIndex]!.apply(draws, 0, 0);
  }

  /** Object transforms remain relative to its slot bone. Returns the previous object. */
  setSlotObject(slot: number, object: Container | null, followAttachment = true, before = false): Container | null {
    const old = this.slotObjects.get(slot);
    const previous = old?.container.removeChildren()[0] ?? null;
    if (old) { old.mask.destroy(old.container); old.container.destroy(); this.slotObjects.delete(slot); }
    if (object) {
      const container = new Container();
      container.addChild(object);
      this.addChild(container);
      this.slotObjects.set(slot, {container, followAttachment, before, mask:new SlotMask()});
    }
    if (!this.slotObjects.size) {
      for (const view of this.views.splice(1)) view.destroy();
    }
    this.refresh();
    return previous;
  }

  /** Opt into a host ticker. Passing null stops automatic updates. */
  useTicker(ticker: Ticker | null): void {
    this.ticker?.remove(this.tick, this);
    this.ticker = ticker;
    ticker?.add(this.tick, this);
  }

  private tick(ticker: Ticker): void { this.update(ticker.deltaMS / 1000); }

  override destroy(options?: Parameters<Container["destroy"]>[0]): void {
    this.useTicker(null);
    for (const view of this.views) view.destroy();
    for (const {container,mask} of this.slotObjects.values()) {
      mask.destroy(container);
      if (!options || typeof options !== "boolean" && !options.children) container.removeChildren();
      container.destroy(options);
    }
    this.slotObjects.clear();
    super.destroy(options);
  }
}
