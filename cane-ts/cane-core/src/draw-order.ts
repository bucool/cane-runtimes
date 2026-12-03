import {Timeline} from "./animation.js";

export interface DrawOrderKey {time:number;order:readonly number[]}
export interface DrawOrderGroup {slots:Int32Array;members:Uint8Array}
export function orderGroup(slots:Iterable<number>,slotCount:number):DrawOrderGroup {
  const ordered=Int32Array.from(slots).sort(),members=new Uint8Array(slotCount);
  for(const slot of ordered)members[slot]=1;
  return {slots:ordered,members};
}
/** Replace only the positions currently occupied by this group. */
export function reorder(out:Int32Array,group:DrawOrderGroup,order:ArrayLike<number>):void {
  for(let i=0,k=0;i<out.length&&k<order.length;i++)if(group.members[out[i]!])out[i]=order[k++]!;
}
export class DrawOrderTimeline {
  readonly timing:Timeline;
  readonly group:DrawOrderGroup;
  constructor(slots:readonly number[],slotCount:number,readonly keys:readonly DrawOrderKey[]) {
    this.group=orderGroup(slots,slotCount);
    this.timing=new Timeline(0,keys.map((k,i)=>({time:k.time,value:i})),"discrete");
  }
  apply(out:Int32Array,key:number):void {reorder(out,this.group,this.keys[this.timing.coefficients[key*this.timing.stride]!]!.order);}
}
