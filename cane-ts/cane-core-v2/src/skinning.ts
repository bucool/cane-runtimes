import type { Geometry } from "./geometry.js";

/** Shared immutable binding attributes; each influence is [x, y, weight, bone]. */
export class SkinningBindings {
  readonly vertices: Float32Array;
  constructor(geometry: Geometry, bone: number, readonly influences: number) {
    const data = this.vertices = new Float32Array(geometry.vertexCount * influences * 4);
    for (let v = 0; v < geometry.vertexCount; v++) {
      const first = geometry.starts.length ? geometry.starts[v]! : v;
      const end = geometry.starts.length ? geometry.starts[v + 1]! : v + 1;
      for (let i = first, p = v * influences * 4; i < end; i++, p += 4) {
        data[p] = geometry.positions[i * 2]!; data[p + 1] = geometry.positions[i * 2 + 1]!;
        data[p + 2] = geometry.starts.length ? geometry.weights[i]! : 1;
        data[p + 3] = geometry.starts.length ? geometry.bones[i]! : bone;
      }
    }
  }
}

/** One evaluated frame shared by its deferred draws; CPU queries never read a newer pose. */
export class SkinningFrame {
  readonly world: Float64Array;
  readonly palette: Float32Array;
  constructor(bones: number) {
    this.world = new Float64Array(bones * 6); this.palette = new Float32Array(bones * 8);
  }
  update(world: Float64Array): void {
    this.world.set(world);
    const p = this.palette;
    for (let s = 0, t = 0; s < world.length; s += 6, t += 8) {
      p[t] = world[s]!; p[t + 1] = world[s + 2]!; p[t + 2] = world[s + 4]!;
      p[t + 4] = world[s + 1]!; p[t + 5] = world[s + 3]!; p[t + 6] = world[s + 5]!;
    }
  }
}

export interface Skinning {
  bindings: SkinningBindings;
  frame: SkinningFrame;
  /** Final skeleton-space translation, applied after skinning. */
  placement: Float32Array;
}

/** Renderer-neutral GLSL math. The host declares a_bindN, a_placement and u_caneBones. */
export function skinningShader(influences: number): string {
  return `vec2 caneInfluence(vec4 binding) {
    int b = int(binding.w) * 2;
    vec4 x = u_caneBones[b], y = u_caneBones[b + 1];
    return vec2(dot(x.xy, binding.xy) + x.z, dot(y.xy, binding.xy) + y.z) * binding.z;
  }
  vec2 caneSkinVertex() {
    return ${Array.from({length: influences}, (_, i) => `caneInfluence(a_bind${i})`).join(" + ")} + a_placement;
  }`;
}
