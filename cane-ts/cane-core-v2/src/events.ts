import type { TrackEntry } from "./state.js";

export interface EventKey {
  time: number; name: string;
  integer?: number; number?: number; text?: string;
  audio?: string; volume?: number; balance?: number;
}
export type EventType = "start" | "interrupt" | "end" | "dispose" | "complete" | "event";
export interface RuntimeEvent { type: EventType; track: number; entry: TrackEntry; key: EventKey | null }

/** Boundary order is end keys, completion, then start keys of the next loop. */
export function collectEvents(entry: TrackEntry, track: number, previous: number, keysEnabled: boolean, output: RuntimeEvent[]): void {
  const duration = Math.max(0, entry.end - entry.start), time = entry.time;
  if (time < previous) return; // seek() explicitly sets the next event interval.
  const keys = entry.animation?.events ?? [];
  const startCycle = duration > 0 && entry.loop ? Math.floor(Math.max(0, previous) / duration) : 0;
  const endCycle = duration > 0 && entry.loop ? Math.floor(Math.max(0, time) / duration) : 0;
  for (let cycle = startCycle; cycle <= endCycle; cycle++) {
    if (keysEnabled) for (let i = 0; i < keys.length; i++) {
      const key = keys[entry.reverse ? keys.length - 1 - i : i]!;
      if (key.time < entry.start || key.time > entry.end) continue;
      const phase = entry.reverse ? entry.end - key.time : key.time - entry.start;
      const occurrence = cycle * duration + phase;
      if (occurrence > previous && occurrence <= time) output.push({type: "event", track, entry, key});
    }
    const complete = (cycle + 1) * duration;
    if (complete > previous && complete <= time && (duration > 0 || cycle === 0)) {
      output.push({type: "complete", track, entry, key: null});
    }
  }
}

/** Reset impulses are consumed by apply(), independently of user event thresholds. */
export function collectPhysicsResets(entry:TrackEntry,previous:number,out:Set<number>):void {
  if(entry.time<previous)return;
  const duration=Math.max(0,entry.end-entry.start);
  for(const key of entry.animation?.physicsResets??[]) {
    if(key.time<entry.start||key.time>entry.end)continue;
    const phase=entry.reverse?entry.end-key.time:key.time-entry.start;
    const occurrence=entry.loop&&duration>0?phase+Math.max(0,Math.floor((previous-phase)/duration)+1)*duration:phase;
    if(occurrence>previous&&occurrence<=entry.time)out.add(key.constraint);
  }
}
