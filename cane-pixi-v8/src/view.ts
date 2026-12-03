import type { Draw, TextureData } from "@cane-runtime/core";
import { ViewContainer, type BLEND_MODES, type Texture } from "pixi.js";
import { installCaneRenderer } from "./batch-renderer.js";

export type BlendColorSpace = "gamma" | "linear";
const blends: BLEND_MODES[] = ["normal", "add", "multiply", "screen"];

/** Renderer-local state; final geometry and tint remain borrowed from the kernel. */
export interface BatchSource {
  draw: Draw;
  texture: Texture;
  blendMode: BLEND_MODES;
  materialFlags: number;
  vertexCount: number;
  indexCount: number;
  indices: Uint32Array;
  clipped: boolean;
}

installCaneRenderer();

export class CaneView extends ViewContainer {
  override readonly renderPipeId = "cane";
  readonly batched = true;
  readonly sources: BatchSource[] = [];
  private readonly slots: (BatchSource | undefined)[] = [];
  structureVersion = 0;
  private colorSpace: BlendColorSpace = "gamma";

  constructor(public textures: readonly Texture[], readonly twoColor = false,
    public textureData: readonly Pick<TextureData, "colorSpace">[] = []) {
    super({label: "CaneView", autoGarbageCollect: false});
  }

  get blendColorSpace(): BlendColorSpace { return this.colorSpace; }
  set blendColorSpace(value: BlendColorSpace) {
    if (value === this.colorSpace) return;
    this.colorSpace = value;
    this.structureVersion++;
    this.onViewUpdate();
  }

  /** Apply a contiguous range to allow ordinary Pixi objects between slots. */
  apply(draws: readonly Draw[], start = 0, end = draws.length): void {
    let changed = this.sources.length !== end - start;
    for (let i = start; i < end; i++) {
      const draw = draws[i]!, texture = this.textures[draw.texture]!;
      const flags = (this.twoColor || draw.dark[3] ? 1 : 0)
        | (this.textureData[draw.texture]?.colorSpace === "linear" ? 2 : 0)
        | (texture.source.alphaMode === "no-premultiply-alpha" ? 0 : 4);
      const blend = blends[draw.blend]!;
      let source = this.slots[draw.slot];
      if (!source) {
        source = {draw, texture, blendMode: blend, materialFlags: flags, vertexCount: 0,
          indexCount: 0, indices: new Uint32Array(0), clipped: false};
        this.slots[draw.slot] = source;
        changed = true;
      }
      changed ||= source.vertexCount !== draw.vertexCount || source.indexCount !== draw.indexCount
        || source.blendMode !== blend || (source.materialFlags & 1) !== (flags & 1)
        || this.sources[i - start] !== source;
      if (draw.clipped) {
        if (!source.clipped || source.indices.length < draw.indexCount) {
          source.indices = new Uint32Array(draw.indexCount);
          changed = true;
        }
        for (let n = 0; n < draw.indexCount; n++) {
          if (source.indices[n] !== draw.indices[n]) { source.indices[n] = draw.indices[n]!; changed = true; }
        }
      } else if (source.indices !== draw.indices) {
        source.indices = draw.indices;
        changed = true;
      }
      source.draw = draw; source.texture = texture; source.blendMode = blend;
      source.materialFlags = flags; source.vertexCount = draw.vertexCount;
      source.indexCount = draw.indexCount; source.clipped = draw.clipped;
      this.sources[i - start] = source;
    }
    this.sources.length = end - start;
    if (changed) this.structureVersion++;
    this.onViewUpdate();
  }

  protected override updateBounds(): void {
    const bounds = this._bounds;
    bounds.clear();
    for (const source of this.sources) {
      const {vertices, vertexCount} = source.draw;
      for (let i = 0; i < vertexCount * 2; i += 2) {
        const x = vertices[i]!, y = -vertices[i + 1]!;
        if (x < bounds.minX) bounds.minX = x;
        if (x > bounds.maxX) bounds.maxX = x;
        if (y < bounds.minY) bounds.minY = y;
        if (y > bounds.maxY) bounds.maxY = y;
      }
    }
  }
}
