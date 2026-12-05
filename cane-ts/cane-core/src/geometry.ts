import { SkinningBindings } from "./skinning.js";

const emptyIndices = new Uint32Array(0), emptyWeights = new Float64Array(0), emptyRuns = new Int32Array(0);

/** Unweighted positions are attachment-local. Weighted positions are bone-local bind
 * points, one pair per influence. Weights are normalized by the asset compiler. */
export class Geometry {
  readonly vertexCount: number;
  readonly influences: number;
  private skinBindings: Map<number, SkinningBindings> | undefined;
  private readonly rigidBone: number;
  private readonly runs: Int32Array;
  constructor(
    readonly positions: Float64Array,
    readonly bones: Uint32Array = emptyIndices,
    readonly weights: Float64Array = emptyWeights,
    readonly starts: Uint32Array = emptyIndices,
  ) {
    this.vertexCount = starts.length ? starts.length - 1 : positions.length / 2;
    let influences = 1;
    for (let i = 1; i < starts.length; i++) influences = Math.max(influences, starts[i]! - starts[i - 1]!);
    this.influences = influences;
    this.rigidBone = bones.length > 0 && bones.length === this.vertexCount &&
      starts.every((start, i) => start === i) && weights.every(weight => weight === 1) &&
      bones.every(bone => bone === bones[0]) ? bones[0]! : -1;
    const runs: number[] = [];
    if (starts.length && this.rigidBone < 0) for (let v = 0; v < this.vertexCount; v++) {
      const first = starts[v]!, count = starts[v + 1]! - first;
      const a = count > 0 && count <= 2 ? bones[first]! * 6 : -1;
      const b = count === 2 ? bones[first + 1]! * 6 : -1;
      if (runs.length && runs[runs.length - 2] === a && runs[runs.length - 1] === b) runs[runs.length - 3] = v + 1;
      else runs.push(v + 1, a, b);
    }
    this.runs = runs.length ? Int32Array.from(runs) : emptyRuns;
  }

  /** Prepared only when an adapter requests GPU skinning. Weighted geometry is slot-independent. */
  skinning(slotBone: number): SkinningBindings {
    const key = this.starts.length ? -1 : slotBone, cache = this.skinBindings ??= new Map();
    let bindings = cache.get(key);
    if (!bindings) cache.set(key, bindings = new SkinningBindings(this, slotBone, this.influences));
    return bindings;
  }

  /** Writes caller-owned final vertices. Deformation is local and per influence. */
  writeWorld(world: Float64Array, slotBone: number, deform: Float64Array | null, out: Float32Array | Float64Array): void {
    const positions = this.positions;
    if (this.starts.length === 0 || this.rigidBone >= 0) {
      const m = (this.rigidBone < 0 ? slotBone : this.rigidBone) * 6;
      const a = world[m]!, b = world[m + 1]!, c = world[m + 2]!, d = world[m + 3]!;
      const tx = world[m + 4]!, ty = world[m + 5]!;
      for (let i = 0; i < positions.length; i += 2) {
        const x = positions[i]! + (deform ? deform[i]! : 0), y = positions[i + 1]! + (deform ? deform[i + 1]! : 0);
        out[i] = a * x + c * y + tx; out[i + 1] = b * x + d * y + ty;
      }
      return;
    }
    const starts = this.starts, bones = this.bones, weights = this.weights;
    if (!deform) {
      // Adjacent vertices usually share one or two bones. Load those matrices once per run.
      for (let r = 0, vertex = 0; r < this.runs.length; r += 3) {
        const end = this.runs[r]!, m = this.runs[r + 1]!, n = this.runs[r + 2]!;
        if (m < 0) {
          for (; vertex < end; vertex++) {
            let x = 0, y = 0;
            for (let j = starts[vertex]!; j < starts[vertex + 1]!; j++) {
              const q = bones[j]! * 6, p = j * 2, weight = weights[j]!, px = positions[p]!, py = positions[p + 1]!;
              x += (world[q]! * px + world[q + 2]! * py + world[q + 4]!) * weight;
              y += (world[q + 1]! * px + world[q + 3]! * py + world[q + 5]!) * weight;
            }
            out[vertex * 2] = x; out[vertex * 2 + 1] = y;
          }
          continue;
        }
        const a = world[m]!, b = world[m + 1]!, c = world[m + 2]!, d = world[m + 3]!, tx = world[m + 4]!, ty = world[m + 5]!;
        let j = starts[vertex]!;
        if (n < 0) {
          for (; vertex < end; vertex++, j++) {
            const px = positions[j * 2]!, py = positions[j * 2 + 1]!, w = weights[j]!;
            out[vertex * 2] = 0 + (a * px + c * py + tx) * w;
            out[vertex * 2 + 1] = 0 + (b * px + d * py + ty) * w;
          }
        } else {
          const e = world[n]!, f = world[n + 1]!, g = world[n + 2]!, h = world[n + 3]!, ux = world[n + 4]!, uy = world[n + 5]!;
          for (; vertex < end; vertex++, j += 2) {
            const p = j * 2, px = positions[p]!, py = positions[p + 1]!, qx = positions[p + 2]!, qy = positions[p + 3]!;
            const w = weights[j]!, z = weights[j + 1]!;
            out[vertex * 2] = 0 + (a * px + c * py + tx) * w + (e * qx + g * qy + ux) * z;
            out[vertex * 2 + 1] = 0 + (b * px + d * py + ty) * w + (f * qx + h * qy + uy) * z;
          }
        }
      }
      return;
    }
    for (let vertex = 0; vertex < this.vertexCount; vertex++) {
      let x = 0, y = 0;
      const end = starts[vertex + 1]!;
      for (let influence = starts[vertex]!; influence < end; influence++) {
        const m = bones[influence]! * 6, p = influence * 2, weight = weights[influence]!;
        const px = positions[p]! + deform[p]!, py = positions[p + 1]! + deform[p + 1]!;
        x += (world[m]! * px + world[m + 2]! * py + world[m + 4]!) * weight;
        y += (world[m + 1]! * px + world[m + 3]! * py + world[m + 5]!) * weight;
      }
      out[vertex * 2] = x; out[vertex * 2 + 1] = y;
    }
  }
}

/** Evaluated geometry is also the source for bounds and hit queries. */
export function bounds(vertices: ArrayLike<number>, count = vertices.length / 2): [number, number, number, number] | null {
  if (count === 0) return null;
  let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
  for (let i = 0; i < count * 2; i += 2) {
    minX = Math.min(minX, vertices[i]!); maxX = Math.max(maxX, vertices[i]!);
    minY = Math.min(minY, vertices[i + 1]!); maxY = Math.max(maxY, vertices[i + 1]!);
  }
  return [minX, minY, maxX, maxY];
}

export function containsPoint(vertices: ArrayLike<number>, x: number, y: number): boolean {
  let inside = false;
  for (let i = 0, j = vertices.length - 2; i < vertices.length; j = i, i += 2) {
    const ax = vertices[j]!, ay = vertices[j + 1]!, bx = vertices[i]!, by = vertices[i + 1]!;
    const cross = (x - ax) * (by - ay) - (y - ay) * (bx - ax);
    if (cross === 0 && x >= Math.min(ax, bx) && x <= Math.max(ax, bx) && y >= Math.min(ay, by) && y <= Math.max(ay, by)) return true;
    if ((ay > y) !== (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) inside = !inside;
  }
  return inside;
}

/** Earliest intersection on AB, including touching and collinear overlap. */
export function segmentIntersection(ax:number,ay:number,bx:number,by:number,cx:number,cy:number,dx:number,dy:number):number|null {
  const rx=bx-ax,ry=by-ay,sx=dx-cx,sy=dy-cy,qx=cx-ax,qy=cy-ay,det=rx*sy-ry*sx;
  if(det!==0) {
    const t=(qx*sy-qy*sx)/det,u=(qx*ry-qy*rx)/det;
    return t>=0&&t<=1&&u>=0&&u<=1?t:null;
  }
  if(qx*ry-qy*rx!==0)return null;
  const length=rx*rx+ry*ry;
  if(length===0)return (ax-cx)*sy-(ay-cy)*sx===0&&ax>=Math.min(cx,dx)&&ax<=Math.max(cx,dx)&&ay>=Math.min(cy,dy)&&ay<=Math.max(cy,dy)?0:null;
  const t=(qx*rx+qy*ry)/length,u=((dx-ax)*rx+(dy-ay)*ry)/length;
  return Math.max(t,u)<0||Math.min(t,u)>1?null:Math.max(0,Math.min(t,u));
}

export interface SegmentHit { time:number; x:number; y:number; normalX:number; normalY:number }
