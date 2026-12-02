import { Timeline } from "./animation.js";
import type { Curve, Key } from "./animation.js";
import type { Geometry } from "./geometry.js";

export interface DeformKey { time: number; vertices: Float64Array; curve?: Curve }
export interface DeformOffset { timing: Timeline; direction: Float64Array }
export interface CompiledDeform { timing: Timeline; frames: Uint32Array; vertices: readonly Float64Array[]; offset?: DeformOffset | null }

/** Local offsets, per vertex or per weighted influence. Every coordinate shares
 * one compiled time lookup; linked attachments share the Geometry identity. */
export class DeformTimeline {
  readonly timing: Timeline;
  readonly frames: Uint32Array;
  readonly vertices: readonly Float64Array[];
  readonly offset: DeformOffset | null;
  constructor(readonly slot: number, readonly geometry: Geometry, input: readonly DeformKey[] | CompiledDeform) {
    if ("timing" in input) {
      this.timing = input.timing; this.frames = input.frames; this.vertices = input.vertices;
      this.offset = input.offset ?? null;
      return;
    }
    const keys=input.filter((k,i)=>k.time!==input[i+1]?.time), timing: Key[]=[];
    this.offset=keys.some(k=>typeof k.curve==="object"&&"value" in k.curve)?{
      timing:new Timeline(0,keys.map(k=>({time:k.time,value:0,curve:typeof k.curve==="object"&&"value" in k.curve?k.curve:"linear"}))),
      direction:new Float64Array(keys[0]?.vertices.length??0).fill(1),
    }:null;
    for(let i=0;i<keys.length;i++) {
      const key=keys[i]!;
      const curve=typeof key.curve==="object"&&"value" in key.curve?
        [key.curve.value[0],0,key.curve.value[2],1] as const:key.curve;
      timing.push({time:key.time,value:0,...(curve===undefined?{}:{curve})});
      if(i+1<keys.length)timing.push({time:keys[i+1]!.time,value:1});
    }
    this.timing=new Timeline(0,timing);
    this.frames=new Uint32Array(this.timing.times.length);
    for(let i=0,k=0;i<this.frames.length;i++) {
      while(k+1<keys.length&&this.timing.times[i]!>=keys[k+1]!.time)k++;
      this.frames[i]=k;
    }
    this.vertices=keys.map(k=>k.vertices);
  }

  /** The caller handles before-first-key/reset policy. */
  apply(out: Float64Array, time: number, key: number, alpha: number, additive: boolean): void {
    const frame=this.frames[key]!,a=this.vertices[frame]!,b=this.vertices[frame+1]??a;
    const mix=this.timing.value(time,key);
    if(alpha===1&&!additive&&mix===0) out.set(a);
    else for(let i=0;i<out.length;i++) {
      const value=a[i]!+(b[i]!-a[i]!)*mix;
      out[i]=additive?out[i]!+value*alpha:out[i]!+(value-out[i]!)*alpha;
    }
    if(this.offset) {
      const t=this.offset.timing,at=t.locate(time,key),value=at<0?0:t.value(time,at)*alpha;
      if(value!==0)for(let i=0;i<out.length;i++)out[i]!+=this.offset.direction[i]!*value;
    }
  }
}
