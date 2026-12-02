import { ClippingBoundary, type Skeleton } from "@cane-runtime/core-v2";
import { DataTexture, FloatType, Group, Material, Matrix4, Object3D, RGFormat, ShaderMaterial } from "three";

export interface SlotOptions { before?: boolean; followAttachment?: boolean; clip?: boolean }
type Drawable = Object3D & {material: Material | Material[]};
interface Mounted { original: Material | Material[]; mounted: Material | Material[] }

const maskFragment = `
uniform highp sampler2D caneBoundary;
uniform int caneEdges;
uniform highp vec2 canePageSize;
vec2 canePoint(int i) {
  float j = float(i);
  vec2 uv = (vec2(mod(j, canePageSize.x), floor(j / canePageSize.x)) + 0.5) / canePageSize;
  #if __VERSION__ >= 300
    return texture(caneBoundary, uv).rg;
  #else
    return texture2D(caneBoundary, uv).rg;
  #endif
}
bool caneCovers() {
  int n = abs(caneEdges);
  if (n == 0) return true;
  vec2 a = canePoint(n - 1);
  bool inside = false;
  for (int i = 0; i < n; ++i) {
    vec2 b = canePoint(i);
    if ((a.y > caneSlotXY.y) != (b.y > caneSlotXY.y) &&
        caneSlotXY.x < (b.x-a.x)*(caneSlotXY.y-a.y)/(b.y-a.y)+a.x) inside = !inside;
    a = b;
  }
  return inside == (caneEdges > 0);
}`;

function wrapped(source: string, direction: "in" | "out", header: string, body: string): string {
  return "precision highp float; precision highp int;\n#if __VERSION__ >= 300\n" + direction + " highp vec2 caneSlotXY;\n#else\nvarying highp vec2 caneSlotXY;\n#endif\n" +
    header + "\n#define main caneOriginalMain\n" + source + "\n#undef main\nvoid main() {" + body + "}\n";
}

/** Clip game objects in skeleton space. Works with a standard WebGL canvas without a stencil buffer. */
export class SlotMount {
  readonly anchor = new Object3D();
  private readonly clip = new ClippingBoundary();
  private readonly fromClip = {value: new Matrix4()};
  private readonly edges = {value: 0};
  private alpha = 1;
  private readonly pageSize = {value: new Float32Array([1, 1])};
  private readonly polygon = {value: null as DataTexture | null};
  private readonly drawables = new Map<Drawable, Mounted>();
  private readonly orders = new Map<Object3D, number>();
  private readonly seen = new Set<Object3D>();

  constructor(private readonly host: Group, private readonly slot: number, readonly object: Object3D, readonly options: SlotOptions,
    private readonly onRemoved: () => void) {
    this.anchor.matrixAutoUpdate = false;
    host.add(this.anchor); this.anchor.add(object);
    object.addEventListener("removed", onRemoved);
  }

  private material(original: Material): Material {
    const m = original.clone();
    m.transparent = true; m.depthWrite = false;
    const uniforms = original instanceof ShaderMaterial && m instanceof ShaderMaterial ? m.uniforms = {...original.uniforms} : null;
    const opacity = uniforms?.opacity;
    if (opacity) uniforms!.opacity = {value: opacity.value};
    m.onBeforeRender = (renderer, scene, camera, geometry, object, group) => {
      original.onBeforeRender.call(m, renderer, scene, camera, geometry, object, group);
      if (opacity) uniforms!.opacity!.value = opacity.value * this.alpha;
      if (this.edges.value) this.fromClip.value.copy(this.host.matrixWorld).invert().multiply(camera.matrixWorld).multiply(camera.projectionMatrixInverse);
    };
    if (this.options.clip !== false) {
      const key = original.customProgramCacheKey();
      m.customProgramCacheKey = () => key + "/cane-slot";
      m.onBeforeCompile = (shader, renderer) => {
        original.onBeforeCompile.call(m, shader, renderer);
        shader.uniforms.caneFromClip = this.fromClip; shader.uniforms.caneBoundary = this.polygon; shader.uniforms.caneEdges = this.edges;
        shader.uniforms.canePageSize = this.pageSize;
        shader.vertexShader = wrapped(shader.vertexShader, "out", "uniform highp mat4 caneFromClip;",
          "caneOriginalMain(); vec4 p = caneFromClip * gl_Position; caneSlotXY = p.xy / p.w;");
        shader.fragmentShader = wrapped(shader.fragmentShader, "in", maskFragment, "if (!caneCovers()) discard; caneOriginalMain();");
      };
    } else {
      m.onBeforeCompile = original.onBeforeCompile;
      const key = original.customProgramCacheKey();
      m.customProgramCacheKey = () => key;
    }
    return m;
  }

  update(skeleton: Skeleton, order: number, groupOrder: number): void {
    const f = skeleton.frame!, s = this.slot;
    this.anchor.visible = !!f.active[s] && (this.options.followAttachment === false || f.slots[s]!.attachment >= 0);
    if (!this.anchor.visible) return;
    const boundary = this.clip;
    this.edges.value = 0;
    if (this.options.clip !== false && f.clipping(s, this.options.before ?? false, boundary)) {
      if (!boundary.polygonCount && !boundary.inverse) { this.anchor.visible = false; return; }
      if (boundary.polygonCount) {
        const xy = boundary.vertices, n = xy.length / 2, width = Math.min(n, 256), height = Math.ceil(n / width);
        let page = this.polygon.value;
        if (!page || page.image.width !== width || page.image.height !== height) {
          page?.dispose();
          this.pageSize.value[0] = width; this.pageSize.value[1] = height;
          this.polygon.value = page = new DataTexture(new Float32Array(width * height * 2), width, height, RGFormat, FloatType);
        }
        (page.image.data as Float32Array).set(xy);
        page.needsUpdate = true;
        this.edges.value = boundary.inverse ? -n : n;
      }
    }
    const alpha = this.alpha = skeleton.applied[skeleton.data.slotOffset + s * 8 + 4]! * skeleton.tint[3]!;
    this.seen.clear();
    this.object.traverse(child => {
      this.seen.add(child);
      if (!this.orders.has(child)) this.orders.set(child, child.renderOrder);
      child.renderOrder = child instanceof Group ? groupOrder : order;
      if (!("material" in child)) return;
      const mesh = child as Drawable;
      let record = this.drawables.get(mesh);
      if (record?.mounted !== mesh.material) {
        if (record) this.release(mesh, record);
        const original = mesh.material;
        const mounted = Array.isArray(original) ? original.map(m => this.material(m)) : this.material(original);
        record = {original, mounted}; this.drawables.set(mesh, record); mesh.material = mounted;
      }
      if (Array.isArray(record.mounted)) record.mounted.forEach((m, i) => { m.opacity = (record.original as Material[])[i]!.opacity * alpha; });
      else record.mounted.opacity = (record.original as Material).opacity * alpha;
    });
    for (const [child, previous] of this.orders) if (!this.seen.has(child)) {
      child.renderOrder = previous; this.orders.delete(child);
      const mesh = child as Drawable, record = this.drawables.get(mesh);
      if (record) { this.release(mesh, record); this.drawables.delete(mesh); }
    }
  }

  private release(mesh: Drawable, r: Mounted): void {
    if (mesh.material === r.mounted) mesh.material = r.original;
    if (Array.isArray(r.mounted)) r.mounted.forEach(m => m.dispose()); else r.mounted.dispose();
  }

  dispose(): void {
    for (const [mesh, record] of this.drawables) this.release(mesh, record);
    for (const [child, order] of this.orders) child.renderOrder = order;
    this.object.removeEventListener("removed", this.onRemoved);
    this.polygon.value?.dispose(); this.anchor.remove(this.object); this.anchor.removeFromParent();
  }
}
