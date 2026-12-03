function cross(ax: number, ay: number, bx: number, by: number, cx: number, cy: number): number {
  return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
}

export class MeshBuffer {
  vertices = new Float32Array(0);
  uvs = new Float32Array(0);
  indices = new Uint32Array(0);
  vertexCount = 0;
  indexCount = 0;

  reserve(vertices: number, indices: number): void {
    if (vertices * 2 > this.vertices.length) {
      const size = Math.max(vertices * 2, this.vertices.length * 2, 32);
      const positions = new Float32Array(size), uvs = new Float32Array(size);
      positions.set(this.vertices); uvs.set(this.uvs); this.vertices = positions; this.uvs = uvs;
    }
    if (indices > this.indices.length) {
      const values = new Uint32Array(Math.max(indices, this.indices.length * 2, 24));
      values.set(this.indices); this.indices = values;
    }
  }
}

/** Concave simple polygons are partitioned into disjoint triangles. Convex clips use
 * their original boundary. All triangle/edge scratch storage is reused. */
export class Clipper {
  active = false;
  endSlot = -1;
  private polygon: ArrayLike<number> = [];
  private orientation = 1;
  private convex = true;
  private inverse = false;
  private readonly remaining: number[] = [];
  private readonly triangles: number[] = [];
  private a: number[] = [];
  private b: number[] = [];
  private readonly outside: number[] = [];
  private readonly hullOrder: number[] = [];
  private readonly hullPoints: number[] = [];

  get boundary(): ArrayLike<number> { return this.polygon; }
  get polygonCount(): number { return this.convex ? 1 : this.triangles.length / 3; }

  start(polygon: ArrayLike<number>, endSlot: number, forceConvex = false, inverse = false): void {
    if (this.active) return;
    this.active = true; this.endSlot = endSlot; this.inverse = inverse;
    if (forceConvex || inverse) polygon = this.hull(polygon);
    this.polygon = polygon;
    this.triangles.length = this.remaining.length = 0; this.convex = false;
    const count = polygon.length / 2;
    if (count < 3) return;
    let area = 0;
    for (let i = 1; i + 1 < count; i++) area += cross(polygon[0]!,polygon[1]!,polygon[i*2]!,polygon[i*2+1]!,polygon[i*2+2]!,polygon[i*2+3]!);
    if (area === 0) return;
    this.orientation = area > 0 ? 1 : -1; this.convex = true;
    for (let i = 0; i < count; i++) {
      const p = (i+count-1)%count, n = (i+1)%count;
      if (this.turn(p,i,n) < 0) this.convex = false;
      this.remaining.push(i);
    }
    if (this.convex) return;
    const points = this.remaining;
    while (points.length > 2) {
      let found = false;
      for (let i = 0; i < points.length; i++) {
        const a = points[(i+points.length-1)%points.length]!, b = points[i]!, c = points[(i+1)%points.length]!;
        const turn = this.turn(a,b,c);
        if (turn < 0) continue;
        let occupied = false;
        if (turn > 0) for (const p of points) {
          if (p !== a && p !== b && p !== c && this.turn(a,b,p) >= 0 && this.turn(b,c,p) >= 0 && this.turn(c,a,p) >= 0) {occupied=true;break;}
        }
        if (occupied) continue;
        if (turn > 0) this.triangles.push(a,b,c);
        for (let j = i; j + 1 < points.length; j++) points[j] = points[j+1]!;
        points.length--; found = true; break;
      }
      if (!found) break; // A collapsed or self-intersecting remainder has no valid ear.
    }
  }

  private hull(points: ArrayLike<number>): number[] {
    const order=this.remaining,hull=this.hullOrder;order.length=hull.length=0;
    for(let i=0;i<points.length/2;i++)order.push(i);
    order.sort((a,b)=>points[a*2]!-points[b*2]!||points[a*2+1]!-points[b*2+1]!);
    for(let pass=0;pass<2;pass++) {
      const start=hull.length;
      for(let i=0;i<order.length;i++) {
        const c=order[pass?order.length-i-1:i]!;
        while(hull.length>=start+2) {
          const a=hull[hull.length-2]!,b=hull[hull.length-1]!;
          if(cross(points[a*2]!,points[a*2+1]!,points[b*2]!,points[b*2+1]!,points[c*2]!,points[c*2+1]!)>0)break;
          hull.pop();
        }
        hull.push(c);
      }
      if(hull.length>start)hull.pop();
    }
    this.hullPoints.length=0;for(const i of hull)this.hullPoints.push(points[i*2]!,points[i*2+1]!);
    return this.hullPoints;
  }

  private turn(a: number, b: number, c: number): number {
    const p = this.polygon;
    return cross(p[a*2]!,p[a*2+1]!,p[b*2]!,p[b*2+1]!,p[c*2]!,p[c*2+1]!) * this.orientation;
  }

  finish(slot: number): void { if (slot === this.endSlot) this.active = false; }

  clip(vertices: Float32Array, uvs: Float32Array, indices: Uint32Array, out: MeshBuffer): void {
    out.vertexCount = out.indexCount = 0;
    const pieces = this.inverse || this.convex ? 1 : this.triangles.length / 3, p = this.polygon;
    for (let t = 0; t < indices.length; t += 3) for (let piece = 0; piece < pieces; piece++) {
      this.a.length = 0;
      for (let i = 0; i < 3; i++) {const v=indices[t+i]!*2;this.a.push(vertices[v]!,vertices[v+1]!,uvs[v]!,uvs[v+1]!);}
      if(this.inverse&&!this.convex) {this.append(out,this.a);continue;}
      const edges = this.convex ? p.length / 2 : 3;
      for (let edge = 0; edge < edges && this.a.length; edge++) {
        const ia = this.convex ? edge : this.triangles[piece*3+edge]!;
        const ib = this.convex ? (edge+1)%edges : this.triangles[piece*3+(edge+1)%3]!;
        const ax=p[ia*2]!,ay=p[ia*2+1]!,bx=p[ib*2]!,by=p[ib*2+1]!;
        const input=this.a,output=this.b;output.length=0;
        this.outside.length=0;
        let previous=input.length-4, distance=cross(ax,ay,bx,by,input[previous]!,input[previous+1]!)*this.orientation;
        for (let current=0;current<input.length;current+=4) {
          const next=cross(ax,ay,bx,by,input[current]!,input[current+1]!)*this.orientation;
          if ((distance>=0)!==(next>=0)) {
            const alpha=distance/(distance-next);
            for(let k=0;k<4;k++) {
              const value=input[previous+k]!+(input[current+k]!-input[previous+k]!)*alpha;
              output.push(value);if(this.inverse)this.outside.push(value);
            }
          }
          if(next>=0)output.push(input[current]!,input[current+1]!,input[current+2]!,input[current+3]!);
          else if(this.inverse)this.outside.push(input[current]!,input[current+1]!,input[current+2]!,input[current+3]!);
          previous=current;distance=next;
        }
        if(this.inverse)this.append(out,this.outside);
        this.a=output;this.b=input;
      }
      if(!this.inverse)this.append(out,this.a);
    }
  }

  private append(out: MeshBuffer, polygon: number[]): void {
      const count=polygon.length/4,base=out.vertexCount;
      if(count<3)return;
      out.reserve(base+count,out.indexCount+(count-2)*3);
      for(let i=0;i<count;i++) {
        out.vertices[(base+i)*2]=polygon[i*4]!;out.vertices[(base+i)*2+1]=polygon[i*4+1]!;
        out.uvs[(base+i)*2]=polygon[i*4+2]!;out.uvs[(base+i)*2+1]=polygon[i*4+3]!;
      }
      out.vertexCount+=count;
      for(let i=1;i+1<count;i++) {
        if(cross(polygon[0]!,polygon[1]!,polygon[i*4]!,polygon[i*4+1]!,polygon[i*4+4]!,polygon[i*4+5]!)===0)continue;
        out.indices[out.indexCount++]=base;out.indices[out.indexCount++]=base+i;out.indices[out.indexCount++]=base+i+1;
      }
  }
}
