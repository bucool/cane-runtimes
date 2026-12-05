import { wrapAngle } from "./math.js";
import type { EventKey } from "./events.js";
import type { DeformTimeline } from "./deform.js";
import type { SequenceTimeline } from "./sequence.js";
import type { DrawOrderTimeline } from "./draw-order.js";
import type {PhysicsResetKey} from "./physics.js";

export type Curve = "linear" | "stepped" | readonly [number, number, number, number] |
  {value: readonly [number, number, number, number]};
export interface Key { time: number; value: number; curve?: Curve }
export interface CompiledTimeline { times: Float64Array; coefficients: Float64Array; stride: 2 | 8 }
export type ChannelKind = "number" | "angle" | "scale" | "discrete" | "attachment";

export function isDiscrete(kind: ChannelKind): boolean {
  return kind === "discrete" || kind === "attachment";
}
export function rotationDelta(value:number):number {
  const delta=wrapAngle(value);return delta===-180&&value>0?180:delta;
}
export function mixValue(from: number, to: number, alpha: number, kind: ChannelKind, incoming=true): number {
  if(alpha===0)return from;
  if(alpha===1||isDiscrete(kind))return to;
  if(kind==="scale") {
    if(incoming)from=Math.abs(from)*(to===0?(from<0?-1:1):to<0?-1:1);
    else to=Math.abs(to)*(from<0?-1:1);
  }
  return from+(kind==="angle"?rotationDelta(to-from):to-from)*alpha;
}

/** Absolute scalar keys. Packed keys use seven numbers: time, value, curve kind, and four controls. */
export class Timeline {
  readonly times: Float64Array;
  readonly coefficients: Float64Array;
  readonly stride: 2 | 8;

  constructor(readonly channel: number, input: readonly Key[] | Float64Array | CompiledTimeline, readonly kind: ChannelKind = "number") {
    if ("times" in input) {
      this.times = input.times; this.coefficients = input.coefficients; this.stride = input.stride;
      return;
    }
    const keys = input instanceof Float64Array ? input : input.flatMap(({time, value, curve}) =>
      [time, value, ...(typeof curve === "object" ? ("value" in curve ? [3, ...curve.value] : [2, ...curve]) :
        [curve === "stepped" ? 1 : 0, 0, 0, 0, 0])]);
    const count = keys.length / 7, discrete = isDiscrete(kind);
    this.stride = 8;
    this.times = new Float64Array(count);
    const c = this.coefficients = new Float64Array(count * 8);
    let written = 0;
    for (let i = 0; i < keys.length; i += 7) {
      const next = i + 7, time = keys[i]!, value = keys[i+1]!;
      if (keys[next] === time) continue;
      const at = written * 8;
      this.times[written++] = time; c[at] = value;
      if (next >= keys.length || discrete || keys[i+2] === 1) continue;
      const dt = keys[next]! - time, dv = keys[next+1]! - value, curve = keys[i+2]!;
      if (curve === 0 || curve === 2 && dv === 0) { c[at+5] = dv / dt; continue; }
      const x1 = keys[i+3]!, x2 = keys[i+5]!;
      const y1 = curve === 2 ? keys[i+4]! * dv : keys[i+4]!;
      const y2 = curve === 2 ? keys[i+6]! * dv : dv + keys[i+6]!;
      c[at+1] = (x1 >= 0 && x1 <= 1 && x2 >= 0 && x2 <= 1 ? 1 : -1) / dt;
      c[at+2] = 3*x1; c[at+3] = 3*x2 - 6*x1; c[at+4] = 1 + 3*x1 - 3*x2;
      c[at+5] = 3*y1; c[at+6] = 3*y2 - 6*y1; c[at+7] = dv + 3*y1 - 3*y2;
    }
    if (written < count) {
      this.times = this.times.subarray(0, written);
      this.coefficients = c.subarray(0, written * 8);
    }
  }

  /** Returns -1 before the first key. Cursor storage belongs to the caller. */
  locate(time: number, cursor = 0): number {
    const times = this.times, count = times.length;
    if (count === 0 || time < times[0]!) return -1;
    cursor = Math.max(0, Math.min(count - 1, cursor));
    if (time >= times[cursor]! && (cursor + 1 === count || time < times[cursor + 1]!)) return cursor;
    if (cursor + 1 < count && time >= times[cursor + 1]! &&
      (cursor + 2 === count || time < times[cursor + 2]!)) return cursor + 1;
    let lo = 0, hi = count;
    while (lo < hi) { const mid = (lo + hi) >>> 1; if (times[mid]! <= time) lo = mid + 1; else hi = mid; }
    return lo - 1;
  }

  value(time: number, cursor: number): number {
    const dt = time - this.times[cursor]!, c = this.coefficients, i = cursor * this.stride;
    if (this.stride === 2) return c[i]! + dt * c[i+1]!;
    if (c[i+1] === 0) return c[i]! + dt * c[i+5]!;
    const u = curveTime(dt * Math.abs(c[i+1]!), c[i+4]!, c[i+3]!, c[i+2]!, c[i+1]! > 0);
    return c[i]! + ((c[i+7]! * u + c[i+6]!) * u + c[i+5]!) * u;
  }
}

// Keep scalar/linear sampling small; only cubic intervals need a root solve.
function curveTime(x: number, a: number, b: number, d: number, monotone: boolean): number {
  if (x === 0) return 0;
  // Monotone curves usually converge without maintaining a bisection bracket.
  if (monotone) {
    let u = x;
    for (let n = 0; n < 8; n++) {
      const error = ((a*u+b)*u+d)*u - x;
      if (error === 0) return u;
      const slope = (3*a*u+2*b)*u+d;
      const next = u - error*slope / (slope*slope - error*(3*a*u+b));
      if (!(next > 0 && next < 1)) break;
      if (Math.abs(error) < 1e-12 * Math.abs(slope)) return next;
      u = next;
    }
  }
  return bracketedCurveTime(x, a, b, d, monotone);
}

// Keep the exceptional solver separate so the ordinary curve loop can be inlined.
function bracketedCurveTime(x: number, a: number, b: number, d: number, monotone: boolean): number {
  let low = 0, high = 1;
  if (!monotone) {
    let first = 1, second = 1;
    if (a === 0) {
      if (b !== 0) first = -d / (2*b);
    } else {
      const discriminant = b*b - 3*a*d;
      if (discriminant > 0) {
        const root = Math.sqrt(discriminant);
        first = (-b-root) / (3*a); second = (-b+root) / (3*a);
        if (first > second) [first, second] = [second, first];
      }
    }
    for (const cut of [first, second, 1]) if (cut > 0 && cut <= 1) {
      if (((a*cut+b)*cut+d)*cut >= x) { high = cut; break; }
      low = cut;
    }
  }
  let u = x > low && x < high ? x : (low+high) / 2;
  // The bracket covers flat tangents, where a Newton step can leave the interval.
  for (let n = 0; n < 64; n++) {
    const error = ((a*u+b)*u+d)*u - x;
    if (error === 0) break;
    if (error > 0) high = u; else low = u;
    let next = u - error / ((3*a*u+2*b)*u+d);
    if (!(next > low && next < high)) next = (low+high) / 2;
    if (Math.abs(next-u) < 1e-12) { u = next; break; }
    u = next;
  }
  return u;
}

export interface SkinKey { time: number; skin: number | null }

/** @internal Immutable channel ownership; a single animation shares this across players. */
export interface ChannelBinding {
  channel: number; kind: ChannelKind; timelines: number[]; first: number;
}

/** @internal Only interrupted transitions need a new combined binding plan. */
export function bindTimelines(animations: readonly (Animation | null)[]): ChannelBinding[] {
  const channels = new Map<number, ChannelBinding>();
  for (let e = 0; e < animations.length; e++) {
    const timelines = animations[e]?.timelines ?? [];
    for (let t = 0; t < timelines.length; t++) {
      const timeline = timelines[t]!;
      let binding = channels.get(timeline.channel);
      if (!binding) {
        const indices = animations.length === 1 ? [t] : new Array<number>(animations.length).fill(-1);
        binding = {channel: timeline.channel, kind: timeline.kind, first:e, timelines:indices};
        channels.set(timeline.channel, binding);
      }
      binding.timelines[e] = t;
    }
  }
  return Array.from(channels.values());
}

export class Animation {
  /** @internal Shared static channel plan; cursors, layering and rotation history are per player. */
  readonly bindings: readonly ChannelBinding[];
  readonly duration: number;
  readonly events:readonly EventKey[];
  readonly deforms:readonly DeformTimeline[];
  readonly sequences:readonly SequenceTimeline[];
  readonly drawOrders:readonly DrawOrderTimeline[];
  readonly physicsResets:readonly PhysicsResetKey[];
  readonly skins:readonly SkinKey[];
  constructor(readonly name: string, readonly timelines: readonly Timeline[], options:AnimationOptions={}) {
    this.bindings=bindTimelines([this]);
    this.events=options.events??[];this.deforms=options.deforms??[];
    this.sequences=options.sequences??[];this.drawOrders=options.drawOrders??[];
    this.physicsResets=options.physicsResets??[];
    this.skins=options.skins?[...options.skins].sort((a,b)=>a.time-b.time):[];
    this.duration = options.duration ?? Math.max(this.skins.at(-1)?.time??0,this.events.at(-1)?.time ?? 0,this.physicsResets.at(-1)?.time??0, timelines.reduce((end, t) => Math.max(end, t.times.at(-1) ?? 0), 0),
      this.deforms.reduce((end,t)=>Math.max(end,t.timing.times.at(-1)??0),0),this.sequences.reduce((end,t)=>Math.max(end,t.timing.times.at(-1)??0),0),this.drawOrders.reduce((end,t)=>Math.max(end,t.timing.times.at(-1)??0),0));
  }

  /** Does not reset unrelated pose channels. Supports seek and negative looping time. */
  apply(pose: Float64Array, setup: Float64Array, time: number, alpha = 1, additive = false,
    loop = false, cursors?: Int32Array): void {
    if (loop && this.duration > 0) time = ((time % this.duration) + this.duration) % this.duration;
    if (alpha === 1 && !additive) {
      for (let i = 0; i < this.timelines.length; i++) {
        const timeline = this.timelines[i]!, frame = timeline.locate(time, cursors?.[i]);
        if (cursors) cursors[i] = frame;
        if (frame >= 0) pose[timeline.channel] = timeline.value(time, frame);
      }
      return;
    }
    for (let i = 0; i < this.timelines.length; i++) {
      const timeline = this.timelines[i]!, frame = timeline.locate(time, cursors?.[i]);
      if (cursors) cursors[i] = frame;
      if (frame < 0) continue;
      const channel = timeline.channel, value = timeline.value(time, frame);
      pose[channel] = isDiscrete(timeline.kind)?value:additive?pose[channel]!+(value-setup[channel]!)*alpha:
        mixValue(pose[channel]!,value,alpha,timeline.kind);
    }
  }
}

export interface AnimationOptions {
  duration?:number;events?:readonly EventKey[];deforms?:readonly DeformTimeline[];
  sequences?:readonly SequenceTimeline[];drawOrders?:readonly DrawOrderTimeline[];
  physicsResets?:readonly PhysicsResetKey[];
  skins?:readonly SkinKey[];
}
