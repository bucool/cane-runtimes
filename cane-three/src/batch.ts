import { Box3, BufferAttribute, BufferGeometry, DynamicDrawUsage, Mesh, Sphere, type Material } from "three";
import type { Draw } from "@cane-runtime/core-v2";
import type { CaneAsset } from "./asset.js";
import { toLinear } from "./texture.js";

interface Layout {
  offset: number; vertices: number; indexOffset: number; indices: Uint32Array | null;
  uvs: Float32Array | null; tint: Float32Array;
}

function attribute(data: Float32Array | Uint32Array, size: number): BufferAttribute {
  return new BufferAttribute(data, size).setUsage(DynamicDrawUsage);
}

function upload(buffer: BufferAttribute, count: number): void {
  buffer.clearUpdateRanges();
  buffer.addUpdateRange(0, count * buffer.itemSize);
  buffer.needsUpdate = true;
}

const shadowAlpha: Material["onBeforeCompile"] = shader => {
  shader.vertexShader = "attribute vec4 caneLight; varying float caneShadowAlpha;\n" +
    shader.vertexShader.replace("#include <begin_vertex>", "#include <begin_vertex>\ncaneShadowAlpha = caneLight.a;");
  shader.fragmentShader = "varying float caneShadowAlpha;\n" +
    shader.fragmentShader.replace("#include <alphatest_fragment>", "diffuseColor.a *= caneShadowAlpha;\n#include <alphatest_fragment>");
};

/** Adjacent draws share buffers and one Three draw call per material run. */
export class CaneBatch extends Mesh<BufferGeometry, Material[]> {
  private readonly layout: Layout[] = [];
  private vertexCapacity = 0;
  private indexCapacity = 0;

  constructor(private readonly asset: CaneAsset) {
    super(new BufferGeometry(), []);
    this.matrixAutoUpdate = false;
    // Three allocates a separate depth/distance material for each alpha-tested atlas material.
    this.onBeforeShadow = (_renderer, _scene, _camera, _light, _geometry, depth) => { depth.onBeforeCompile = shadowAlpha; };
  }

  apply(draws: readonly Draw[], start: number, end: number): void {
    let nv = 0, ni = 0;
    for (let i = start; i < end; i++) { nv += draws[i]!.vertexCount; ni += draws[i]!.indexCount; }
    this.visible = ni > 0;
    if (!ni) { this.geometry.setDrawRange(0, 0); return; }
    if (nv > this.vertexCapacity || ni > this.indexCapacity) this.allocate(nv, ni);
    const g = this.geometry, groups = g.groups;
    const position = g.getAttribute("position") as BufferAttribute, uv = g.getAttribute("uv") as BufferAttribute;
    const light = g.getAttribute("caneLight") as BufferAttribute, dark = g.getAttribute("caneDark") as BufferAttribute;
    const indices = g.index!, xy = position.array;
    let v = 0, n = 0, runs = 0, lastKey = -1, colorsChanged = false, uvChanged = false, indicesChanged = false;
    let xmin = Infinity, ymin = Infinity, xmax = -Infinity, ymax = -Infinity;
    for (let i = start; i < end; i++) {
      const d = draws[i]!, key = d.texture * 4 + d.blend;
      if (key !== lastKey) {
        if (!groups[runs]) g.addGroup(n, 0, runs);
        groups[runs]!.start = n; groups[runs]!.count = 0;
        this.material[runs++] = this.asset.material(d.texture, d.blend);
        lastKey = key;
      }
      groups[runs - 1]!.count += d.indexCount;
      const r = this.layout[i - start] ??= {offset: -1, vertices: 0, indexOffset: -1, indices: null, uvs: null, tint: new Float32Array(8)};
      const moved = r.offset !== v || r.vertices !== d.vertexCount;
      const vertices = d.vertices;
      for (let p = 0, j = v * 3; p < d.vertexCount * 2; p += 2, j += 3) {
        const x = vertices[p]!, y = vertices[p + 1]!;
        xy[j] = x; xy[j + 1] = y;
        if (x < xmin) xmin = x; if (y < ymin) ymin = y;
        if (x > xmax) xmax = x; if (y > ymax) ymax = y;
      }
      if (moved || r.indexOffset !== n || r.indices !== d.indices || d.clipped) {
        for (let j = 0; j < d.indexCount; j++) indices.array[n + j] = v + d.indices[j]!;
        indicesChanged = true; r.indices = d.clipped ? null : d.indices;
      }
      if (moved || r.uvs !== d.uvs || d.clipped) {
        uv.array.set(d.uvs.length === d.vertexCount * 2 ? d.uvs : d.uvs.subarray(0, d.vertexCount * 2), v * 2);
        uvChanged = true; r.uvs = d.clipped ? null : d.uvs;
      }
      let recolor = moved;
      for (let c = 0; c < 4 && !recolor; c++) recolor = r.tint[c] !== d.light[c] || r.tint[c + 4] !== d.dark[c];
      if (recolor) {
        r.tint.set(d.light); r.tint.set(d.dark, 4);
        for (let c = 0; c < 4; c++) {
          const linear = c < 3 && this.asset.blendSpace === "linear";
          const l = linear ? toLinear(d.light[c]!) : d.light[c]!;
          const b = linear ? toLinear(d.dark[c]!) : d.dark[c]!;
          for (let j = v * 4 + c, stop = (v + d.vertexCount) * 4; j < stop; j += 4) {
            light.array[j] = l; dark.array[j] = b;
          }
        }
        colorsChanged = true;
      }
      r.offset = v; r.vertices = d.vertexCount; r.indexOffset = n;
      v += d.vertexCount; n += d.indexCount;
    }
    this.layout.length = end - start;
    groups.length = this.material.length = runs;
    g.setDrawRange(0, ni);
    g.boundingBox!.min.set(xmin, ymin, 0); g.boundingBox!.max.set(xmax, ymax, 0);
    g.boundingBox!.getBoundingSphere(g.boundingSphere!);
    upload(position, nv);
    if (indicesChanged) upload(indices, ni);
    if (uvChanged) upload(uv, nv);
    if (colorsChanged) { upload(light, nv); upload(dark, nv); }
  }

  private allocate(nv: number, ni: number): void {
    this.vertexCapacity = Math.max(nv, this.vertexCapacity * 2);
    this.indexCapacity = Math.max(ni, this.indexCapacity * 2);
    this.geometry.dispose();
    const g = this.geometry = new BufferGeometry(), v = this.vertexCapacity;
    g.setIndex(attribute(new Uint32Array(this.indexCapacity), 1));
    g.setAttribute("position", attribute(new Float32Array(v * 3), 3));
    g.setAttribute("uv", attribute(new Float32Array(v * 2), 2));
    g.setAttribute("caneLight", attribute(new Float32Array(v * 4), 4));
    g.setAttribute("caneDark", attribute(new Float32Array(v * 4), 4));
    const normals = new Float32Array(v * 3);
    for (let j = 2; j < normals.length; j += 3) normals[j] = 1;
    g.setAttribute("normal", new BufferAttribute(normals, 3));
    g.boundingBox = new Box3(); g.boundingSphere = new Sphere();
    this.layout.length = 0;
  }
}
