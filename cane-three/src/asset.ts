import { BlendMode, load, type RuntimeAsset } from "@cane-runtime/core-v2";
import {
  CustomBlending, DefaultLoadingManager, DoubleSide, DstColorFactor, FileLoader, ImageLoader,
  MeshBasicMaterial, OneFactor, OneMinusSrcAlphaFactor, OneMinusSrcColorFactor,
  type LoadingManager, type MeshLambertMaterial, type MeshPhongMaterial, type MeshStandardMaterial,
  type MeshToonMaterial, type Texture,
} from "three";
import { atlasTexture, type AtlasPage, type BlendSpace } from "./texture.js";

type Surface = MeshBasicMaterial | MeshLambertMaterial | MeshPhongMaterial | MeshStandardMaterial | MeshToonMaterial;
export interface AssetOptions {
  blendSpace?: BlendSpace;
  /** Return a new Three material. Its lighting model and material settings are retained. */
  createMaterial?: (texture: number, blend: BlendMode) => Surface;
}

const varyings = "varying vec4 vCaneLight; varying vec4 vCaneDark;\n";

export class CaneAsset {
  readonly textures: Texture[] = [];
  readonly blendSpace: BlendSpace;
  private readonly materials: Surface[] = [];

  constructor(readonly runtime: RuntimeAsset, pages: readonly AtlasPage[], private readonly options: AssetOptions = {}) {
    this.blendSpace = options.blendSpace ?? "srgb";
    if (pages.length !== runtime.textures.length) throw new Error("Cane atlas page count does not match the export");
    try { pages.forEach((page, i) => this.setTexture(i, page)); }
    catch (error) { this.dispose(); throw error; }
  }

  setTexture(index: number, page: AtlasPage): void {
    const next = atlasTexture(page, this.runtime.textures[index]!, this.blendSpace);
    this.textures[index]?.dispose();
    this.textures[index] = next;
    for (let key = index * 4; key < index * 4 + 4; key++) {
      const material = this.materials[key];
      if (material) material.map = next;
    }
  }

  material(page: number, blend: BlendMode): Surface {
    const key = page * 4 + blend;
    if (this.materials[key]) return this.materials[key]!;
    const m = this.options.createMaterial?.(page, blend) ?? new MeshBasicMaterial({toneMapped: false});
    m.map = this.textures[page]!;
    m.transparent = m.premultipliedAlpha = m.forceSinglePass = true;
    m.alphaTest = Math.max(m.alphaTest, 0.000001);
    m.depthWrite = false; m.side = DoubleSide; m.blending = CustomBlending;
    m.blendSrc = blend === BlendMode.Multiply ? DstColorFactor : OneFactor;
    m.blendDst = blend === BlendMode.Additive ? OneFactor : blend === BlendMode.Screen ? OneMinusSrcColorFactor : OneMinusSrcAlphaFactor;
    m.blendSrcAlpha = OneFactor;
    m.blendDstAlpha = blend === BlendMode.Additive ? OneFactor : OneMinusSrcAlphaFactor;
    const compile = m.onBeforeCompile, cacheKey = m.customProgramCacheKey();
    const gamma = this.blendSpace === "srgb";
    m.customProgramCacheKey = () => cacheKey + "/cane/" + this.blendSpace;
    m.onBeforeCompile = function(shader, renderer) {
      compile.call(this, shader, renderer);
      shader.vertexShader = varyings + "attribute vec4 caneLight; attribute vec4 caneDark;\n" +
        shader.vertexShader.replace("#include <color_vertex>", "#include <color_vertex>\nvCaneLight = caneLight; vCaneDark = caneDark;");
      shader.fragmentShader = varyings + shader.fragmentShader.replace("#include <map_fragment>", `
        vec4 texel = texture2D(map, vMapUv);
        vec3 rgb = texel.a > 0.0 ? texel.rgb / texel.a : vec3(0.0);
        rgb = rgb * vCaneLight.rgb + (1.0 - rgb) * vCaneDark.rgb * vCaneDark.a;
        diffuseColor *= vec4(${gamma ? "sRGBTransferEOTF(vec4(rgb, 1.0)).rgb" : "rgb"}, texel.a * vCaneLight.a);
      `);
    };
    this.materials[key] = m;
    return m;
  }

  dispose(): void {
    for (const m of this.materials) m?.dispose();
    for (const t of this.textures) t.dispose();
    this.materials.length = this.textures.length = 0;
  }
}

/** Both native export formats share the same loader, texture records and Core. */
export async function loadAsset(url: string, options?: AssetOptions, manager: LoadingManager = DefaultLoadingManager): Promise<CaneAsset> {
  const bytes = new Uint8Array(await new FileLoader(manager).setResponseType("arraybuffer").loadAsync(url) as ArrayBuffer);
  const runtime = load(bytes[0] === 67 ? bytes : new TextDecoder().decode(bytes));
  const images = new ImageLoader(manager);
  const base = new URL(url, document.baseURI);
  const pages = await Promise.all(runtime.textures.map(info => images.loadAsync(new URL(info.path, base).href)));
  return new CaneAsset(runtime, pages, options);
}
