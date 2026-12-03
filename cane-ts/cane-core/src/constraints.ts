import type { Ik } from "./ik.js";
import type { Transform } from "./transform.js";
import type { Slider } from "./slider.js";
import type { Path } from "./path.js";
import type { Appearance } from "./attachments.js";
import type { Physics } from "./physics.js";

export type Constraint = (Ik | Transform | Slider | Path | Physics) & {skinRequired?: boolean};

/** Bones use positive steps. Complemented indices address constraints, then local resolves. */
export function constraintSchedule(parents: Int32Array, constraints: readonly Constraint[], appearance?: Appearance): Int32Array {
  const ready = new Uint8Array(parents.length), plan: number[] = [];
  const children = Array.from({length: parents.length}, () => [] as number[]);
  for (let i = 0; i < parents.length; i++) if (parents[i]! >= 0) children[parents[i]!]!.push(i);
  const targets=constraints.map(c=>c.kind==="slider"?
    Array.from(new Set(c.animation.timelines.filter(t=>t.channel<parents.length*8).map(t=>t.channel>>>3))):
    c.kind==="physics"?[c.bone]:c.bones);
  const ensure = (i: number): void => {
    if (ready[i]) return;
    if (parents[i]! >= 0) ensure(parents[i]!);
    plan.push(i); ready[i] = 1;
  };
  const invalidateChildren = (i: number): void => {
    for (const child of children[i]!) { ready[child] = 0; invalidateChildren(child); }
  };
  for (let i = 0; i < constraints.length; i++) {
    const c = constraints[i]!;
    const affected=targets[i]!;
    if (c.kind === "slider") { if (c.source && !c.source.local) ensure(c.source.bone); }
    else {
      if(c.kind==="path") {
        ensure(appearance!.slots[c.slot]!.bone);
        for(const a of appearance!.attachments) if(a.kind==="path")for(const bone of a.geometry.bones)ensure(bone);
      } else if(c.kind!=="physics") ensure(c.kind === "ik" ? c.target : c.source);
      for (const bone of affected) ensure(bone);
    }
    plan.push(~i);
    for (const bone of affected) invalidateChildren(bone);
    for (const bone of affected) ready[bone] = c.kind === "slider" ? 0 : 1;
  }
  for (let i = 0; i < parents.length; i++) ensure(i);
  // Capture constrained child locals before changing their parent, and resolve other
  // locals only when an operation reads them. Final geometry needs world matrices only.
  const dirty=new Uint8Array(parents.length),resolved:number[]=[];
  const local=(bone:number)=>{if(dirty[bone]){resolved.push(~(constraints.length+bone));dirty[bone]=0;}};
  const beforeWorld=(bone:number)=>{for(const child of children[bone]!)local(child);};
  for(const step of plan) {
    if(step>=0) {beforeWorld(step);local(step);resolved.push(step);continue;}
    const c=constraints[~step]!;
    const affected=targets[~step]!;
    if(c.kind!=="slider")for(const bone of affected)beforeWorld(bone);
    if(c.kind==="ik"||c.kind==="slider"||c.kind==="transform"&&c.localTarget)for(const bone of affected)local(bone);
    if(c.kind==="transform"&&c.localSource)local(c.source);
    if(c.kind==="slider"&&c.source?.local)local(c.source.bone);
    resolved.push(step);
    if(c.kind==="path"||c.kind==="physics"||c.kind==="transform"&&!c.localTarget)
      for(const bone of affected)dirty[bone]=1;
  }
  return Int32Array.from(resolved);
}
