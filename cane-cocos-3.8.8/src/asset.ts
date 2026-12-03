import { _decorator, Asset, BufferAsset, EffectAsset, gfx, isValid, JsonAsset, Material, Texture2D } from "cc";
import { BlendMode, load } from "@cane-runtime/core";
import type { RuntimeAsset, RuntimeDocument } from "@cane-runtime/core";
import { TextureView } from "./texture.js";

const { ccclass, property } = _decorator;
let assetId = 0;
const sources = new WeakMap<JsonAsset | BufferAsset, { input: unknown; runtime: RuntimeAsset; assets: CaneAsset[] }>();

/** Serializable prefab data uses ordinary engine asset dependencies. */
@ccclass("CaneSource")
export class CaneSource {
  @property(JsonAsset) json: JsonAsset | null = null;
  @property(BufferAsset) binary: BufferAsset | null = null;
  @property([Texture2D]) textures: Texture2D[] = [];
  @property(EffectAsset) effect: EffectAsset | null = null;

  instance(): CaneAsset {
    const source = this.binary ?? this.json;
    if (!source) throw new Error("Cane source has no animation");
    const input = source instanceof BufferAsset ? source.buffer() : source.json as RuntimeDocument;
    let cached = sources.get(source);
    if (!cached || cached.input !== input) {
      cached = { input, runtime: load(input), assets: [] };
      sources.set(source, cached);
    }
    cached.assets = cached.assets.filter(asset => isValid(asset, true));
    let asset = cached.assets.find(asset => asset.effect === this.effect &&
      asset.textures.length === this.textures.length && asset.textures.every((texture, i) => texture === this.textures[i]));
    if (!asset) {
      asset = CaneAsset.create(cached.runtime, this.textures, this.effect!);
      cached.assets.push(asset);
    }
    return asset;
  }
}

/** Live GPU resources are shared and released with their last renderer. */
@ccclass("CaneAsset")
export class CaneAsset extends Asset {
  private pages: Texture2D[] = [];
  private currentEffect: EffectAsset | null = null;
  private textureEffect: EffectAsset | null = null;
  private compiled: RuntimeAsset | null = null;
  private readonly materials = new Map<number, Material>();
  private readonly views: (TextureView | undefined)[][] = [[], []];

  get textures(): readonly Texture2D[] { return this.pages; }

  get effect(): EffectAsset | null { return this.currentEffect; }
  set effect(value: EffectAsset | null) {
    if (value === this.currentEffect) return;
    value?.addRef();
    for (const material of this.materials.values()) material.destroy();
    this.materials.clear();
    this.currentEffect?.decRef(); this.currentEffect = value;
  }

  setTexture(index: number, texture: Texture2D): void {
    const previous = this.pages[index];
    if (!previous) throw new Error(`Unknown Cane texture: ${index}`);
    for (const views of this.views) { views[index]?.destroy(); views[index] = undefined; }
    if (previous !== texture) {
      texture.addRef(); this.pages[index] = texture; previous.decRef();
    }
  }

  texture(index: number, linear = false): TextureView {
    const source = this.textures[index]!;
    const views = this.views[linear ? 1 : 0]!;
    let view = views[index];
    if (view?.source !== source || view.sourceImage !== source.getGFXTexture()) {
      view?.destroy();
      views[index] = view = new TextureView(source, this.runtime.textures[index]!, this.textureEffect!, linear);
    }
    return view;
  }

  get runtime(): RuntimeAsset {
    return this.compiled!;
  }

  static create(input: RuntimeAsset | RuntimeDocument | string | ArrayBuffer | Uint8Array,
    textures: readonly Texture2D[], effect: EffectAsset): CaneAsset {
    const runtime = typeof input === "object" && "data" in input ? input as RuntimeAsset : load(input);
    if (textures.length !== runtime.textures.length) throw new Error("Cane texture count does not match the export");
    const asset = new CaneAsset();
    asset._uuid = `cane-runtime:${++assetId}`;
    asset.compiled = runtime; asset.pages = [...textures]; asset.effect = effect;
    asset.textureEffect = effect; effect.addRef();
    for (const texture of asset.pages) texture.addRef();
    return asset;
  }

  /** Materials are shared by every instance of this asset, including across batch buffers. */
  material(texture: number, blend: BlendMode, linear = false): Material {
    const metadata = this.runtime.textures[texture]!;
    const pma = metadata.alphaMode === "premultiplied";
    const key = blend + (pma ? 4 : 0) + (linear ? 8 : 0);
    let material = this.materials.get(key);
    if (material) return material;
    material = createMaterial(this.effect!, pma, blend, linear);
    this.materials.set(key, material);
    return material;
  }

  override destroy(): boolean {
    if (!super.destroy()) return false;
    this.effect = null;
    this.textureEffect?.decRef(); this.textureEffect = null;
    for (const views of this.views) for (const view of views) view?.destroy();
    this.views.length = 0;
    for (const texture of this.pages) texture.decRef();
    this.pages.length = 0; this.compiled = null;
    return true;
  }
}

/** Override only the atlas alpha convention and the draw's blend mode. */
export function createMaterial(source: EffectAsset | Material, pma: boolean, blend: BlendMode, linear = false): Material {
  const factor = gfx.BlendFactor;
  const info = {
    defines: { CANE_PMA: pma, CANE_LINEAR_BLEND: linear },
    states: {
      blendState: { targets: [{
        blend: true,
        blendSrc: blend === BlendMode.Multiply ? factor.DST_COLOR : factor.ONE,
        blendDst: blend === BlendMode.Additive ? factor.ONE :
          blend === BlendMode.Screen ? factor.ONE_MINUS_SRC_COLOR : factor.ONE_MINUS_SRC_ALPHA,
        blendSrcAlpha: factor.ONE, blendDstAlpha: factor.ONE_MINUS_SRC_ALPHA,
      }] },
    },
  };
  const material = new Material();
  if (source instanceof Material) material.copy(source, info);
  else material.initialize({ effectAsset: source, ...info });
  return material;
}
