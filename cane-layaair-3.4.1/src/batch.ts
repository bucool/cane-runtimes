import type { Draw, SkinningBindings } from "@cane-runtime/core";
import { vertexDeclaration } from "./shader.js";

/** Storage grows with topology; ordinary frames upload only the used vertex range. */
export class Batch {
  mesh: Laya.Mesh2D | null = null;
  readonly element = Laya.LayaGL.render2DRenderPassFactory.createRenderElement2D();
  material: Laya.Material | null = null;
  private readonly rectangle = new Laya.Rectangle();
  private boundsDirty = true;
  private vertexCount = 0;
  private capacity = 0;
  influences = 0;
  first = 0;
  end = 0;
  private vertices = new Float32Array(0);
  private attributes = new Float32Array(0);
  private indices = new Uint32Array(0);
  private readonly topology: Uint32Array[] = [];
  private readonly sizes: number[] = [];
  private readonly uvs: Float32Array[] = [];
  private readonly colors: number[] = [];
  private indexCount = 0;
  private readonly bindings: (SkinningBindings | undefined)[] = [];
  private readonly placements: number[] = [];
  private draws: readonly Draw[] = [];

  update(draws: readonly Draw[], first: number, end: number, skinned = false): void {
    this.first = first; this.end = end;
    this.draws = draws;
    if (skinned && this.influences && this.topology.length === end - first) {
      let unchanged = true;
      for (let i = first; i < end; i++) {
        const draw = draws[i]!, t = i - first;
        if (this.bindings[t] !== draw.skinning!.bindings || this.topology[t] !== draw.indices ||
          this.sizes[t] !== draw.vertexCount || !this.sameAttributes(draw,t,true)) { unchanged = false; break; }
      }
      if (unchanged) { this.boundsDirty = true; return; }
    }
    let vertices = 0, indices = 0, dirty = this.topology.length !== end - first;
    let influences = 0;
    for (let i = first; i < end; i++) {
      vertices += draws[i]!.vertexCount; indices += draws[i]!.indexCount;
      if (skinned) influences = Math.max(influences,draws[i]!.skinning!.bindings.influences);
    }
    const stride = influences ? influences * 4 : 2, attributes = influences ? 12 : 10;
    let moved = false, attributeFirst = vertices, attributeEnd = 0;
    let bindingFirst = vertices, bindingEnd = 0;
    if (!this.mesh || influences !== this.influences || vertices > this.capacity || indices > this.indices.length) {
      if (vertices > this.capacity) this.capacity = Math.max(vertices,this.capacity * 2,4);
      this.vertices = new Float32Array(this.capacity * stride);
      this.attributes = new Float32Array(this.capacity * attributes);
      this.indices = new Uint32Array(Math.max(indices, indices > this.indices.length ? this.indices.length * 2 : this.indices.length, 6));
      const bones = influences ? draws[first]!.skinning!.frame.world.length / 6 : 0;
      const mesh = Laya.Mesh2D.createMesh2DByPrimitive([this.vertices, this.attributes], vertexDeclaration(influences,bones), this.indices,
        Laya.IndexFormat.UInt32, [{ start: 0, length: indices }]);
      this.element.geometry = mesh.getSubMesh(0);
      this.mesh?.destroy(); this.mesh = mesh;
      dirty = moved = true;
    }
    this.influences = influences;
    let base = 0, cursor = 0;
    const buffer = this.vertices;
    for (let i = first; i < end; i++) {
      const draw = draws[i]!, t = i - first, light = draw.light, dark = draw.dark;
      if (this.sizes[t] !== draw.vertexCount) moved = true;
      if (draw.clipped || moved || this.topology[t] !== draw.indices) dirty = true;
      const color = t * 8;
      const attributesChanged = moved || draw.clipped || !this.sameAttributes(draw,t,!!influences);
      this.topology[t] = draw.indices; this.sizes[t] = draw.vertexCount;
      if (influences) {
        const skin = draw.skinning!, bindings = skin.bindings;
        if (moved || this.bindings[t] !== bindings) {
          buffer.fill(0,base * stride,(base + draw.vertexCount) * stride);
          for (let v = 0; v < draw.vertexCount; v++) for (let c = 0; c < bindings.influences * 4; c++)
            buffer[(base + v) * stride + c] = bindings.vertices[v * bindings.influences * 4 + c]!;
          this.bindings[t] = bindings; bindingFirst = Math.min(bindingFirst,base); bindingEnd = base + draw.vertexCount;
        }
        this.placements[t * 2] = skin.placement[0]!; this.placements[t * 2 + 1] = skin.placement[1]!;
      } else {
        const positions = draw.vertices;
        if (positions.length === draw.vertexCount * 2) buffer.set(positions,base * 2);
        else for (let v = 0; v < draw.vertexCount * 2; v++) buffer[base * 2 + v] = positions[v]!;
      }
      if (attributesChanged) {
        const a = this.attributes;
        for (let v = 0, p = base * attributes; v < draw.vertexCount; v++, p += attributes) {
          a[p] = draw.uvs[v * 2]!; a[p + 1] = draw.uvs[v * 2 + 1]!;
          a[p + 2] = light[0]!; a[p + 3] = light[1]!; a[p + 4] = light[2]!; a[p + 5] = light[3]!;
          a[p + 6] = dark[0]!; a[p + 7] = dark[1]!; a[p + 8] = dark[2]!; a[p + 9] = dark[3]!;
          if (influences) { a[p + 10] = draw.skinning!.placement[0]!; a[p + 11] = draw.skinning!.placement[1]!; }
        }
        attributeFirst = Math.min(attributeFirst, base); attributeEnd = base + draw.vertexCount;
        this.uvs[t] = draw.uvs;
        for (let c = 0; c < 4; c++) { this.colors[color + c] = light[c]!; this.colors[color + 4 + c] = dark[c]!; }
      }
      // A changed span also changes the following index bases.
      if (dirty) for (let j = 0; j < draw.indexCount; j++) this.indices[cursor + j] = base + draw.indices[j]!;
      base += draw.vertexCount; cursor += draw.indexCount;
    }
    this.topology.length = this.sizes.length = this.uvs.length = end - first;
    this.colors.length = (end - first) * 8;
    this.bindings.length = end - first; this.placements.length = (end - first) * 2;
    this.vertexCount = vertices; this.boundsDirty = true;
    const mesh = this.mesh!;
    if (!influences) mesh.vertexBuffers[0]!.setData(buffer.buffer, 0, 0, vertices * 8);
    else if (bindingEnd > bindingFirst) mesh.vertexBuffers[0]!.setData(buffer.buffer,
      bindingFirst * stride * 4,bindingFirst * stride * 4,(bindingEnd - bindingFirst) * stride * 4);
    if (attributeEnd > attributeFirst) mesh.vertexBuffers[1]!.setData(this.attributes.buffer,
      attributeFirst * attributes * 4, attributeFirst * attributes * 4, (attributeEnd - attributeFirst) * attributes * 4);
    if (dirty) mesh.indexBuffer.setData(this.indices.buffer, 0, 0, indices * 4);
    if (this.indexCount !== indices || dirty) {
      const geometry = mesh.getSubMesh(0);
      geometry.clearRenderParams(); geometry.setDrawElemenParams(indices, 0);
      this.indexCount = indices;
    }
  }

  private sameAttributes(draw: Draw, index: number, skinned: boolean): boolean {
    if (this.uvs[index] !== draw.uvs || skinned && (this.placements[index * 2] !== draw.skinning!.placement[0] ||
      this.placements[index * 2 + 1] !== draw.skinning!.placement[1])) return false;
    const color = index * 8;
    for (let c = 0; c < 4; c++) if (this.colors[color + c] !== draw.light[c] || this.colors[color + 4 + c] !== draw.dark[c]) return false;
    return true;
  }

  /** Laya asks for bounds for hit testing, masks and layout, not every ordinary draw. */
  get bounds(): Laya.Rectangle {
    if (this.boundsDirty) {
      let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
      if (this.influences) for (let d = this.first; d < this.end; d++) {
        const draw = this.draws[d]!, positions = draw.vertices;
        for (let i = 0; i < draw.vertexCount * 2; i += 2) {
          minX = Math.min(minX,positions[i]!); maxX = Math.max(maxX,positions[i]!);
          minY = Math.min(minY,positions[i + 1]!); maxY = Math.max(maxY,positions[i + 1]!);
        }
      } else for (let i = 0; i < this.vertexCount * 2; i += 2) {
          minX = Math.min(minX,this.vertices[i]!); maxX = Math.max(maxX,this.vertices[i]!);
          minY = Math.min(minY,this.vertices[i + 1]!); maxY = Math.max(maxY,this.vertices[i + 1]!);
        }
      if (this.vertexCount) this.rectangle.setTo(minX, -maxY, maxX - minX, maxY - minY);
      else this.rectangle.setTo(0, 0, 0, 0);
      this.boundsDirty = false;
    }
    return this.rectangle;
  }

  setMaterial(material: Laya.Material): void {
    if (this.material === material) return;
    this.material?.ownerElements.delete(this.element);
    this.material = material;
    material._setOwner2DElement(this.element);
    this.element.materialShaderData = material.shaderData;
    this.element.subShader = material.shader.getSubShaderAt(0);
  }

  destroy(): void {
    this.material?.ownerElements.delete(this.element);
    this.element.destroy(); this.mesh?.destroy();
  }
}
