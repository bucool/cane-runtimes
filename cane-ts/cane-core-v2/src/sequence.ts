import {Timeline} from "./animation.js";
import type {Geometry} from "./geometry.js";

export enum SequenceMode {Hold,Once,Loop,PingPong,OnceReverse,LoopReverse,PingPongReverse}
export interface SequenceFrame {texture: number; uvs: Float32Array; geometry?: Geometry}
export interface Sequence {frames: readonly SequenceFrame[]; setupIndex?: number}
export function sequenceFrame(sequence:Sequence,index:number):SequenceFrame {
  return sequence.frames[Math.max(0,Math.min(sequence.frames.length-1,index<0?sequence.setupIndex??0:index))]!;
}
export interface SequenceKey {time: number; index: number; mode: SequenceMode; delay: number}

export class SequenceTimeline {
  readonly timing: Timeline;
  constructor(readonly slot: number,readonly sequence: Sequence,readonly keys: readonly SequenceKey[]) {
    this.timing=new Timeline(0,keys.map((k,i)=>({time:k.time,value:i})),"discrete");
  }
  value(time: number,key: number): number {
    const k=this.keys[this.timing.coefficients[key*this.timing.stride]!]!,count=this.sequence.frames.length;
    if(k.mode===SequenceMode.Hold)return k.index;
    const index=k.index+(k.delay>0?Math.floor((time-k.time)/k.delay+1e-9):0);
    if(k.mode===SequenceMode.Once)return Math.min(count-1,index);
    if(k.mode===SequenceMode.OnceReverse)return Math.max(0,count-1-index);
    if(k.mode===SequenceMode.Loop)return ((index%count)+count)%count;
    if(k.mode===SequenceMode.LoopReverse)return count-1-((index%count)+count)%count;
    const period=count*2-2;
    if(period===0)return 0;
    const phase=index+(k.mode===SequenceMode.PingPongReverse?count-1:0),frame=((phase%period)+period)%period;
    return frame<count?frame:period-frame;
  }
}
