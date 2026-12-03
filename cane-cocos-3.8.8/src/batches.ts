import { gfx, macro, RenderData, sys } from "cc";
import type { Mat4, UIRenderer } from "cc";
import type { Draw } from "@cane-runtime/core";
import { toLinear } from "./color.js";

export const vertexStride = 13;
const attributes = [
  new gfx.Attribute(gfx.AttributeName.ATTR_POSITION, gfx.Format.RGB32F),
  new gfx.Attribute(gfx.AttributeName.ATTR_TEX_COORD, gfx.Format.RG32F),
  new gfx.Attribute(gfx.AttributeName.ATTR_COLOR, gfx.Format.RGBA32F),
  new gfx.Attribute("a_color2", gfx.Format.RGBA32F),
];

/** One contiguous texture/blend run; capacity survives animation and clipping changes. */
export class Batch {
  readonly data = RenderData.add(attributes);
  first = 0; end = 0; firstIndex = -1;
  vertices = 0; indices = 0;
  texture = -1; blend = -1;
  private vertexCapacity = 0;
  private indexCapacity = 0;
  private indexStorage: Uint16Array = new Uint16Array(0);
  indexView: Uint16Array = this.indexStorage;
  /** Last uploaded spans: first vertex, count, light RGBA, dark RGBA. */
  readonly colors: Float64Array[] = [];

  allocate(owner: UIRenderer, limit: number): void {
    if (this.vertices > this.vertexCapacity || this.indices > this.indexCapacity) {
      this.vertexCapacity = Math.min(limit, Math.max(this.vertices, this.vertexCapacity * 2));
      this.indexCapacity = Math.min(limit * 4, Math.max(this.indices, this.indexCapacity * 2));
      this.data.resize(this.vertexCapacity, this.indexCapacity);
      this.colors.length = 0;
      this.indexStorage = sys.isNative ? this.data.chunk.ib as Uint16Array : new Uint16Array(this.indexCapacity);
      this.indexView = this.indexStorage.subarray(0, this.indices);
    } else if (this.indexView.length !== this.indices) {
      this.indexView = this.indexStorage.subarray(0, this.indices);
    }
    this.data.updateSize(this.vertices, this.indices);
    if (sys.isNative) this.data.initRenderDrawInfo(owner, 2);
  }
}

/** The normal path copies each final vertex once. Oversized draws split at triangle boundaries. */
export class Batches {
  readonly items: Batch[] = [];
  count = 0;
  readonly limit = Math.min(65535, Math.floor(macro.BATCHER2D_MEM_INCREMENT * 1024 / (vertexStride * 4)));

  plan(draws: readonly Draw[], breaks?: ReadonlySet<number>): void {
    this.count = 0;
    let current: Batch | null = null;
    for (let i = 0; i < draws.length; i++) {
      const draw = draws[i]!;
      if (!draw.indexCount) continue;
      if (draw.vertexCount > this.limit || draw.indexCount > this.limit * 4) {
        const step = Math.floor(this.limit / 3) * 3;
        for (let offset = 0; offset < draw.indexCount; offset += step) {
          const batch = this.next(i, draw);
          batch.firstIndex = offset;
          batch.vertices = batch.indices = Math.min(step, draw.indexCount - offset);
          batch.end = i + 1;
        }
        current = null;
        continue;
      }
      if (!current || breaks?.has(i) || current.texture !== draw.texture || current.blend !== draw.blend ||
          current.vertices + draw.vertexCount > this.limit || current.indices + draw.indexCount > this.limit * 4) {
        current = this.next(i, draw);
      }
      current.end = i + 1;
      current.vertices += draw.vertexCount; current.indices += draw.indexCount;
    }
  }

  private next(first: number, draw: Draw): Batch {
    const item = this.items[this.count] ??= new Batch();
    this.count++;
    item.first = first; item.end = first; item.firstIndex = -1;
    item.vertices = item.indices = 0; item.texture = draw.texture; item.blend = draw.blend;
    return item;
  }

  clear(): void {
    for (const item of this.items) RenderData.remove(item.data);
    this.items.length = this.count = 0;
  }
}

export function fillBatch(batch: Batch, draws: readonly Draw[], matrix: Readonly<Mat4>,
  red: number, green: number, blue: number, alpha: number, linear = false): void {
  if (linear) { red = toLinear(red); green = toLinear(green); blue = toLinear(blue); }
  const target = batch.data.chunk.vb, indices = batch.indexView, base = batch.data.chunk.vertexOffset;
  const xx = matrix.m00, xy = matrix.m04, tx = matrix.m12;
  const yx = matrix.m01, yy = matrix.m05, ty = matrix.m13;
  const zx = matrix.m02, zy = matrix.m06, tz = matrix.m14;
  let vertex = 0, index = 0, span = 0;
  for (let d = batch.first; d < batch.end; d++) {
    const draw = draws[d]!, split = batch.firstIndex >= 0;
    if (!draw.indexCount) continue;
    const count = split ? batch.vertices : draw.vertexCount;
    const light = draw.light, dark = draw.dark, positions = draw.vertices, uvs = draw.uvs;
    const r = (linear ? toLinear(light[0]!) : light[0]!) * red;
    const g = (linear ? toLinear(light[1]!) : light[1]!) * green;
    const b = (linear ? toLinear(light[2]!) : light[2]!) * blue, a = light[3]! * alpha;
    const dr = (linear ? toLinear(dark[0]!) : dark[0]!) * red;
    const dg = (linear ? toLinear(dark[1]!) : dark[1]!) * green;
    const db = (linear ? toLinear(dark[2]!) : dark[2]!) * blue, da = dark[3]!;
    for (let i = 0, p = vertex * vertexStride; i < count; i++, p += vertexStride) {
      const source = (split ? draw.indices[batch.firstIndex + i]! : i) * 2;
      const x = positions[source]!, y = positions[source + 1]!;
      target[p] = x * xx + y * xy + tx;
      target[p + 1] = x * yx + y * yy + ty;
      target[p + 2] = x * zx + y * zy + tz;
      target[p + 3] = uvs[source]!; target[p + 4] = uvs[source + 1]!;
    }
    const color = batch.colors[span++] ??= new Float64Array(10);
    if (color[0] !== vertex || color[1] !== count || color[2] !== r || color[3] !== g || color[4] !== b ||
        color[5] !== a || color[6] !== dr || color[7] !== dg || color[8] !== db || color[9] !== da) {
      color[0] = vertex; color[1] = count; color[2] = r; color[3] = g; color[4] = b; color[5] = a;
      color[6] = dr; color[7] = dg; color[8] = db; color[9] = da;
      for (let i = 0, p = vertex * vertexStride; i < count; i++, p += vertexStride) {
        target[p + 5] = r; target[p + 6] = g; target[p + 7] = b; target[p + 8] = a;
        target[p + 9] = dr; target[p + 10] = dg; target[p + 11] = db; target[p + 12] = da;
      }
    }
    if (split) for (let i = 0; i < count; i++) indices[index++] = base + vertex + i;
    else for (let i = 0; i < draw.indexCount; i++) indices[index++] = base + vertex + draw.indices[i]!;
    vertex += count;
  }
  batch.colors.length = span;
}
