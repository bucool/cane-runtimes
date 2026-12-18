import {
  Batcher,
  Buffer,
  BufferUsage,
  ExtensionType,
  Geometry,
  GlProgram,
  RendererType,
  Shader,
  State,
  UniformGroup,
  compileHighShaderGl,
  compileHighShaderGpuProgram,
  fragmentGlTemplate,
  vertexGlTemplate,
  globalUniformsBitGl,
  canvasUtils,
  extensions,
  getMaxTexturesPerBatch,
  getBatchSamplersUniformGroup,
  roundPixelsBit,
  roundPixelsBitGl,
  type Batch,
  type BatchableMeshElement,
  type BLEND_MODES,
  type CanvasRenderer,
  type HighShaderBit,
  type InstructionSet,
  type Matrix,
  type Renderer,
  type RenderPipe,
  type Texture,
  type Topology,
  type WebGPURenderer,
  type WebGLRenderer,
} from "pixi.js";
import type { BatchSource, CaneView } from "./view.js";
import { caneTextureBit, FLAG_LINEAR_BLEND, webGL1BatchBit } from "./color-shader.js";
import { CaneLinearPass } from "./linear-pass.js";

export const CANE_PIXI_BATCHER_NAME = "cane";
export const CANE_PIXI_LIGHT_BATCHER_NAME = "cane-light";
export const CANE_PIXI_FALLBACK_TEXTURES_PER_BATCH = 8;
export const CANE_PIXI_LIGHT_VERTEX_STRIDE_BYTES = 24;
export const CANE_PIXI_VERTEX_STRIDE_BYTES = 28;

/** Pixi's maintained Canvas backend is supported as a documented downgrade. */
export const CANE_PIXI_CANVAS_CAPABILITIES = Object.freeze({
  available: true,
  regionAndMeshGeometry: true,
  clipping: true,
  fullAffine: true,
  blendModes: true,
  exactLightRgbTint: false,
  twoColorTint: false,
  linearLightConversion: false,
} as const);

const FLAG_TWO_COLOR = 1;
const FLAG_TEXTURE_PREMULTIPLIED = 4;
const FLAG_OUTPUT_STRAIGHT = 8;

/** Both vertex layouts share one builder; `light` drops the dark-color word. */
function batchGeometryLayout(light: boolean) {
  const name = light ? "cane-light-batch" : "cane-batch";
  const stride = light ? CANE_PIXI_LIGHT_VERTEX_STRIDE_BYTES : CANE_PIXI_VERTEX_STRIDE_BYTES;
  const buffer = new Buffer({
    data: new Float32Array(1),
    label: `${name}-attributes`,
    usage: BufferUsage.VERTEX | BufferUsage.COPY_DST,
    shrinkToFit: false,
  });
  const at = (format: "float32x2" | "unorm8x4" | "uint16x2", offset: number) => ({ buffer, format, stride, offset });
  return {
    attributes: {
      aPosition: at("float32x2", 0),
      aUV: at("float32x2", 8),
      // The one-color layout keeps aLight at 20 so it never matches Pixi's
      // default 24-byte BatchGeometry: Pixi v8's WebGPU pipeline cache keys
      // layouts by offsets/formats, not by attribute name.
      aLight: at("unorm8x4", light ? 20 : 16),
      ...(light ? {} : { aDarkAndFlags: at("unorm8x4", 20) }),
      aTextureIdAndRound: at("uint16x2", light ? 16 : 24),
    },
    indexBuffer: new Buffer({
      data: new Uint32Array(1),
      label: `${name}-indices`,
      usage: BufferUsage.INDEX | BufferUsage.COPY_DST,
      shrinkToFit: false,
    }),
  };
}

/** One-color geometry: position, UV, light RGBA, texture id + packed flags. */
export class CaneLightBatchGeometry extends Geometry {
  constructor() {
    super(batchGeometryLayout(true));
  }
}

/**
 * Interleaved batch geometry: position, UV, light RGBA, dark RGB + flags,
 * Texture ID plus packed round-pixel/sampling flags (28 bytes).
 */
export class CaneBatchGeometry extends Geometry {
  constructor() {
    super(batchGeometryLayout(false));
  }
}

class CaneBatchShader extends Shader {
  readonly maxTextures: number;

  constructor(maxTextures: number, light: boolean, gpuTextures: number) {
    const name = light ? "cane-light-batch" : "cane-batch";
    const webGL1 = gpuTextures === 0;
    const version = webGL1 ? "" : "#version 300 es\n";
    super({
      glProgram: GlProgram.from({
        name,
        preferredFragmentPrecision: "highp",
        ...compileHighShaderGl({
          template: { vertex: version + vertexGlTemplate, fragment: version + fragmentGlTemplate },
          bits: webGL1
            ? [globalUniformsBitGl, webGL1BatchBit(maxTextures, light), roundPixelsBitGl]
            : [globalUniformsBitGl, createTintBitGl(light), caneTextureBit(maxTextures, light, false), roundPixelsBitGl],
        }),
      }),
      ...(!webGL1 && {
        gpuProgram: compileHighShaderGpuProgram({
          name,
          bits: [createTintBitGpu(light), caneTextureBit(gpuTextures, light, true), roundPixelsBit],
        }),
      }),
      // Pixi's GL uniform-sync cache omits array length from its key. A
      // one-sampler group named uTextures would poison later multi-sampler
      // uploads (including Pixi sprites), leaving every sampler on unit zero.
      resources: { batchSamplers: maxTextures === 1
        ? new UniformGroup({ uCaneSingleTexture: { value: 0, type: "i32" } }, { isStatic: true })
        : getBatchSamplersUniformGroup(maxTextures) },
    });
    this.maxTextures = maxTextures;
  }
}

const sharedShaders = new Map<number, CaneBatchShader>();
let detectedMaxTexturesPerBatch = 0;

/**
 * Pixi custom batchers are constructed without a Renderer argument. Use the
 * same cached WebGL capability probe as Pixi/Spine and retain a conservative
 * fallback for WebGPU-only or restricted browser environments.
 */
export function getCaneMaxTexturesPerBatch(): number {
  if (detectedMaxTexturesPerBatch === 0) {
    detectedMaxTexturesPerBatch = CANE_PIXI_FALLBACK_TEXTURES_PER_BATCH;
    try {
      const detected = getMaxTexturesPerBatch();
      if (Number.isSafeInteger(detected) && detected > 0) detectedMaxTexturesPerBatch = Math.min(detected, 0xffff);
    } catch { /* keep the fallback */ }
  }
  return detectedMaxTexturesPerBatch;
}

const colorByte = (value: number): number => Math.min(255, Math.max(0, Math.round(value)));
const wrapCode = (value: string | undefined): number => value === "repeat" ? 1 : value === "mirror-repeat" ? 2 : 0;

abstract class CaneBatcherBase extends Batcher {
  readonly name: string;
  readonly geometry: Geometry;
  readonly vertexSize: number;
  readonly #light: boolean;
  // WebGL 1 has no paired WebGPU program. Zero gives it a separate shader cache key.
  gpuTextures = 1;
  #shaderTextures = 1;
  #destroyed = false;

  constructor(light: boolean) {
    const maxTextures = getCaneMaxTexturesPerBatch();
    const vertexSize = (light ? CANE_PIXI_LIGHT_VERTEX_STRIDE_BYTES : CANE_PIXI_VERTEX_STRIDE_BYTES) / 4;
    super({ maxTextures, attributesInitialSize: 256 * vertexSize, indicesInitialSize: 384 });
    this.#light = light;
    this.name = light ? CANE_PIXI_LIGHT_BATCHER_NAME : CANE_PIXI_BATCHER_NAME;
    this.geometry = light ? new CaneLightBatchGeometry() : new CaneBatchGeometry();
    this.vertexSize = vertexSize;
  }

  get shader(): Shader {
    if (this.#destroyed) return null as unknown as Shader;
    // Specialize code, not batch capacity: all textures still coalesce up to
    // Pixi's device limit. Power-of-two variants bound the shared program cache.
    const count = Math.min(this.maxTextures, 2 ** Math.ceil(Math.log2(this.#shaderTextures)));
    const key = this.gpuTextures * 0x20000 + count * 2 + +this.#light;
    let shader = sharedShaders.get(key);
    if (shader === undefined) sharedShaders.set(key, shader = new CaneBatchShader(count, this.#light, this.gpuTextures));
    return shader;
  }

  override begin(): void {
    super.begin();
    this.#shaderTextures = 1;
  }

  override break(instructionSet: InstructionSet): void {
    const start = this.batchIndex;
    super.break(instructionSet);
    for (let index = start; index < this.batchIndex; index += 1) {
      const batch = this.batches[index]!;
      // Our shader premultiplies its output even for straight-alpha textures.
      // Undo Pixi's texture-based blend substitution to avoid multiplying twice.
      if (batch.blendMode === "normal-npm") batch.blendMode = "normal";
      else if (batch.blendMode === "screen-npm") batch.blendMode = "screen";
      this.#shaderTextures = Math.max(this.#shaderTextures, batch.textures.count);
    }
  }

  override packAttributes(
    batchable: BatchableMeshElement,
    float32View: Float32Array,
    uint32View: Uint32Array,
    index: number,
    textureId: number,
  ): void {
    const element = batchable as CaneBatchElement;
    const light = this.#light;
    const size = this.vertexSize;
    const { a, b, c, d, tx, ty } = element.transform;
    const source = element.source;
    const positions = source.draw.vertices;
    const uvs = source.draw.uvs;
    const group = element.renderable.groupColorAlpha;
    const pack = (rgb: Float32Array, alpha: number): number => (
      colorByte(rgb[0]! * (group & 0xff))
      | (colorByte(rgb[1]! * ((group >>> 8) & 0xff)) << 8)
      | (colorByte(rgb[2]! * ((group >>> 16) & 0xff)) << 16)
      | (alpha << 24)) >>> 0;
    const flags = source.materialFlags
      | (element.renderable.blendColorSpace === "linear" ? FLAG_LINEAR_BLEND : 0)
      | (element.blendMode === "add-npm" ? FLAG_OUTPUT_STRAIGHT : 0);
    const lightPacked = pack(source.draw.light, Math.min(255, Math.max(0, Math.round(source.draw.light[3]! * (group >>> 24)))));
    const style = source.texture.source.style;
    const sampling = (style.minFilter === "linear" ? 1 : 0) | (style.magFilter === "linear" ? 2 : 0)
      | (wrapCode(style.addressModeU) << 2) | (wrapCode(style.addressModeV) << 4);
    // Bit 0 rounds pixels, bits 1–5 carry light-layout color flags, bits 6–11 sample settings.
    const packed = (textureId << 16) | (element.roundPixels & 1) | (sampling << 6);
    const first = light ? packed | (flags << 1) : lightPacked;
    const second = light ? lightPacked : pack(source.draw.dark, flags);

    for (let offset = 0; offset < source.vertexCount * 2; offset += 2) {
      const x = positions[offset] as number;
      const y = -(positions[offset + 1] as number);
      float32View[index] = a * x + c * y + tx;
      float32View[index + 1] = d * y + b * x + ty;
      float32View[index + 2] = uvs[offset] as number;
      float32View[index + 3] = uvs[offset + 1] as number;
      uint32View[index + 4] = first;
      uint32View[index + 5] = second;
      if (!light) uint32View[index + 6] = packed;
      index += size;
    }
  }

  override packQuadAttributes(): void {
    // Elements always use indexed triangle packing.
  }

  override destroy(): void {
    // The shader is shared by every batcher of this family.
    this.#destroyed = true;
    super.destroy();
  }
}

export class CaneLightBatcher extends CaneBatcherBase {
  static readonly extension = {
    type: [ExtensionType.Batcher],
    name: CANE_PIXI_LIGHT_BATCHER_NAME,
  } as const;

  constructor() {
    super(true);
  }
}

export class CaneBatcher extends CaneBatcherBase {
  static readonly extension = {
    type: [ExtensionType.Batcher],
    name: CANE_PIXI_BATCHER_NAME,
  } as const;

  constructor() {
    super(false);
  }
}

class CaneBatchElement implements BatchableMeshElement {
  readonly topology: Topology = "triangle-list";
  readonly packAsQuad = false;
  readonly indexOffset = 0;
  readonly attributeOffset = 0;
  readonly renderable: CaneView;
  source!: BatchSource;
  texture!: Texture;
  blendMode!: BLEND_MODES;
  roundPixels!: 0 | 1;
  _textureId = 0;
  _attributeStart = 0;
  _indexStart = 0;
  _batcher!: Batcher;
  _batch!: Batch;

  constructor(renderable: CaneView, source: BatchSource) {
    this.renderable = renderable;
    this.sync(source);
  }

  get batcherName(): string {
    return (this.source.materialFlags & FLAG_TWO_COLOR) !== 0 ? CANE_PIXI_BATCHER_NAME : CANE_PIXI_LIGHT_BATCHER_NAME;
  }

  get positions(): number[] | Float32Array {
    return this.source.draw.vertices;
  }

  get uvs(): number[] | Float32Array {
    return this.source.draw.uvs;
  }

  get indices(): number[] | Uint32Array {
    return this.source.indices;
  }

  get transform(): Matrix {
    return this.renderable.groupTransform;
  }

  get attributeSize(): number {
    return this.source.vertexCount;
  }

  get indexSize(): number {
    return this.source.indexCount;
  }

  sync(source: BatchSource): void {
    this.source = source;
    this.texture = source.texture;
    this.blendMode = effectiveBlendMode(this.renderable, source);
    this.roundPixels = this.renderable._roundPixels;
  }
}

class CaneGpuData {
  structureVersion = -1;
  elements: CaneBatchElement[] = [];
  readonly slots: (CaneBatchElement | undefined)[] = [];

  destroy(): void {
    this.slots.length = 0;
    this.elements = [];
  }
}

export class CaneBatchPipe implements RenderPipe<CaneView> {
  static readonly extension = {
    type: [ExtensionType.WebGLPipes, ExtensionType.WebGPUPipes],
    name: CANE_PIXI_BATCHER_NAME,
  } as const;

  readonly #renderer: Renderer;
  readonly #preparedWebGpuBatchers = new Set<Batcher>();
  readonly #linearPass: CaneLinearPass;

  constructor(renderer: Renderer) {
    this.#renderer = renderer;
    this.#linearPass = new CaneLinearPass(renderer);
  }

  validateRenderable(view: CaneView): boolean {
    const data = this.#gpuData(view);
    const elements = data.elements;
    const sources = view.sources;
    if (data.structureVersion !== view.structureVersion || elements.length !== sources.length) return true;
    for (let index = 0; index < elements.length; index += 1) {
      const element = elements[index] as CaneBatchElement;
      const source = sources[index] as BatchSource;
      if (element.source !== source || element.blendMode !== effectiveBlendMode(view, source)) return true;
      if (element.texture !== source.texture) {
        if (!element._batcher.checkAndUpdateTexture(element, source.texture)) return true;
        element.texture = source.texture;
      }
    }
    return false;
  }

  addRenderable(view: CaneView, instructionSet: InstructionSet): void {
    const renderer = this.#renderer;
    const data = this.#gpuData(view);
    data.elements.length = view.sources.length;
    for (let i = 0; i < view.sources.length; i++) {
      const source = view.sources[i]!;
      const element = data.slots[source.draw.slot] ??= new CaneBatchElement(view, source);
      element.sync(source);
      data.elements[i] = element;
    }
    data.structureVersion = view.structureVersion;
    const batchPipe = renderer.renderPipes.batch;
    const linear = view.blendColorSpace === "linear";
    const mark = (action: string): void => {
      if (!linear) return;
      batchPipe.break(instructionSet);
      instructionSet.add({ renderPipeId: "cane", action, canBundle: false } as never);
    };
    mark("begin-linear");
    for (const element of data.elements) batchPipe.addToBatch(element, instructionSet);
    mark("end-linear");
    if (renderer.type === RendererType.WEBGL && (renderer as WebGLRenderer).context.webGLVersion === 1) {
      for (const element of data.elements) (element._batcher as CaneBatcherBase).gpuTextures = 0;
    }
    // Pixi's WebGPU batch adaptor binds geometry before its first pipeline
    // lookup, so a custom batcher's layout key is still zero and can alias
    // another batcher's attribute-name cache. One official lookup primes it.
    if (renderer.type === RendererType.WEBGPU) {
      for (const { _batcher: batcher } of data.elements) {
        if (this.#preparedWebGpuBatchers.has(batcher)) continue;
        // Pixi caches texture bind groups by resources alone. Match its complete
        // texture layout so a shared texture can cross Cane and ordinary batches.
        (batcher as CaneBatcherBase).gpuTextures = (renderer as WebGPURenderer).limits.maxBatchableTextures;
        (renderer as WebGPURenderer).pipeline.getPipeline(batcher.geometry, batcher.shader.gpuProgram, State.default2d);
        this.#preparedWebGpuBatchers.add(batcher);
      }
    }
  }

  execute(instruction: { action?: string }): void {
    if (instruction.action === "begin-linear") this.#linearPass.begin();
    else if (instruction.action === "end-linear") this.#linearPass.end();
  }

  updateRenderable(view: CaneView): void {
    const elements = this.#gpuData(view).elements;
    for (let index = 0; index < elements.length; index += 1) {
      const element = elements[index] as CaneBatchElement;
      element.sync(view.sources[index] as BatchSource);
      element._batcher.updateElement(element);
    }
  }

  destroy(): void {
    this.#preparedWebGpuBatchers.clear();
    this.#linearPass.destroy();
    // Per-view GPU data is owned and released by ViewContainer.unload().
  }

  #gpuData(view: CaneView): CaneGpuData {
    return (view._gpuData[this.#renderer.uid] ??= new CaneGpuData()) as CaneGpuData;
  }
}

/**
 * Canvas2D downgrade for Core-authored Region/Mesh triangles.
 *
 * It preserves geometry, UVs, alpha, affine transforms, Core CPU clipping and
 * Canvas-supported blend modes. Canvas2D has no shader stage, so RGB light
 * tint, two-color dark tint and explicit linear-light conversion are omitted;
 * callers can inspect `CANE_PIXI_CANVAS_CAPABILITIES` before selecting it.
 */
export class CaneCanvasPipe implements RenderPipe<CaneView> {
  static readonly extension = {
    type: [ExtensionType.CanvasPipes],
    name: CANE_PIXI_BATCHER_NAME,
  } as const;

  readonly #renderer: CanvasRenderer;

  constructor(renderer: Renderer) {
    this.#renderer = renderer as CanvasRenderer;
  }

  validateRenderable(_view: CaneView): boolean {
    return false;
  }

  addRenderable(view: CaneView, instructionSet: InstructionSet): void {
    this.#renderer.renderPipes.batch.break(instructionSet);
    instructionSet.add(view);
  }

  updateRenderable(_view: CaneView): void {}

  execute(view: CaneView): void {
    if (!view.isRenderable) return;
    if (view.blendColorSpace === "linear") throw new Error("Cane Linear blending requires the WebGL or WebGPU renderer; Canvas is a Gamma-only downgrade.");
    const contextSystem = this.#renderer.canvasContext;
    const context = contextSystem.activeContext;
    contextSystem.setContextTransform(view.groupTransform, view._roundPixels !== 0);
    const groupAlpha = (view.groupColorAlpha >>> 24) / 255;

    for (const source of view.sources) {
      const image = source.draw.light[3]! > 0 && groupAlpha > 0 ? canvasUtils.getCanvasSource(source.texture) : null;
      if (image === null) continue;
      const textureSource = source.texture.source;
      const smooth = textureSource.style.scaleMode !== "nearest";
      if (context[contextSystem.smoothProperty] !== smooth) context[contextSystem.smoothProperty] = smooth;
      contextSystem.setBlendMode(effectiveBlendMode(view, source));
      context.globalAlpha = source.draw.light[3]! * groupAlpha;
      const width = textureSource.pixelWidth;
      const height = textureSource.pixelHeight;
      const { vertices: positions, uvs } = source.draw;
      const indices = source.indices;
      for (let offset = 0; offset < source.indexCount; offset += 3) {
        const p0 = (indices[offset] as number) * 2;
        const p1 = (indices[offset + 1] as number) * 2;
        const p2 = (indices[offset + 2] as number) * 2;
        // Affine map from the triangle's texel coordinates to its Pixi-space corners.
        const sx0 = (uvs[p0] as number) * width, sy0 = (uvs[p0 + 1] as number) * height;
        const sx1 = (uvs[p1] as number) * width, sy1 = (uvs[p1 + 1] as number) * height;
        const sx2 = (uvs[p2] as number) * width, sy2 = (uvs[p2 + 1] as number) * height;
        const dx0 = positions[p0] as number, dy0 = -(positions[p0 + 1] as number);
        const dx1 = positions[p1] as number, dy1 = -(positions[p1 + 1] as number);
        const dx2 = positions[p2] as number, dy2 = -(positions[p2 + 1] as number);
        const denominator = sx0 * (sy1 - sy2) + sx1 * (sy2 - sy0) + sx2 * (sy0 - sy1);
        if (!Number.isFinite(denominator) || Math.abs(denominator) <= Number.EPSILON) continue;
        const solve = (v0: number, v1: number, v2: number): [number, number, number] => [
          (v0 * (sy1 - sy2) + v1 * (sy2 - sy0) + v2 * (sy0 - sy1)) / denominator,
          (v0 * (sx2 - sx1) + v1 * (sx0 - sx2) + v2 * (sx1 - sx0)) / denominator,
          (v0 * (sx1 * sy2 - sx2 * sy1) + v1 * (sx2 * sy0 - sx0 * sy2) + v2 * (sx0 * sy1 - sx1 * sy0)) / denominator,
        ];
        const [a, c, tx] = solve(dx0, dx1, dx2);
        const [b, d, ty] = solve(dy0, dy1, dy2);
        context.save();
        context.beginPath();
        context.moveTo(dx0, dy0);
        context.lineTo(dx1, dy1);
        context.lineTo(dx2, dy2);
        context.closePath();
        context.clip();
        context.transform(a, b, c, d, tx, ty);
        context.drawImage(image, 0, 0, width, height);
        context.restore();
      }
    }
    context.globalAlpha = 1;
  }

  destroy(): void {}
}

let installed = false;

/** Register the Cane batcher and render pipe. Call before creating a Pixi renderer. */
export function installCaneRenderer(): void {
  if (installed) return;
  extensions.add(CaneLightBatcher, CaneBatcher, CaneBatchPipe, CaneCanvasPipe);
  installed = true;
}

function effectiveBlendMode(view: CaneView, source: BatchSource): BLEND_MODES {
  const blendMode = view.groupBlendMode === "normal" ? source.blendMode : view.groupBlendMode;
  // Pixi's add-npm state provides exact source/destination alpha addition on
  // both WebGL and WebGPU. The shader emits straight RGB only for this state.
  return blendMode === "add" ? "add-npm" : blendMode;
}

/** Build the two layouts from common color math; no variant branches reach the GPU. */
function createTintBitGpu(light: boolean): HighShaderBit {
  const flagsVarying = light
    ? "@out @interpolate(flat) vCaneFlags: u32;"
    : "@in aDarkAndFlags: vec4<f32>; @out vDarkAndFlags: vec4<f32>;";
  return {
    name: light ? "cane-light-tint" : "cane-tint",
    vertex: {
      header: `@in aLight: vec4<f32>; @out vLight: vec4<f32>; ${flagsVarying}`,
      main: `vLight = aLight; ${light ? "vCaneFlags = aTextureIdAndRound.x >> 1u;" : "vDarkAndFlags = aDarkAndFlags;"}`,
      end: /* wgsl */`
        if ((aTextureIdAndRound.x & 1u) == 1u && aTextureIdAndRound.x != 1u) {
          vPosition = vec4<f32>(roundPixels(vPosition.xy, globalUniforms.uResolution), vPosition.zw);
        }
      `,
    },
    fragment: {
      header: `@in vLight: vec4<f32>; ${light ? "@in @interpolate(flat) vCaneFlags: u32;" : "@in vDarkAndFlags: vec4<f32>;"}`,
      end: /* wgsl */`
        let caneFlags = ${light ? "vCaneFlags" : "u32(round(vDarkAndFlags.a * 255.0))"};
        let caneLinearBlend = (caneFlags & 16u) != 0u;
        let caneTexturePremultiplied = (caneFlags & ${FLAG_TEXTURE_PREMULTIPLIED}u) != 0u;
        let caneOutputStraight = (caneFlags & ${FLAG_OUTPUT_STRAIGHT}u) != 0u;
        let caneTextureAlpha = outColor.a;
        var caneTextureRgb = outColor.rgb;
        if (caneTexturePremultiplied) {
          if (caneTextureAlpha > 0.000001) {
            caneTextureRgb /= caneTextureAlpha;
          } else {
            caneTextureRgb = vec3<f32>(0.0);
          }
        }
        let caneLight = select(vLight.rgb, caneDecode(vLight.rgb), caneLinearBlend);
        var caneStraight = caneTextureRgb * caneLight;
        ${light ? "" : /* wgsl */`
          let caneDark = select(vDarkAndFlags.rgb, caneDecode(vDarkAndFlags.rgb), caneLinearBlend);
          if ((caneFlags & ${FLAG_TWO_COLOR}u) != 0u) {
            caneStraight = caneDark + (caneLight - caneDark) * caneTextureRgb;
          }
        `}
        caneStraight = clamp(caneStraight, vec3<f32>(0.0), vec3<f32>(1.0));
        let caneOutputAlpha = clamp(caneTextureAlpha * vLight.a, 0.0, 1.0);
        if (caneOutputStraight) {
          var caneGlobalStraight = vec3<f32>(0.0);
          if (vColor.a > 0.000001) {
            caneGlobalStraight = vColor.rgb / vColor.a;
            if (caneLinearBlend) { caneGlobalStraight = caneDecode(caneGlobalStraight); }
          }
          finalColor = vec4<f32>(caneStraight * caneGlobalStraight, caneOutputAlpha * vColor.a);
        } else {
          finalColor = vec4<f32>(caneStraight * caneOutputAlpha, caneOutputAlpha) * vec4<f32>(
            select(vColor.rgb, caneDecode(${light
              ? "select(vec3<f32>(0.0), vColor.rgb / max(vColor.a, .000001), vColor.a > .000001)"
              : "vColor.rgb / max(vColor.a, .000001)"}) * vColor.a, caneLinearBlend), vColor.a);
        }
      `,
    },
  };
}

function createTintBitGl(light: boolean): HighShaderBit {
  return {
    name: light ? "cane-light-tint-gl" : "cane-tint-gl",
    vertex: {
      header: /* glsl */`
        in vec4 aLight;
        out vec4 vLight;
        ${light ? "flat out uint vCaneFlags;" : "in vec4 aDarkAndFlags; out vec4 vDarkAndFlags;"}
      `,
      main: `vLight = aLight; ${light ? "vCaneFlags = uint(aTextureIdAndRound.x + 0.5) >> 1u;" : "vDarkAndFlags = aDarkAndFlags;"}`,
      end: /* glsl */`
        float caneRoundAndFlags = floor(aTextureIdAndRound.x + 0.5);
        if (mod(caneRoundAndFlags, 2.0) >= 1.0 && caneRoundAndFlags != 1.0) {
          gl_Position.xy = roundPixels(gl_Position.xy, uResolution);
        }
      `,
    },
    fragment: {
      header: `in vec4 vLight; ${light ? "flat in uint vCaneFlags;" : "in vec4 vDarkAndFlags;"}`,
      end: /* glsl */`
        uint caneFlags = ${light ? "vCaneFlags" : "uint(vDarkAndFlags.a * 255.0 + 0.5)"};
        bool caneLinearBlend = caneHas(caneFlags, 16u);
        bool caneTexturePremultiplied = caneHas(caneFlags, ${FLAG_TEXTURE_PREMULTIPLIED}u);
        bool caneOutputStraight = caneHas(caneFlags, ${FLAG_OUTPUT_STRAIGHT}u);
        float caneTextureAlpha = outColor.a;
        vec3 caneTextureRgb = outColor.rgb;
        if (caneTexturePremultiplied) {
          if (caneTextureAlpha > 0.000001) {
            caneTextureRgb /= caneTextureAlpha;
          } else {
            caneTextureRgb = vec3(0.0);
          }
        }
        vec3 caneLight = caneLinearBlend ? caneDecode(vLight.rgb) : vLight.rgb;
        vec3 caneStraight = caneTextureRgb * caneLight;
        ${light ? "" : /* glsl */`
          vec3 caneDark = caneLinearBlend ? caneDecode(vDarkAndFlags.rgb) : vDarkAndFlags.rgb;
          if (caneHas(caneFlags, ${FLAG_TWO_COLOR}u)) {
            caneStraight = caneDark + (caneLight - caneDark) * caneTextureRgb;
          }
        `}
        caneStraight = clamp(caneStraight, vec3(0.0), vec3(1.0));
        float caneOutputAlpha = clamp(caneTextureAlpha * vLight.a, 0.0, 1.0);
        if (caneOutputStraight) {
          vec3 caneGlobalStraight = vColor.a > 0.000001 ? vColor.rgb / vColor.a : vec3(0.0);
          if (caneLinearBlend) caneGlobalStraight = caneDecode(caneGlobalStraight);
          finalColor = vec4(caneStraight * caneGlobalStraight, caneOutputAlpha * vColor.a);
        } else {
          finalColor = vec4(caneStraight * caneOutputAlpha, caneOutputAlpha) *
            vec4(caneLinearBlend ? caneDecode(vColor.rgb / max(vColor.a, .000001)) * vColor.a : vColor.rgb, vColor.a);
        }
      `,
    },
  };
}
