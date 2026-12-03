import { AnimationState, Skeleton } from "@cane-runtime/core";
import type { BlendMode, RuntimeEvent, TrackEntry } from "@cane-runtime/core";
import { CaneAsset } from "./asset.js";
import { Batch } from "./batch.js";
import { CaneRender } from "./render.js";
import { CaneMount, Mounts } from "./mounts.js";
import type { SlotOptions } from "./mounts.js";
import { createMaterial } from "./shader.js";

/** The engine owns node transforms, masks and inherited opacity. Core evaluates once per advance. */
export class CaneSkeleton extends CaneRender {
  private readonly batches: Batch[] = [];
  private readonly mounts = new Mounts();
  private readonly segments: CaneRender[] = [];
  private readonly customMaterials = new Map<number, Laya.Material>();
  private template: Laya.Material | null = null;
  private currentAsset: CaneAsset | null = null;
  private loadVersion = 0;
  private skinningLimit = 0;
  skeleton: Skeleton | null = null;
  state: AnimationState | null = null;
  autoUpdate = true;
  timeScale = 1;
  /** Unsupported layouts and custom materials use CPU geometry automatically. */
  gpuSkinning = true;
  /** Match the host render target's composition space; ordinary Laya 2D stages use gamma. */
  linearColor = false;
  beforeWorld: ((skeleton: Skeleton, delta: number) => void) | null = null;
  onEvent: ((event: RuntimeEvent) => void) | null = null;

  get asset(): CaneAsset | null { return this.currentAsset; }
  set asset(value: CaneAsset | null) {
    this.loadVersion++;
    if (value === this.currentAsset) return;
    this.mounts.clear(); this.clearMaterials();
    this.currentAsset?.off(Laya.Event.CHANGE, this, this.upload);
    value?._addReference(); this.currentAsset?._removeReference();
    this.currentAsset = value;
    value?.on(Laya.Event.CHANGE, this, this.upload);
    this.skeleton = value ? new Skeleton(value.runtime.data) : null;
    this.state = value ? new AnimationState() : null;
    const gl = (Laya.LayaGL.renderEngine as Laya.IRenderEngine & {gl?:WebGLRenderingContext}).gl;
    this.skinningLimit = gl && value && value.runtime.data.parents.length * 2 + 32 <= gl.getParameter(gl.MAX_VERTEX_UNIFORM_VECTORS) ?
      Math.max(0,Math.min(8,gl.getParameter(gl.MAX_VERTEX_ATTRIBS) - 4)) : 0;
    if (this.owner) this.advance(0);
  }

  override get sharedMaterial(): Laya.Material { return this.template!; }
  override set sharedMaterial(value: Laya.Material) {
    if (value === this.template) return;
    value?._addReference(); this.template?._removeReference(); this.template = value;
    this.updateMaterial();
  }

  /** Rebuild variants after changing a custom material's shader or uniforms. */
  updateMaterial(): void { this.clearMaterials(); this.upload(); }
  getDrawMaterial(texture: number, blend: BlendMode = 0, influences?: number): Laya.Material {
    if (influences === undefined) {
      influences = 0;
      const draws = this.skeleton?.frame?.draws;
      if (draws) for (const batch of this.batches) {
        const draw = draws[batch.first];
        if (draw?.texture === texture && draw.blend === blend) { influences = batch.influences; break; }
      }
    }
    const asset = this.currentAsset!;
    if (!this.template && !influences) return asset.material(texture, blend, this.linearColor);
    const key = texture * 128 + Number(this.linearColor) * 64 + influences * 4 + blend;
    let material = this.customMaterials.get(key);
    if (!material) {
      material = createMaterial(asset.texture(texture, this.linearColor), blend, this.linearColor, this.template ?? undefined,
        asset.runtime.data.parents.length,influences);
      this.customMaterials.set(key, material);
    }
    material.setTexture("u_caneTexture", asset.texture(texture, this.linearColor));
    return material;
  }
  private clearMaterials(): void {
    for (const material of this.customMaterials.values()) material.destroy();
    this.customMaterials.clear();
  }

  attach(slot: number | string, object: Laya.Sprite, options: SlotOptions = {}): CaneMount {
    const slots = this.skeleton!.frame!.data.slots;
    const index = typeof slot === "number" ? slot : slots.findIndex(value => value.name === slot);
    if (!slots[index]) throw new Error(`Unknown Cane slot: ${slot}`);
    this.mounts.remove(object);
    const mount = new CaneMount(object, slots[index]!.bone, index, options, this.owner);
    this.mounts.items.push(mount); this.upload(); return mount;
  }

  attachBone(bone: number | string, object: Laya.Sprite): CaneMount {
    const index = typeof bone === "number" ? bone : this.skeleton!.data.boneNames.get(bone) ?? -1;
    if (index < 0 || index >= this.skeleton!.data.parents.length) throw new Error(`Unknown Cane bone: ${bone}`);
    this.mounts.remove(object);
    const mount = new CaneMount(object, index, -1, { clip: false }, this.owner);
    this.mounts.items.push(mount); this.upload(); return mount;
  }

  detach(object: Laya.Sprite): void { this.mounts.remove(object); this.upload(); }

  async load(url: string): Promise<void> {
    const version = ++this.loadVersion;
    const asset = await CaneAsset.fromUrl(url);
    if (!this.destroyed && version === this.loadVersion) this.asset = asset;
  }

  setAnimation(name: string, loop = true, track = 0, mix = 0): TrackEntry {
    const clip = this.currentAsset!.runtime.animations.find(animation => animation.name === name);
    if (!clip) throw new Error(`Unknown Cane animation: ${name}`);
    return this.state!.set(track, clip, loop, mix);
  }

  advance(delta: number): void {
    const skeleton = this.skeleton, state = this.state;
    if (!skeleton || !state) { this.clearDraws(); return; }
    state.update(delta); state.apply(skeleton);
    this.beforeWorld?.(skeleton, delta);
    skeleton.updateWorld(delta); skeleton.updateGeometry(this.gpuSkinning && !this.template ? this.skinningLimit : 0);
    this.upload();
    if (this.onEvent && state.events.length) {
      const events = state.events.splice(0);
      for (const event of events) this.onEvent?.(event);
    } else state.events.length = 0;
  }

  /** Upload an already evaluated pose after direct Core editing. */
  upload(): void {
    if (!this.owner || !this.currentAsset) return;
    if (this.skeleton) this.mounts.plan(this.skeleton);
    const draws = this.skeleton?.frame?.draws;
    let count = 0;
    if (draws) for (let first = 0; first < draws.length;) {
      const draw = draws[first]!;
      const skinned = this.gpuSkinning && !this.template && !!draw.skinning;
      let end = first + 1;
      while (end < draws.length && !this.mounts.breaks.has(end) &&
        draws[end]!.texture === draw.texture && draws[end]!.blend === draw.blend &&
        (this.gpuSkinning && !this.template && !!draws[end]!.skinning) === skinned) end++;
      const batch = this.batches[count] ?? (this.batches[count] = new Batch());
      batch.update(draws, first, end, skinned);
      const material = this.getDrawMaterial(draw.texture, draw.blend,batch.influences);
      if (skinned) material.setBuffer("u_caneBones",draw.skinning!.frame.palette);
      batch.setMaterial(material);
      count++;
      first = end;
    }
    if (!this.mounts.ordered.length) {
      this.submit(this.batches, 0, count);
      for (const segment of this.segments) segment.owner.visible = false;
      return;
    }
    this.submit(this.batches, 0, 0);
    let first = 0, order = 0, segmentIndex = 0;
    for (let i = 0; i <= this.mounts.ordered.length; i++) {
      const position = this.mounts.positions[i] ?? Infinity;
      let end = first;
      while (end < count && this.batches[end]!.end <= position) end++;
      if (end > first) {
        let segment = this.segments[segmentIndex];
        if (!segment) segment = this.segments[segmentIndex] = this.owner.addChild(new Laya.Sprite()).addComponent(CaneRender);
        segmentIndex++;
        segment.owner.visible = true; segment.lightReceive = this.lightReceive; segment.layer = this.layer;
        segment.owner.layer = this.owner.layer; segment.renderLayer = this.renderLayer;
        segment.submit(this.batches, first, end); this.orderChild(segment.owner, order++);
      }
      const mount = this.mounts.ordered[i];
      if (mount) this.orderChild(mount.root, order++);
      first = end;
    }
    for (let i = segmentIndex; i < this.segments.length; i++) this.segments[i]!.owner.visible = false;
  }

  private orderChild(child: Laya.Sprite, index: number): void {
    if (this.owner.getChildIndex(child) !== index) this.owner.setChildIndex(child, index);
  }

  protected override _initDefaultRenderData(): void {
    super._initDefaultRenderData();
    this.advance(0);
  }
  onUpdate(): void { if (this.autoUpdate) this.advance(this.owner.timer.delta * 0.001 * this.timeScale); }

  private clearDraws(): void {
    if (this.owner) this.submit(this.batches, 0, 0);
    for (const segment of this.segments) segment.owner.visible = false;
  }

  protected override _onDestroy(): void {
    this.loadVersion++;
    this.clearDraws();
    this.mounts.clear();
    for (const segment of this.segments) segment.owner.destroy(true);
    this.segments.length = 0;
    for (const batch of this.batches) batch.destroy();
    this.batches.length = 0;
    this.currentAsset?.off(Laya.Event.CHANGE, this, this.upload);
    this.currentAsset?._removeReference(); this.currentAsset = null;
    this.skeleton = null; this.state = null;
    this.clearMaterials(); this.template?._removeReference(); this.template = null;
    super._onDestroy();
  }
}

Laya.ClassUtils.regClass("CaneSkeleton", CaneSkeleton);
