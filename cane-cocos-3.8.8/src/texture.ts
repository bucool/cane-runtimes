import { director, EffectAsset, gfx, Texture2D } from "cc";
import type { TextureData } from "@cane-runtime/core";
import { hardwareSrgb, normalizeTexture } from "./color.js";

/** Borrows the image while keeping this export's sampler separate from the host texture. */
export class TextureView extends Texture2D {
  readonly sourceImage: gfx.Texture | null;
  private readonly view: gfx.Texture | null;

  constructor(readonly source: Texture2D, metadata: TextureData, effect: EffectAsset, linear = false) {
    super();
    this.sourceImage = source.getGFXTexture();
    const image = this.sourceImage;
    // A GFX view shares storage while preventing Cocos from merging unlike samplers.
    this.view = image ? (metadata.colorSpace === "linear") !== linear || hardwareSrgb(image)
      ? normalizeTexture(image, metadata, effect, linear)
      : director.root!.device.createTexture(new gfx.TextureViewInfo().copy(image.viewInfo)) : null;
    const filter = Texture2D.Filter, wrap = Texture2D.WrapMode;
    const wraps = { clamp: wrap.CLAMP_TO_EDGE, repeat: wrap.REPEAT, mirror: wrap.MIRRORED_REPEAT };
    this.setFilters(metadata.minFilter === "nearest" ? filter.NEAREST : filter.LINEAR,
      metadata.magFilter === "nearest" ? filter.NEAREST : filter.LINEAR);
    this.setMipFilter(metadata.mipmapFilter === null ? filter.NONE :
      metadata.mipmapFilter === "nearest" ? filter.NEAREST : filter.LINEAR);
    this.setWrapMode(wraps[metadata.wrapU], wraps[metadata.wrapV]);
  }

  override get width(): number { return this.source.width; }
  override get height(): number { return this.source.height; }

  override getGFXTexture(): ReturnType<Texture2D["getGFXTexture"]> {
    return this.view;
  }

  override destroy(): boolean {
    if (!super.destroy()) return false;
    this.view?.destroy();
    return true;
  }
}
