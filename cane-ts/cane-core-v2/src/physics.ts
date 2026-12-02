import { DEG, RAD, wrapAngle } from "./math.js";
import type { Skeleton } from "./skeleton.js";

export enum PhysicsMode { None, Reset, Update, Pose }
/** -1 resets all active physics constraints. */
export interface PhysicsResetKey {time:number;constraint:number}
export interface Physics {
  kind: "physics"; name: string; bone: number;
  x?: number; y?: number; rotate?: number; shearX?: number; scaleX?: number; scaleY?: 0 | 1 | 2;
  step?: number; limit?: number;
  inertia?: number; strength?: number; damping?: number; massInverse?: number; wind?: number; gravity?: number; mix?: number;
}

/** Four springs: world X/Y, angle in radians, and relative X scale. */
export class PhysicsState {
  readonly offset = new Float64Array(4);
  readonly velocity = new Float64Array(4);
  readonly lag = new Float64Array(4);
  /** Raw origin, rendered origin, rendered tip. */
  readonly previous = new Float64Array(6);
  remaining = 0;
  initialized = false;

  reset(): void { this.offset.fill(0); this.velocity.fill(0); this.lag.fill(0); this.remaining=0; this.initialized=false; }
  translate(x: number, y: number): void {
    for(let i=0;i<6;i+=2) {this.previous[i]=this.previous[i]!-x;this.previous[i+1]=this.previous[i+1]!-y;}
  }
  rotate(x: number, y: number, degrees: number): void {
    const cosine=Math.cos(-degrees*DEG),sine=Math.sin(-degrees*DEG);
    for(let i=0;i<6;i+=2) {
      const dx=this.previous[i]!-x,dy=this.previous[i+1]!-y;
      this.previous[i]=x+dx*cosine-dy*sine;this.previous[i+1]=y+dx*sine+dy*cosine;
    }
  }
}

export function solvePhysics(s: Skeleton, c: Physics, offset: number, state: PhysicsState, delta: number, mode: PhysicsMode): void {
  if(mode===PhysicsMode.None)return;
  const m=s.world,w=c.bone*6,pose=s.working,length=s.data.lengths[c.bone]!;
  const x=m[w+4]!,y=m[w+5]!,tipX=x+m[w]!*length,tipY=y+m[w+1]!*length;
  if(mode===PhysicsMode.Reset||delta<0)state.reset();
  if(!state.initialized) {
    const p=state.previous;p[0]=p[2]=x;p[1]=p[3]=y;p[4]=tipX;p[5]=tipY;state.initialized=true;
  }
  if(mode===PhysicsMode.Reset||delta<0)return;
  const px=c.x??0,py=c.y??0,rotation=c.rotate??0,shear=c.shearX??0,scaleX=c.scaleX??0;
  const q=state.offset,v=state.velocity,h=c.step??1/60,angle=Math.atan2(m[w+1]!,m[w]!);
  const worldLength=length*Math.hypot(m[w]!,m[w+1]!);
  const inertia=pose[offset]!,strength=pose[offset+1]!,mass=pose[offset+3]!,mix=pose[offset+6]!;
  const oldLag=1-state.remaining/h;
  let steps=0,damping=1,fx=0,fy=0,limit=0;
  if(mode===PhysicsMode.Update&&delta>0) {
    limit=(c.limit??5000)*delta;const previous=state.previous;
    const dx=Math.max(-limit*Math.abs(s.scaleX),Math.min(limit*Math.abs(s.scaleX),x-previous[0]!));
    const dy=Math.max(-limit*Math.abs(s.scaleY),Math.min(limit*Math.abs(s.scaleY),y-previous[1]!));
    if(px!==0)q[0]=q[0]!-dx*inertia;
    if(py!==0)q[1]=q[1]!-dy*inertia;
    previous[0]=x;previous[1]=y;
    const time=state.remaining+delta;steps=Math.floor(time/h+1e-10);
    state.remaining=Math.max(0,time-steps*h);
    damping=Math.pow(pose[offset+2]!,60*h);const wind=pose[offset+4]!,gravity=pose[offset+5]!;
    fx=wind*s.wind[0]!+gravity*s.gravity[0]!;fy=wind*s.wind[1]!+gravity*s.gravity[1]!;
    for(let step=0;step<steps;step++) {
      for(let axis=0;axis<2;axis++) {
        if(axis===0?px===0:py===0)continue;
        const force=(axis===0?fx*Math.abs(s.scaleX):fy*Math.abs(s.scaleY))*s.data.referenceScale;
        v[axis]=v[axis]!+(force-strength*q[axis]!)*mass*h;
        state.lag[axis]=v[axis]!*h;q[axis]=q[axis]!+state.lag[axis]!;v[axis]=v[axis]!*damping;
      }
    }
  }
  const lag=1-state.remaining/h;
  m[w+4]=x+(q[0]!-state.lag[0]!*lag)*px*mix;m[w+5]=y+(q[1]!-state.lag[1]!*lag)*py*mix;
  if(mode===PhysicsMode.Update&&delta>0&&worldLength!==0&&(rotation!==0||shear!==0||scaleX!==0)) {
    const p=state.previous,dx=Math.max(-limit*Math.abs(s.scaleX),Math.min(limit*Math.abs(s.scaleX),p[2]!-m[w+4]!));
    const dy=Math.max(-limit*Math.abs(s.scaleY),Math.min(limit*Math.abs(s.scaleY),p[3]!-m[w+5]!));
    const previousTurn=(q[2]!-state.lag[2]!*oldLag)*(rotation+shear)*mix;
    if(rotation!==0||shear!==0) {
      const target=Math.atan2(p[5]!-p[3]!+dy,p[4]!-p[2]!+dx);
      q[2]=q[2]!+wrapAngle((target-angle-previousTurn)*RAD)*DEG*inertia;
    }
    if(scaleX!==0) {
      const a=angle+(q[2]!-state.lag[2]!*oldLag)*(rotation+shear)*mix;
      q[3]=q[3]!+(dx*Math.cos(a)+dy*Math.sin(a))*inertia/worldLength;
    }
    for(let step=0;step<steps;step++) {
      const a=angle+q[2]!*(rotation+shear)*mix,cosine=Math.cos(a),sine=Math.sin(a);
      for(let axis=2;axis<4;axis++) {
        if(axis===2?rotation===0&&shear===0:scaleX===0)continue;
        const force=axis===2?(fy*cosine-fx*sine)*length/s.data.referenceScale:fx*cosine+fy*sine;
        v[axis]=v[axis]!+(force-strength*q[axis]!)*mass*h;
        state.lag[axis]=v[axis]!*h;q[axis]=q[axis]!+state.lag[axis]!;v[axis]=v[axis]!*damping;
      }
    }
  }
  const turn=(q[2]!-state.lag[2]!*lag)*mix;
  for(let column=0;column<4;column+=2) {
    const radians=turn*(column===0?rotation+shear:rotation),cosine=Math.cos(radians),sine=Math.sin(radians);
    const a=m[w+column]!,b=m[w+column+1]!;m[w+column]=a*cosine-b*sine;m[w+column+1]=a*sine+b*cosine;
  }
  const scale=1+(q[3]!-state.lag[3]!*lag)*scaleX*mix;
  m[w]=m[w]!*scale;m[w+1]=m[w+1]!*scale;
  const scaleY=c.scaleY===1?scale:c.scaleY===2&&scale!==0?1/scale:1;
  m[w+2]=m[w+2]!*scaleY;m[w+3]=m[w+3]!*scaleY;
  if(mode===PhysicsMode.Update&&delta>0) {
    const p=state.previous;p[2]=m[w+4]!;p[3]=m[w+5]!;p[4]=p[2]!+m[w]!*length;p[5]=p[3]!+m[w+1]!*length;
  }
  s.invalidateLocal(c.bone);
}
