import { load } from "@cane-runtime/core";
import type { BlendMode, RuntimeAsset, RuntimeDocument, TextureData } from "@cane-runtime/core";
import { createMaterial } from "./shader.js";
import { hardwareSrgb, normalizeTexture, prepareMipmaps, setSampler } from "./texture.js";

export type CaneSource = RuntimeAsset | RuntimeDocument | string | ArrayBuffer | Uint8Array;

/** Shared compiled data and atlas pages. Instances retain the asset through Laya's resource API. */
export class CaneAsset extends Laya.Resource {
  static readonly TYPE = "Cane";
  readonly runtime: RuntimeAsset;
  readonly textures: Laya.Texture2D[];
  private readonly materials = new Map<number, Laya.Material>();
  private readonly views = new Map<number, Laya.BaseTexture>();
  private readonly owned = new Set<Laya.Texture2D>();

  constructor(source: CaneSource, textures: readonly Laya.Texture2D[]) {
    super();
    this.runtime = typeof source === "object" && "data" in source ? source : load(source);
    this.textures = [...textures];
    for (const texture of this.textures) texture._addReference();
  }

  static async fromUrl(url: string): Promise<CaneAsset> {
    const asset = await Laya.loader.load(url, CaneAsset.TYPE);
    if (!asset) throw new Error(`Failed to load Cane asset: ${url}`);
    return asset;
  }

  texture(index: number, linear = false): Laya.BaseTexture {
    const key = index * 2 + Number(linear);
    let view = this.views.get(key);
    if (!view) {
      const source = this.textures[index]!, info = this.runtime.textures[index]!;
      view = this.owned.has(source) && info.alphaMode === "premultiplied" &&
        (info.colorSpace === "linear") === linear && !hardwareSrgb(source) ? source : normalizeTexture(source, info, linear);
      this.views.set(key, view);
    }
    return view;
  }

  material(texture: number, blend: BlendMode, linear = false): Laya.Material {
    const key = texture * 8 + Number(linear) * 4 + blend;
    let material = this.materials.get(key);
    if (!material) {
      material = createMaterial(this.texture(texture, linear), blend, linear);
      this.materials.set(key, material);
    }
    return material;
  }

  setTexture(index: number, texture: Laya.Texture2D): void {
    const previous = this.textures[index]!;
    for (let i = 0; i < 2; i++) {
      const key = index * 2 + i, view = this.views.get(key);
      if (view !== previous) view?.destroy();
      this.views.delete(key);
    }
    if (texture !== previous) {
      texture._addReference(); previous._removeReference();
      this.textures[index] = texture;
      if (!this.textures.includes(previous) && this.owned.delete(previous)) previous.destroy();
    }
    for (let i = 0; i < 8; i++) this.materials.get(index * 8 + i)?.setTexture("u_caneTexture", this.texture(index, i >= 4));
    this.event(Laya.Event.CHANGE);
  }

  /** Loader ownership; caller-supplied texture pages remain caller-owned. */
  ownTextures(): void { for (const texture of this.textures) this.owned.add(texture); }

  protected override _disposeResource(): void {
    for (const material of this.materials.values()) material.destroy();
    for (const view of this.views.values()) if (!this.textures.includes(view as Laya.Texture2D)) view.destroy();
    for (const texture of this.textures) texture._removeReference();
    for (const texture of this.owned) texture.destroy();
    this.materials.clear(); this.views.clear(); this.owned.clear(); this.textures.length = 0;
  }
}

function texturePage(image: HTMLImageElement | ImageBitmap, info: TextureData): Laya.Texture2D {
  const texture = new Laya.Texture2D(image.width, image.height, Laya.TextureFormat.R8G8B8A8,
    info.mipmapFilter !== null, false, false);
  prepareMipmaps(texture, info.mipmapFilter !== null);
  texture.setImageData(image, false, false);
  setSampler(texture, info);
  return texture;
}

class CaneLoader implements Laya.IResourceLoader {
  async load(task: Laya.ILoadTask): Promise<CaneAsset> {
    const input = await task.loader.fetch(task.url, task.ext === "json" ? "text" : "arraybuffer", task.progress.createCallback());
    const runtime = load(input);
    const base = Laya.URL.getPath(task.url);
    const pending = runtime.textures.map(async info => {
      const image = await task.loader.fetch(Laya.URL.formatURL(info.path, base), "image", task.progress.createCallback());
      return texturePage(image, info);
    });
    const pages = await Promise.allSettled(pending);
    const failure = pages.find(page => page.status === "rejected");
    if (failure) {
      for (const page of pages) if (page.status === "fulfilled") page.value.destroy();
      throw failure.reason;
    }
    const asset = new CaneAsset(runtime, pages.map(page => (page as PromiseFulfilledResult<Laya.Texture2D>).value));
    asset.ownTextures();
    return asset;
  }
}

Laya.Loader.registerLoader(["cane2"], CaneLoader, CaneAsset.TYPE);
