import { _decorator, Material, Node, RenderData, sys, UIRenderer } from "cc";
import { EDITOR } from "cc/env";
import type { director } from "cc";
import { AnimationState, BlendMode, Skeleton } from "@cane-runtime/core";
import type { RuntimeEvent, TrackEntry } from "@cane-runtime/core";
import { CaneAsset, CaneSource, createMaterial } from "./asset.js";
import { Batches, fillBatch } from "./batches.js";
import { SlotMount, SlotMounts } from "./mounts.js";
import type { SlotOptions } from "./mounts.js";

const { ccclass, property, executeInEditMode } = _decorator;
type RenderEntity = UIRenderer["renderEntity"];
type Batcher = NonNullable<typeof director.root>["batcher2D"];
let Entity: (new (kind: number) => RenderEntity) | undefined;

/** Core evaluates once in lateUpdate. Rendering only transforms and uploads its final draws. */
@ccclass("CaneSkeleton")
@executeInEditMode
export class CaneSkeleton extends UIRenderer {
  private currentAsset: CaneAsset | null = null;
  @property({ type: CaneSource }) private source: CaneSource | null = null;
  private sourceAsset: CaneAsset | null = null;
  private materialSource: Material | null = null;
  private readonly customMaterials = new Map<number, Material>();
  private readonly batches = new Batches();
  private readonly mounts = new SlotMounts();
  private readonly childData = new Map<Node, RenderData>();
  private wasStatic = false;
  skeleton: Skeleton | null = null;
  state: AnimationState | null = null;
  @property autoUpdate = true;
  @property timeScale = 1;
  @property linearColor = false;
  @property private _animation = "";
  beforeWorld: ((skeleton: Skeleton, delta: number) => void) | null = null;
  onEvent: ((event: RuntimeEvent) => void) | null = null;

  @property
  get animation(): string { return this._animation; }
  set animation(name: string) {
    if (name === this._animation) return;
    if (this.state && this.skeleton) {
      if (name) this.setAnimation(name);
      else {
        for (let i = 0; i < this.state.trackCount; i++) this.state.clear(i);
        this.skeleton.setupPose();
      }
    }
    this._animation = name;
    if (this.state) this.advance(0);
  }

  @property(CaneAsset)
  get asset(): CaneAsset | null { return this.currentAsset; }
  set asset(value: CaneAsset | null) {
    if (value === this.currentAsset) return;
    const skeleton = value ? new Skeleton(value.runtime.data) : null;
    value?.addRef();
    this.mounts.clear();
    this.destroyRenderData();
    this.currentAsset?.decRef(); this.currentAsset = value;
    this.skeleton = skeleton; this.state = value ? new AnimationState() : null;
    if (value && this.animation) {
      if (value.runtime.animations.some(clip => clip.name === this.animation)) {
        this.setAnimation(this.animation); this.advance(0);
      } else this._animation = "";
    }
    this.markForUpdateRenderData();
  }

  override onLoad(): void {
    super.onLoad();
    // Prefab source references are resolved before onLoad, not during deserialization.
    this.refreshSource();
  }

  private refreshSource(): void {
    if (this.currentAsset && this.currentAsset !== this.sourceAsset) return;
    this.sourceAsset = this.source?.instance() ?? null;
    this.asset = this.sourceAsset;
  }

  attach(slot: number | string, object: Node, options: SlotOptions = {}): SlotMount {
    const slots = this.skeleton?.frame?.data.slots;
    const index = typeof slot === "number" ? slot : slots?.findIndex(value => value.name === slot) ?? -1;
    if (!slots?.[index]) throw new Error(`Unknown Cane slot: ${slot}`);
    this.detach(object);
    const item = new SlotMount(index, object, this.node, options);
    this.mounts.items.push(item);
    item.update(this.skeleton!);
    this.markForUpdateRenderData();
    return item;
  }

  detach(object: Node): void {
    this.mounts.remove(object);
    this.markForUpdateRenderData();
  }

  override onEnable(): void {
    super.onEnable();
    this.wasStatic = this.node._static;
    this.node._static = true;
    this.renderEntity.setNode(this.node);
    this.node.on(Node.EventType.CHILD_ADDED, this.childrenChanged, this);
    this.node.on(Node.EventType.CHILD_REMOVED, this.childrenChanged, this);
  }

  override onDisable(): void {
    this.node.off(Node.EventType.CHILD_ADDED, this.childrenChanged, this);
    this.node.off(Node.EventType.CHILD_REMOVED, this.childrenChanged, this);
    this.node._static = this.wasStatic;
    super.onDisable();
    // A disabled crossed entity would also suppress ordinary child renderers in JSB.
    this.renderEntity.setNode(null);
  }

  private childrenChanged(): void {
    for (const [node, data] of this.childData) if (node.parent !== this.node) {
      RenderData.remove(data); this.childData.delete(node);
    }
    this.markForUpdateRenderData();
  }

  setAnimation(name: string, loop = true, track = 0, mix = 0): TrackEntry {
    const animation = this.currentAsset!.runtime.animations.find(value => value.name === name);
    if (!animation) throw new Error(`Unknown Cane animation: ${name}`);
    return this.state!.set(track, animation, loop, mix);
  }

  lateUpdate(delta: number): void {
    if (EDITOR) this.refreshSource();
    if (this.autoUpdate) this.advance(delta * this.timeScale);
    else if (this.skeleton?.frame) this.mounts.update(this.skeleton);
    if (sys.isNative) this.markForUpdateRenderData();
  }

  advance(delta: number): void {
    const skeleton = this.skeleton, state = this.state;
    if (!skeleton || !state) return;
    state.update(delta); state.apply(skeleton);
    this.beforeWorld?.(skeleton, delta);
    skeleton.updateWorld(delta); skeleton.updateGeometry();
    if (skeleton.frame) this.mounts.update(skeleton);
    if (this.onEvent && state.events.length) {
      const events = state.events.splice(0);
      for (const event of events) this.onEvent?.(event);
    } else state.events.length = 0;
    this.markForUpdateRenderData();
  }

  updateMaterial(): void {
    const source = this.customMaterial;
    if (source !== this.materialSource) {
      source?.addRef(); this.materialSource?.decRef(); this.materialSource = source;
    }
    for (const material of this.customMaterials.values()) material.destroy();
    this.customMaterials.clear();
    this.markForUpdateRenderData();
  }

  /** The actual variant can be used for per-renderer custom uniform updates. */
  getDrawMaterial(texture: number, blend = BlendMode.Normal): Material {
    const asset = this.currentAsset!;
    if (!this.customMaterial) return asset.material(texture, blend, this.linearColor);
    const pma = asset.runtime.textures[texture]!.alphaMode === "premultiplied";
    const key = blend + (pma ? 4 : 0) + (this.linearColor ? 8 : 0);
    let material = this.customMaterials.get(key);
    if (!material) {
      material = createMaterial(this.customMaterial, pma, blend, this.linearColor);
      this.customMaterials.set(key, material);
    }
    return material;
  }

  updateRenderer(): void {
    this._renderFlag = this._canRender();
    this.renderEntity.enabled = this._renderFlag;
    if (sys.isNative && this._renderFlag) this.prepare();
  }

  protected override _canRender(): boolean {
    return this.enabledInHierarchy && this.color.a > 0 &&
      (!!(this.customMaterial || this.currentAsset?.effect) && !!this.skeleton?.frame || this.node.children.length > 0);
  }

  protected override _render(renderer: Batcher): void {
    this.prepare(renderer);
  }

  private prepare(renderer?: Batcher): void {
    const asset = this.currentAsset, skeleton = this.skeleton;
    const draws = (this.customMaterial || asset?.effect) && skeleton?.frame ? skeleton.frame.draws : [];
    if (skeleton?.frame) this.mounts.plan(skeleton);
    this.batches.plan(draws, this.mounts.items.length ? this.mounts.breaks : undefined);
    if (sys.isNative) this.renderEntity.clearDynamicRenderDrawInfos();
    let infoIndex = 0, mountIndex = 0;
    const submitChild = (node: Node): void => {
      if (!sys.isNative) { renderer!.walk(node); return; }
      let data = this.childData.get(node);
      if (!data) {
        data = RenderData.add();
        data.initRenderDrawInfo(this, 3);
        data.renderDrawInfo.setSubNode(node);
        this.childData.set(node, data);
      }
      this.renderEntity.setDynamicRenderDrawInfo(data.renderDrawInfo, infoIndex++);
    };
    const color = this.color, matrix = this.node.worldMatrix;
    let opacity: number;
    if (sys.isNative) {
      opacity = 1;
      for (let node = this.node; node; node = node.parent!) {
        const component = node._uiProps.uiComp;
        opacity *= node._uiProps.localOpacity * (component instanceof UIRenderer ? component.color.a / 255 : 1);
      }
    } else opacity = this.node._uiProps.opacity;
    for (let i = 0; i < this.batches.count; i++) {
      const batch = this.batches.items[i]!;
      while (mountIndex < this.mounts.ordered.length && this.mounts.positions[mountIndex]! <= batch.first)
        submitChild(this.mounts.ordered[mountIndex++]!.root);
      batch.allocate(this, this.batches.limit);
      const data = batch.data, texture = asset!.texture(batch.texture, this.linearColor), material = this.getDrawMaterial(batch.texture, batch.blend);
      fillBatch(batch, draws, matrix, color.r / 255, color.g / 255, color.b / 255, opacity, this.linearColor);
      data.frame = texture; data.material = material;
      const chunk = data.chunk, offset = chunk.meshBuffer.indexOffset;
      data.accessor.appendIndices(chunk.bufferId, batch.indexView);
      chunk.meshBuffer.setDirty();
      if (sys.isNative) {
        const info = data.renderDrawInfo;
        data.fillDrawInfoAttributes(info);
        info.setIndexOffset(offset);
        info.setVertexPositionInWorld(true);
        this.renderEntity.setDynamicRenderDrawInfo(info, infoIndex++);
      } else {
        renderer!.commitMiddleware(this, chunk.meshBuffer, offset, batch.indices, texture, material, true);
      }
    }
    while (mountIndex < this.mounts.ordered.length) submitChild(this.mounts.ordered[mountIndex++]!.root);
    for (const child of this.node.children) if (!this.mounts.items.some(item => item.root === child)) submitChild(child);
  }

  override destroyRenderData(): void {
    this.renderEntity.clearDynamicRenderDrawInfos();
    this.batches.clear();
    for (const data of this.childData.values()) RenderData.remove(data);
    this.childData.clear();
  }

  override onDestroy(): void {
    this.mounts.clear();
    this.customMaterial = null;
    super.onDestroy();
    this.currentAsset?.decRef(); this.currentAsset = null;
    this.skeleton = null; this.state = null;
  }

  protected override createRenderEntity(): RenderEntity {
    if (!sys.isNative) return super.createRenderEntity();
    // Creator 3.8.8 exposes the entity through UIRenderer, but not as a module export.
    Entity ??= super.createRenderEntity().constructor as new (kind: number) => RenderEntity;
    return new Entity(2);
  }
}
