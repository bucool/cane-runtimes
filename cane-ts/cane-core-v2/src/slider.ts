import type { Animation } from "./animation.js";
import type { Skeleton } from "./skeleton.js";
import { readProperty } from "./transform.js";
import type { TransformProperty } from "./transform.js";

export interface Slider {
  kind: "slider"; name: string; animation: Animation;
  time?: number; mix?: number; additive?: boolean; loop?: boolean;
  source?: {bone: number; property: TransformProperty; local?: boolean;
    fromOffset?: number; scale?: number; offset?: number};
}

export class SliderState {
  readonly cursors: Int32Array;
  sourceValue: number | null = null;
  time = 0;
  sampled = false;

  constructor(animation: Animation) {
    this.cursors = new Int32Array(animation.timelines.length + animation.drawOrders.length + animation.sequences.length + animation.deforms.length);
  }
}

export function solveSlider(s: Skeleton, c: Slider, offset: number, state: SliderState): void {
  state.sampled = false;
  const mix = s.working[offset + 1]!;
  if (mix === 0) return;
  let time = s.working[offset]!;
  let sourceValue: number | null = null;
  if (c.source) {
    const from = c.source;
    if (!from.local && (s.scaleX === 0 || s.scaleY === 0)) return;
    let value = readProperty(s, from.bone, from.property, from.local ?? false);
    if (!from.local && from.property === 0 && value < 0) value += 360;
    sourceValue = value;
    time = (value - (from.fromOffset ?? 0)) * (from.scale ?? 1) + (from.offset ?? 0);
    if (!c.loop) time = Math.max(0, time);
  }
  s.working[offset] = time;
  const animation=c.animation,additive=c.additive??false;
  if(c.loop&&animation.duration>0)time=((time%animation.duration)+animation.duration)%animation.duration;
  state.sourceValue = sourceValue; state.time = time; state.sampled = true;
  const cursors = state.cursors;
  animation.apply(s.working, s.data.setup, time, mix, additive, false, cursors);
  const frame=s.frame;if(!frame)return;
  let cursor=animation.timelines.length;
  for(const t of animation.drawOrders) {
    const key=t.timing.locate(time,cursors[cursor]);cursors[cursor++]=key;
    if(key>=0)t.apply(frame.appliedOrder,key);
  }
  for(const t of animation.sequences) {
    frame.resolve(t.slot,s.working[s.data.slotOffset+t.slot*8]!);
    const state=frame.slots[t.slot]!,key=t.timing.locate(time,cursors[cursor]);cursors[cursor++]=key;
    if(key>=0&&state.sequence===t.sequence)state.sequenceIndex=t.value(time,key);
  }
  for(const t of animation.deforms) {
    frame.resolve(t.slot,s.working[s.data.slotOffset+t.slot*8]!);
    const key=t.timing.locate(time,cursors[cursor]);cursors[cursor++]=key;
    if(key>=0&&frame.slots[t.slot]!.geometry===t.geometry)t.apply(frame.deform(t.slot,true)!,time,key,mix,additive);
  }
}
