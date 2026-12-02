import { DEG, RAD, wrapAngle } from "./math.js";
import type { Skeleton } from "./skeleton.js";

export enum TransformProperty { Rotation, X, Y, ScaleX, ScaleY, ShearY }
const channels = [2, 0, 1, 3, 4, 6] as const;
export interface PropertyMapping {
  from: TransformProperty; to: TransformProperty;
  fromOffset?: number; offset?: number; scale?: number;
  /** When present, clamp to the interval between offset and limit. */
  limit?: number;
}
const identity: readonly PropertyMapping[] = channels.map((_, i) => ({from: i, to: i}));
export interface Transform {
  kind: "transform"; name: string; source: number; bones: readonly number[];
  localSource?: boolean; localTarget?: boolean; additive?: boolean;
  /** Rotation, X, Y, scale X, scale Y, shear Y. */
  offsets?: readonly number[]; mix?: readonly number[];
  mappings?: readonly PropertyMapping[];
}

/** World properties exclude instance scale; positions retain instance translation. */
export function readTransform(s: Skeleton, bone: number, local: boolean, out: Float64Array): void {
  if (local) {
    s.ensureLocal(bone);
    for (let i = 0; i < 6; i++) out[i] = s.working[bone * 8 + channels[i]!]!;
    return;
  }
  const w = bone * 6, m = s.world;
  const a = m[w]! / s.scaleX, b = m[w + 1]! / s.scaleY;
  const c = m[w + 2]! / s.scaleX, d = m[w + 3]! / s.scaleY;
  const angle = Math.atan2(b, a) * RAD;
  out[0] = angle;
  out[1] = m[w + 4]! / s.scaleX; out[2] = m[w + 5]! / s.scaleY;
  out[3] = Math.hypot(a, b); out[4] = Math.hypot(c, d);
  out[5] = Math.atan2(d, c) * RAD - angle - 90;
}

/** Slider sources consume one property, without decomposing the other five. */
export function readProperty(s:Skeleton,bone:number,property:TransformProperty,local:boolean):number {
  if(local) {s.ensureLocal(bone);return s.working[bone*8+channels[property]!]!;}
  const w=bone*6,m=s.world;
  if(property===1)return m[w+4]!/s.scaleX;
  if(property===2)return m[w+5]!/s.scaleY;
  if(property===3)return Math.hypot(m[w]!/s.scaleX,m[w+1]!/s.scaleY);
  if(property===4)return Math.hypot(m[w+2]!/s.scaleX,m[w+3]!/s.scaleY);
  const angle=Math.atan2(m[w+1]!/s.scaleY,m[w]!/s.scaleX)*RAD;
  return property===0?angle:Math.atan2(m[w+3]!/s.scaleY,m[w+2]!/s.scaleX)*RAD-angle-90;
}

function applyProperty(s: Skeleton, bone: number, property: number, value: number, mix: number, local: boolean, additive: boolean): void {
  if (mix === 0) return;
  if (local) {
    const p = bone * 8 + channels[property]!, previous = s.working[p]!;
    if (property === 3 || property === 4) {
      if (additive) s.working[p] = previous * (1 + (value - 1) * mix);
      else if (previous !== 0) s.working[p] = previous + (value - previous) * mix;
    } else s.working[p] = previous + (additive ? value : value - previous) * mix;
    return;
  }
  const w = bone * 6, m = s.world;
  if (property === 1 || property === 2) {
    const p = w + property + 3, scale = property === 1 ? s.scaleX : s.scaleY;
    m[p] = m[p]! + (value * scale - (additive ? 0 : m[p]!)) * mix;
    return;
  }
  if (property === 3 || property === 4) {
    const p = w + (property - 3) * 2, length = Math.hypot(m[p]! / s.scaleX, m[p + 1]! / s.scaleY);
    const factor = additive ? 1 + (value - 1) * mix : length === 0 ? 1 : 1 + (value / length - 1) * mix;
    m[p] = m[p]! * factor; m[p + 1] = m[p + 1]! * factor;
    return;
  }
  const angleX = Math.atan2(m[w + 1]! / s.scaleY, m[w]! / s.scaleX) * RAD;
  const first = property === 0 ? 0 : 2;
  const current = property === 0 ? angleX : Math.atan2(m[w + 3]! / s.scaleY, m[w + 2]! / s.scaleX) * RAD - angleX - 90;
  const delta = value - (additive ? 0 : current);
  const angle = (property === 5 && additive ? delta : wrapAngle(delta)) * mix * DEG, cosine = Math.cos(angle), sine = Math.sin(angle);
  for (let column = first; column <= 2; column += 2) {
    const x = m[w + column]! / s.scaleX, y = m[w + column + 1]! / s.scaleY;
    m[w + column] = (cosine * x - sine * y) * s.scaleX;
    m[w + column + 1] = (sine * x + cosine * y) * s.scaleY;
  }
}

function rotationSign(s: Skeleton, c: Transform): number {
  const w = c.source * 6, m = s.world;
  return c.localSource || (m[w]! * m[w + 3]! - m[w + 1]! * m[w + 2]!) * s.scaleX * s.scaleY > 0 ? 1 : -1;
}

function sourceTransform(s: Skeleton, c: Transform, source: Float64Array): void {
  readTransform(s, c.source, c.localSource ?? false, source);
  if (c.offsets) {
    const o = c.offsets, w = c.source * 6, m = s.world;
    source[0] = source[0]! + (o[0] ?? 0) * rotationSign(s, c);
    if (c.localSource) { source[1] = source[1]! + (o[1] ?? 0); source[2] = source[2]! + (o[2] ?? 0); }
    else {
      source[1] = source[1]! + (m[w]! * (o[1] ?? 0) + m[w + 2]! * (o[2] ?? 0)) / s.scaleX;
      source[2] = source[2]! + (m[w + 1]! * (o[1] ?? 0) + m[w + 3]! * (o[2] ?? 0)) / s.scaleY;
    }
    for (let i = 3; i < 6; i++) source[i] = source[i]! + (o[i] ?? 0);
  }
  if (!c.localSource && source[0]! < 0) source[0] = source[0]! + 360;
}

// Restrict an input so base + input * scale lies in [low, high].
function restrict(range: number[], base: number, scale: number, low: number, high: number): boolean {
  if (scale === 0) return base >= low - 1e-9 && base <= high + 1e-9;
  const a = (low - base) / scale, b = (high - base) / scale;
  range[0] = Math.max(range[0]!, Math.min(a, b));
  range[1] = Math.min(range[1]!, Math.max(a, b));
  if (range[0]! > range[1]!) {
    if (range[0]! - range[1]! > 1e-9) return false;
    range[0] = range[1] = (range[0]! + range[1]!) * 0.5;
  }
  return true;
}

export function matchedTransformOffsets(s: Skeleton, c: Transform): Float64Array | null {
  if (!c.bones.length || ((!c.localSource || !c.localTarget) && (s.scaleX === 0 || s.scaleY === 0))) return null;
  const target = new Float64Array(6), current = new Float64Array(6);
  readTransform(s, c.bones[0]!, c.localTarget ?? false, target);
  sourceTransform(s, c, current);
  const ranges = Array.from({length:6}, () => [-Infinity, Infinity]);
  for (const map of c.mappings ?? identity) {
    const from = map.from, to = map.to, scale = to === 3 || to === 4;
    if (scale && target[to] === 0) continue;
    const mapScale = map.scale ?? 1, mapOffset = map.offset ?? 0, fromOffset = map.fromOffset ?? 0;
    let desired = c.additive ? (scale ? 1 : 0) : target[to]!;
    if (!c.additive && !c.localTarget && (to === 0 || to === 5)) {
      const value = (current[from]! - fromOffset) * mapScale + mapOffset;
      let turns = Math.round((value - desired) / 360);
      if (map.limit !== undefined) {
        const low = Math.ceil((Math.min(mapOffset, map.limit) - desired) / 360);
        const high = Math.floor((Math.max(mapOffset, map.limit) - desired) / 360);
        if (low > high) return null;
        turns = Math.max(low, Math.min(high, turns));
      }
      desired += turns * 360;
    }
    let low = desired, high = desired;
    if (map.limit !== undefined) {
      const min = Math.min(mapOffset, map.limit), max = Math.max(mapOffset, map.limit);
      if (desired < min - 1e-9 || desired > max + 1e-9) return null;
      if (desired <= min + 1e-9) low = -Infinity;
      if (desired >= max - 1e-9) high = Infinity;
    }
    if (!restrict(ranges[from]!, mapOffset - fromOffset * mapScale, mapScale, low, high)) return null;
  }
  const desired = current.map((v, i) => Math.max(ranges[i]![0]!, Math.min(ranges[i]![1]!, v)));
  const source = new Float64Array(6), offsets = Float64Array.from({length:6}, (_, i) => c.offsets?.[i] ?? 0);
  readTransform(s, c.source, c.localSource ?? false, source);
  if (desired[0] !== current[0]) {
    let angle = desired[0]!;
    if (!c.localSource) {
      const previous = source[0]! + offsets[0]! * rotationSign(s, c);
      if (angle < 0 || (angle < 360 && Math.abs(angle - 360 - previous) < Math.abs(angle - previous))) angle -= 360;
    }
    offsets[0] = (angle - source[0]!) / rotationSign(s, c);
  }
  if (c.localSource) {
    offsets[1] = desired[1]! - source[1]!;
    offsets[2] = desired[2]! - source[2]!;
  } else {
    const w = c.source * 6, m = s.world;
    const a = m[w]! / s.scaleX, b = m[w + 1]! / s.scaleY, cc = m[w + 2]! / s.scaleX, d = m[w + 3]! / s.scaleY;
    const det = a * d - b * cc;
    if (det !== 0) {
      const x = desired[1]! - source[1]!, y = desired[2]! - source[2]!;
      offsets[1] = (d * x - cc * y) / det; offsets[2] = (a * y - b * x) / det;
    } else {
      // A zero source axis can still match positions along its other axis.
      const [axis, other, x, y, ox, oy] = a * a + b * b >= cc * cc + d * d ? [1,2,a,b,cc,d] : [2,1,cc,d,a,b];
      const range = [-Infinity, Infinity];
      for (const i of Math.abs(x!) >= Math.abs(y!) ? [1,2] : [2,1]) {
        const base = source[i]! + (i === 1 ? ox! : oy!) * offsets[other!]!, scale = i === 1 ? x! : y!;
        const value = base + Math.max(range[0]!, Math.min(range[1]!, offsets[axis!]!)) * scale;
        if ((value < ranges[i]![0]! - 1e-9 || value > ranges[i]![1]! + 1e-9) &&
            !restrict(range, base, scale, ranges[i]![0]!, ranges[i]![1]!)) return null;
      }
      offsets[axis!] = Math.max(range[0]!, Math.min(range[1]!, offsets[axis!]!));
    }
  }
  for (let i = 3; i < 6; i++) offsets[i] = desired[i]! - source[i]!;
  return offsets;
}

export function solveTransform(s: Skeleton, c: Transform, offset: number): void {
  let active = false;
  for (let i = 0; i < 6; i++) active ||= s.working[offset + i] !== 0;
  if (!active) return;
  if ((!c.localSource || !c.localTarget) && (s.scaleX === 0 || s.scaleY === 0)) return;
  const source = s.sourceTransform;
  sourceTransform(s, c, source);
  for (const bone of c.bones) {
    for (const map of c.mappings ?? identity) {
      let value = (source[map.from]! - (map.fromOffset ?? 0)) * (map.scale ?? 1) + (map.offset ?? 0);
      if (map.limit !== undefined) value = Math.max(Math.min(map.offset ?? 0, map.limit), Math.min(Math.max(map.offset ?? 0, map.limit), value));
      applyProperty(s, bone, map.to, value, s.working[offset + map.to]!, c.localTarget ?? false, c.additive ?? false);
    }
    if (c.localTarget) s.updateBone(bone); else s.invalidateLocal(bone);
  }
}
