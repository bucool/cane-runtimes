import { DEG, RAD, wrapAngle } from "./math.js";
import type { Skeleton } from "./skeleton.js";
import type { PathAttachment } from "./attachments.js";

export enum PathPosition { Fixed, Percent }
export enum PathSpacing { Length, Fixed, Percent, Proportional }
export enum PathRotate { Tangent, Chain, ChainScale }
export interface Path {
  kind: "path"; name: string; slot: number; bones: readonly number[];
  positionMode?: PathPosition; spacingMode?: PathSpacing; rotateMode?: PathRotate;
  position?: number; spacing?: number; mixRotate?: number; mixX?: number; mixY?: number; offsetRotation?: number;
}

const STEPS = 16;
export class PathState {
  world = new Float64Array(0);
  private coefficients = new Float64Array(0);
  private arcs = new Float64Array(0);
  private lengths = new Float64Array(0);
  /** Position and tangent vector. Angles are only needed for partial rotation or queries. */
  readonly targets: Float64Array;
  private queried: Float64Array | null = null;
  private readonly querySample = new Float64Array(4);
  pointCount = 0;
  readonly spaces: Float64Array;
  private constant = true;
  closed = false;
  total = 0;

  constructor(bones: number) { this.targets = new Float64Array((bones + 1) * 4); this.spaces = new Float64Array(bones); }

  points(): Float64Array {
    const out=this.queried??=new Float64Array(this.targets.length/4*3);
    for(let i=0;i<this.pointCount;i++) {
      const p=i*4,q=i*3;
      out[q]=this.targets[p]!;out[q+1]=this.targets[p+1]!;
      out[q+2]=Math.atan2(this.targets[p+3]!,this.targets[p+2]!);
    }
    return out.subarray(0,this.pointCount*3);
  }

  samplePoint(distance:number,out:Float64Array):void {
    this.sample(distance,this.querySample,0);
    out[0]=this.querySample[0]!;out[1]=this.querySample[1]!;
    out[2]=Math.atan2(this.querySample[3]!,this.querySample[2]!);
  }

  compile(path: PathAttachment): void {
    const p = this.world, count = Math.floor((p.length / 2 - (path.closed ? 0 : 1)) / 3);
    if (this.coefficients.length !== count * 8) {
      this.coefficients = new Float64Array(count * 8); this.arcs = new Float64Array(count * (STEPS + 1));
      this.lengths = new Float64Array(count + 1);
    }
    this.constant = path.constantSpeed !== false || !path.lengths;
    this.closed = path.closed ?? false; this.total = 0; this.lengths[0] = 0;
    for (let curve = 0; curve < count; curve++) {
      const first = curve * 6, end = (first + 6) % p.length, c = curve * 8;
      for (let axis = 0; axis < 2; axis++) {
        const a=p[first+axis]!,b=p[first+2+axis]!,d=p[first+4+axis]!,e=p[end+axis]!,o=c+axis*4;
        this.coefficients[o]=a;this.coefficients[o+1]=3*(b-a);this.coefficients[o+2]=3*(d-2*b+a);this.coefficients[o+3]=e-3*d+3*b-a;
      }
      if (this.constant) {
        const k=this.coefficients,h=1/STEPS;
        let dx=k[c+1]!*h+k[c+2]!*h*h+k[c+3]!*h*h*h,dy=k[c+5]!*h+k[c+6]!*h*h+k[c+7]!*h*h*h;
        let ddx=2*k[c+2]!*h*h+6*k[c+3]!*h*h*h,ddy=2*k[c+6]!*h*h+6*k[c+7]!*h*h*h;
        const dddx=6*k[c+3]!*h*h*h,dddy=6*k[c+7]!*h*h*h,a=curve*(STEPS+1);
        this.arcs[a]=0;
        for(let step=1;step<=STEPS;step++) {
          this.arcs[a+step]=this.arcs[a+step-1]!+Math.hypot(dx,dy);
          dx+=ddx;dy+=ddy;ddx+=dddx;ddy+=dddy;
        }
        this.total+=this.arcs[a+STEPS]!;
      } else this.total=path.lengths![curve]!;
      this.lengths[curve+1]=this.total;
    }
  }

  sample(distance: number, out: Float64Array, offset: number): void {
    const count=this.lengths.length-1;
    if(count<=0) {out[offset]=out[offset+1]=out[offset+3]=0;out[offset+2]=1;return;}
    if(this.closed&&this.total>0)distance=((distance%this.total)+this.total)%this.total;
    let curve=0,t=0,extension=0;
    if(distance<0)extension=distance;
    else if(distance>this.total) {curve=count-1;t=1;extension=distance-this.total;}
    else {
      while(curve+1<count&&distance>this.lengths[curve+1]!)curve++;
      const local=distance-this.lengths[curve]!,length=this.lengths[curve+1]!-this.lengths[curve]!;
      if(this.constant) {
        const a=curve*(STEPS+1);let step=0;
        while(step+1<STEPS&&local>this.arcs[a+step+1]!)step++;
        const span=this.arcs[a+step+1]!-this.arcs[a+step]!;
        t=(step+(span===0?0:(local-this.arcs[a+step]!)/span))/STEPS;
      } else t=length===0?0:local/length;
    }
    const k=this.coefficients,c=curve*8;
    const x=((k[c+3]!*t+k[c+2]!)*t+k[c+1]!)*t+k[c]!;
    const y=((k[c+7]!*t+k[c+6]!)*t+k[c+5]!)*t+k[c+4]!;
    let dx=(3*k[c+3]!*t+2*k[c+2]!)*t+k[c+1]!,dy=(3*k[c+7]!*t+2*k[c+6]!)*t+k[c+5]!;
    if(dx===0&&dy===0) {
      const direction=t===1?-1:1;dx=(2*k[c+2]!+6*k[c+3]!*t)*direction;dy=(2*k[c+6]!+6*k[c+7]!*t)*direction;
      if(dx===0&&dy===0) {dx=k[c+3]!;dy=k[c+7]!;}
    }
    if(dx===0&&dy===0)dx=1;
    out[offset]=x;out[offset+1]=y;out[offset+2]=dx;out[offset+3]=dy;
    if(extension!==0) {const scale=extension/Math.hypot(dx,dy);out[offset]=x+dx*scale;out[offset+1]=y+dy*scale;}
  }
}

export function solvePath(s: Skeleton, c: Path, offset: number, state: PathState): void {
  state.pointCount = 0;
  const pose=s.working,m=s.world,frame=s.frame;
  const mixRotate=pose[offset+2]!,mixX=pose[offset+3]!,mixY=pose[offset+4]!;
  if(!frame||mixRotate===0&&mixX===0&&mixY===0)return;
  const path=frame.resolve(c.slot,pose[s.data.slotOffset+c.slot*8]!);
  if(path?.kind!=="path")return;
  const slot=frame.data.slots[c.slot]!,geometry=path.geometry;
  if(state.world.length!==geometry.vertexCount*2)state.world=new Float64Array(geometry.vertexCount*2);
  const deform=frame.slots[c.slot]!.deform;
  geometry.writeWorld(m,slot.bone,deform.length?deform:null,state.world);state.compile(path);
  const spacing=pose[offset+1]!,spacingMode=c.spacingMode??PathSpacing.Length,rotateMode=c.rotateMode??PathRotate.Tangent;
  const spaces=c.bones.length-(rotateMode===PathRotate.Tangent?1:0);
  let sum=0;
  for(let i=0;i<spaces;i++) {
    if(spacingMode===PathSpacing.Percent) {state.spaces[i]=spacing*state.total;continue;}
    const bone=c.bones[i]!,w=bone*6,scale=Math.hypot(m[w]!,m[w+1]!),length=s.data.lengths[bone]!*scale;
    const space=spacingMode===PathSpacing.Proportional?length:
      s.data.lengths[bone]===0?spacing:spacingMode===PathSpacing.Length?Math.max(0,s.data.lengths[bone]!+spacing)*scale:spacing*scale;
    state.spaces[i]=space;sum+=space;
  }
  if(spacingMode===PathSpacing.Proportional) for(let i=0;i<spaces;i++)
    state.spaces[i]=spacing*state.total*(sum===0?1/spaces:state.spaces[i]!/sum);
  let distance=pose[offset]!*(c.positionMode===PathPosition.Percent?state.total:1);
  for(let i=0;i<=spaces;i++) {state.sample(distance,state.targets,i*4);if(i<spaces)distance+=state.spaces[i]!;}
  state.pointCount = spaces + 1;
  const source=slot.bone*6,rotation=(c.offsetRotation??0)*DEG*(m[source]!*m[source+3]!-m[source+1]!*m[source+2]!<0?-1:1);
  for(let i=0;i<c.bones.length;i++) {
    const bone=c.bones[i]!,w=bone*6,p=i*4,x=state.targets[p]!,y=state.targets[p+1]!;
    const dx=state.targets[p+4]!-x,dy=state.targets[p+5]!-y;
    m[w+4]=m[w+4]!+(x-m[w+4]!)*mixX;m[w+5]=m[w+5]!+(y-m[w+5]!)*mixY;
    if(rotateMode===PathRotate.ChainScale) {
      const length=s.data.lengths[bone]!*Math.hypot(m[w]!,m[w+1]!);
      if(length!==0) {const scale=1+(Math.hypot(dx,dy)/length-1)*mixRotate;m[w]=m[w]!*scale;m[w+1]=m[w+1]!*scale;}
    }
    let cosine:number,sine:number,turn=0;
    const tangent=rotateMode===PathRotate.Tangent?p:state.spaces[i]===0?p+4:-1;
    const tx=tangent<0?dx:state.targets[tangent+2]!,ty=tangent<0?dy:state.targets[tangent+3]!;
    const direct=mixRotate===1&&rotation===0;
    const a=m[w]!,b=m[w+1]!,norm=direct?Math.sqrt((a*a+b*b)*(tx*tx+ty*ty)):0;
    if(norm>0&&norm<Infinity) {
      // Full following aligns axes directly; no angle extraction and reconstruction.
      cosine=(a*tx+b*ty)/norm;sine=(a*ty-b*tx)/norm;
    } else {
      const target=Math.atan2(ty,tx);
      turn=wrapAngle((target+rotation-Math.atan2(m[w+1]!,m[w]!))*RAD)*DEG;
      cosine=Math.cos(turn);sine=Math.sin(turn);
    }
    if(rotateMode===PathRotate.Chain&&rotation===0) {
      const length=s.data.lengths[bone]!;
      state.targets[p+4]=state.targets[p+4]!+(length*(m[w]!*cosine-m[w+1]!*sine)-dx)*mixRotate;
      state.targets[p+5]=state.targets[p+5]!+(length*(m[w]!*sine+m[w+1]!*cosine)-dy)*mixRotate;
    }
    if(mixRotate!==1) {cosine=Math.cos(turn*mixRotate);sine=Math.sin(turn*mixRotate);}
    for(let column=0;column<4;column+=2) {const a=m[w+column]!,b=m[w+column+1]!;m[w+column]=a*cosine-b*sine;m[w+column+1]=a*sine+b*cosine;}
  }
  for(const bone of c.bones)s.invalidateLocal(bone);
}
