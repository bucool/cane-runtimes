import {
  ClampToEdgeWrapping, DataTexture, DataUtils, FloatType, HalfFloatType, LinearFilter,
  LinearMipmapLinearFilter, LinearMipmapNearestFilter, MirroredRepeatWrapping, NearestFilter,
  NearestMipmapLinearFilter, NearestMipmapNearestFilter, NoColorSpace, RepeatWrapping, RGBAFormat,
  Texture, UnsignedByteType,
} from "three";
import type { TextureData } from "@cane-runtime/core-v2";

export type BlendSpace = "srgb" | "linear";
export type AtlasPage = HTMLImageElement | HTMLCanvasElement | ImageBitmap | DataTexture;

const wraps = { clamp: ClampToEdgeWrapping, repeat: RepeatWrapping, mirror: MirroredRepeatWrapping };
const filters = {
  nearest: [NearestFilter, NearestMipmapNearestFilter, NearestMipmapLinearFilter],
  linear: [LinearFilter, LinearMipmapNearestFilter, LinearMipmapLinearFilter],
} as const;

export function toLinear(x: number): number {
  return x <= 0.04045 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4;
}

let readback: WebGL2RenderingContext | null = null;
function rawPixels(image: Exclude<AtlasPage, DataTexture>): Uint8Array {
  // A 2D canvas would round-trip through premultiplied bytes and lose low-alpha RGB.
  if (!readback) {
    const canvas = document.createElement("canvas");
    canvas.width = canvas.height = 1;
    const context = canvas.getContext("webgl2");
    if (!context) throw new Error("WebGL2 is required to convert Cane image color spaces");
    readback = context;
    // All pages initialized together share one transient readback context.
    queueMicrotask(() => { context.getExtension("WEBGL_lose_context")?.loseContext(); readback = null; });
  }
  const gl = readback;
  const texture = gl.createTexture(), fb = gl.createFramebuffer();
  try {
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, image);
    gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);
    const w = "naturalWidth" in image ? image.naturalWidth : image.width;
    const h = "naturalHeight" in image ? image.naturalHeight : image.height;
    const pixels = new Uint8Array(w * h * 4);
    gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    return pixels;
  } finally {
    gl.deleteFramebuffer(fb); gl.deleteTexture(texture);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }
}

/** Prepare associated texels in the blending space before filtering or mip generation. */
export function atlasTexture(page: AtlasPage, info: TextureData, space: BlendSpace): Texture {
  const straight = info.alphaMode === "straight", convert = info.colorSpace !== space;
  let texture: Texture;
  if (!(page instanceof DataTexture) && !convert &&
      !(straight && typeof ImageBitmap !== "undefined" && page instanceof ImageBitmap)) {
    texture = new Texture(page);
    texture.premultiplyAlpha = straight;
  } else {
    const raw = page instanceof DataTexture ? page : null;
    if (raw && (raw.format !== RGBAFormat ||
      ![UnsignedByteType, FloatType, HalfFloatType].some(type => type === raw.type))) {
      throw new Error("Cane atlas pages require RGBA8, RGBA16F or RGBA32F texels");
    }
    const image = raw ? raw.image : page as Exclude<AtlasPage, DataTexture>;
    const w = "naturalWidth" in image ? image.naturalWidth : image.width;
    const h = "naturalHeight" in image ? image.naturalHeight : image.height;
    const pixels = raw ? raw.image.data as Uint8Array | Uint16Array | Float32Array :
      rawPixels(page as Exclude<AtlasPage, DataTexture>);
    if (!straight && !convert) {
      texture = new DataTexture(pixels, w, h, RGBAFormat, raw?.type ?? UnsignedByteType);
    } else {
      const output = new Uint16Array(pixels.length);
      const read = raw?.type === FloatType ? (x: number) => x : raw?.type === HalfFloatType ?
        DataUtils.fromHalfFloat : (x: number) => x / 255;
      for (let i = 0; i < output.length; i += 4) {
        const a = read(pixels[i + 3]!);
        output[i + 3] = DataUtils.toHalfFloat(a);
        for (let c = i; c < i + 3; c++) {
          let x = read(pixels[c]!);
          if (!straight) x = a > 0 ? x / a : 0;
          if (convert) x = space === "linear" ? toLinear(x) : x <= 0.0031308 ?
            12.92 * x : 1.055 * x ** (1 / 2.4) - 0.055;
          output[c] = DataUtils.toHalfFloat(x * a);
        }
      }
      texture = new DataTexture(output, w, h, RGBAFormat, HalfFloatType);
    }
  }
  texture.flipY = false;
  texture.colorSpace = NoColorSpace;
  texture.wrapS = wraps[info.wrapU]; texture.wrapT = wraps[info.wrapV];
  texture.magFilter = info.magFilter === "nearest" ? NearestFilter : LinearFilter;
  texture.minFilter = filters[info.minFilter][info.mipmapFilter === null ? 0 : info.mipmapFilter === "nearest" ? 1 : 2];
  texture.generateMipmaps = info.mipmapFilter !== null;
  texture.needsUpdate = true;
  return texture;
}
