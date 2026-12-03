import { Animation, bindTimelines, isDiscrete, mixValue, rotationDelta } from "./animation.js";
import type { Timeline } from "./animation.js";
import type { ChannelBinding } from "./animation.js";
import { wrapAngle } from "./math.js";
import { collectEvents,collectPhysicsResets } from "./events.js";
import type { EventType, RuntimeEvent } from "./events.js";
import type { Skeleton } from "./skeleton.js";
import type { Geometry } from "./geometry.js";
import type { Sequence } from "./sequence.js";
import {reorder} from "./draw-order.js";
import type {DrawOrderGroup} from "./draw-order.js";

export class TrackEntry {
  time = 0;
  speed = 1;
  alpha = 1;
  additive = false;
  reverse = false;
  start = 0;
  end: number;
  mixTime = 0;
  eventThreshold = 0;
  attachmentThreshold=0;
  alphaAttachmentThreshold=0;
  drawOrderThreshold=0;
  shortestRotation=false;
  mixCurve: Timeline | null=null;
  delay=0;
  trackEnd=Infinity;
  /** @internal Invalidates bound rotation history after an explicit seek/reset. */
  rotationVersion=0;
  /** @internal Last advanced clock; -epsilon includes time-zero keys once. */
  eventTime = -Number.EPSILON;
  readonly cursors: Int32Array;
  readonly deformCursors: Int32Array;
  readonly sequenceCursors: Int32Array;
  readonly orderCursors:Int32Array;

  constructor(readonly animation: Animation | null, public loop: boolean, public mixDuration: number) {
    this.end = animation?.duration ?? 0;
    if(!animation)this.trackEnd=mixDuration;
    this.cursors = new Int32Array(animation?.timelines.length ?? 0);
    this.deformCursors=new Int32Array(animation?.deforms.length??0);
    this.sequenceCursors=new Int32Array(animation?.sequences.length??0);
    this.orderCursors=new Int32Array(animation?.drawOrders.length??0);
  }

  sampleTime(): number {
    const duration = Math.max(0, this.end - this.start);
    const time = this.loop && duration > 0 ? ((this.time % duration) + duration) % duration : Math.max(0, Math.min(duration, this.time));
    return this.reverse ? this.start + duration - time : this.start + time;
  }

  seek(time: number, emitEvents = false): void {
    this.time = time;
    this.resetRotationDirections();
    if (!emitEvents) this.eventTime = time;
  }
  resetRotationDirections(): void { this.rotationVersion++; }
  mix(): number {
    if(this.delay>0)return 0;
    const ratio=this.mixDuration===0?1:Math.max(0,Math.min(1,this.mixTime/this.mixDuration));
    const key=this.mixCurve?.locate(ratio)??-1;
    return key>=0?this.mixCurve!.value(ratio,key):ratio;
  }
}

interface Queued { entry: TrackEntry; delay: number }
interface DeformTarget { slot: number; geometry: Geometry }
interface SequenceTarget {slot: number; sequence: Sequence}
interface DeformBinding extends DeformTarget { timelines: Int32Array; first: number; lower: boolean }
class Track {
  entries: TrackEntry[] = [];
  readonly queue: Queued[] = [];
  bindings: readonly ChannelBinding[] = [];
  lower = new Uint8Array(0);
  private rotations = new Float64Array(0);
  deforms: DeformBinding[]=[];
  times = new Float64Array(0);
  mixes = new Float64Array(0);
  private boundEntries: TrackEntry[]=[];

  bind(): void {
    const previous = this.bindings, history = this.rotations;
    this.bindings = this.entries.length === 1 ? this.entries[0]!.animation?.bindings ?? []
      : bindTimelines(this.entries.map(e=>e.animation));
    this.lower = new Uint8Array(this.bindings.length);
    if (history.length) {
      const channels = new Map(previous.map((b,i)=>[b.channel,i]));
      const entries = this.entries.map(e=>this.boundEntries.indexOf(e));
      this.rotations = new Float64Array(this.bindings.length*this.entries.length*3).fill(NaN);
      for(let b=0;b<this.bindings.length;b++) {
        const old=channels.get(this.bindings[b]!.channel);
        if(old===undefined)continue;
        for(let e=0;e<entries.length;e++)if(entries[e]!>=0) {
          const from=(old*this.boundEntries.length+entries[e]!)*3,to=(b*entries.length+e)*3;
          this.rotations.set(history.subarray(from,from+3),to);
        }
      }
    }
    this.deforms=[];
    for(let e=0;e<this.entries.length;e++) {
      const deforms=this.entries[e]!.animation?.deforms??[];
      for(let t=0;t<deforms.length;t++) {
        const timeline=deforms[t]!;
        let binding=this.deforms.find(b=>b.slot===timeline.slot&&b.geometry===timeline.geometry);
        if(!binding) {
          binding={slot:timeline.slot,geometry:timeline.geometry,first:e,lower:false,timelines:new Int32Array(this.entries.length).fill(-1)};
          this.deforms.push(binding);
        }
        binding.timelines[e]=t;
      }
    }
    this.times = new Float64Array(this.entries.length);
    this.mixes = new Float64Array(this.entries.length);
    this.boundEntries=this.entries.slice();
  }

  blend(bindingIndex:number, index:number, from:number, to:number, alpha:number, incoming=true):number {
    const binding=this.bindings[bindingIndex]!,entry=this.entries[index]!;
    if(binding.kind==="angle"&&entry.shortestRotation&&!this.lower[bindingIndex]&&index===binding.first)return from+(to-from)*alpha;
    if(binding.kind!=="angle"||entry.shortestRotation||alpha===0||alpha===1)return mixValue(from,to,alpha,binding.kind,incoming);
    if(!this.rotations.length)this.rotations=new Float64Array(this.bindings.length*this.entries.length*3).fill(NaN);
    const history=this.rotations,at=(bindingIndex*this.entries.length+index)*3;
    if(history[at+2]!==entry.rotationVersion) {
      history[at]=history[at+1]=NaN;history[at+2]=entry.rotationVersion;
    }
    const raw=rotationDelta(to-from);
    const turn=Number.isNaN(history[at])?raw:history[at+1]!+wrapAngle(raw-history[at]!);
    history[at]=raw;history[at+1]=turn;
    return from+turn*alpha;
  }

  contribution(timelines: ArrayLike<number>, index: number, discrete=false): number {
    const entry=this.entries[index]!,next=this.entries[index+1];
    let alpha=entry.alpha*this.mixes[index]!;
    if(next) {
      const mix=this.mixes[index+1]!;
      if(!entry.additive&&!discrete&&!next.additive&&timelines[index+1]!>=0) {
        const keep=1-mix*next.alpha;
        if(keep>0)alpha*= (1-mix)/keep;
        for(let later=index+2;later<this.entries.length;later++) {
          if(this.entries[later]!.additive||timelines[later]!<0) {alpha*=1-this.mixes[later]!;break;}
        }
      } else alpha*=1-mix;
    }
    return alpha;
  }
}

/** Track structure is compiled when selections change. Frames sample only bound
 * channels; mixing needs one scalar accumulator, not endpoint pose snapshots. */
export class AnimationState {
  speed = 1;
  /** Consume in order, then clear length. Evaluation never invokes host callbacks. */
  readonly events: RuntimeEvent[] = [];
  private readonly tracks: Track[] = [];
  private owned = new Int32Array(0);
  private resetOnce = new Set<number>();
  private ownedDeforms: DeformTarget[]=[];
  private resetDeforms: DeformTarget[]=[];
  private ownedSequences: SequenceTarget[]=[];
  private resetSequences: SequenceTarget[]=[];
  private ownedOrders:DrawOrderGroup[]=[];
  private skinTracks=false;
  private resetOrders:DrawOrderGroup[]=[];
  private physicsResets=new Set<number>();

  current(track: number): TrackEntry | null { return this.tracks[track]?.entries.at(-1) ?? null; }

  get trackCount(): number { return this.tracks.length; }
  /** Mutable entry parameters and start threshold on the preceding entry's clock.
   * Use removeQueued to remove an entry and emit its disposal notification. */
  queued(track: number): readonly Queued[] { return this.tracks[track]?.queue ?? []; }
  removeQueued(track: number, index: number): boolean {
    const target = this.tracks[track], queued = target?.queue[index];
    if (!target || !queued) return false;
    target.queue.splice(index, 1);
    this.emit("dispose", track, queued.entry);
    return true;
  }

  set(track: number, animation: Animation | null, loop = false, mix = 0): TrackEntry {
    while (this.tracks.length <= track) this.tracks.push(new Track());
    const target = this.tracks[track]!, entry = new TrackEntry(animation, loop, mix);
    const current = target.entries.at(-1);
    if (current) this.emit("interrupt", track, current);
    for (const queued of target.queue) this.emit("dispose", track, queued.entry);
    target.queue.length = 0;
    if (mix === 0) {
      for (const old of target.entries) this.finish(track, old);
      target.entries.length = 0;
    }
    target.entries.push(entry); target.bind(); this.bindChannels();
    this.emit("start", track, entry);
    return entry;
  }

  add(track: number, animation: Animation | null, loop = false, delay = -1, mix = 0): TrackEntry {
    const current = this.current(track);
    if (!current) return this.set(track, animation, loop, mix);
    const target = this.tracks[track]!, previous = target.queue.at(-1)?.entry ?? current;
    const entry = new TrackEntry(animation, loop, mix);
    if (delay < 0) {
      const duration = previous.end - previous.start;
      const complete = previous.loop && duration > 0 ? (Math.floor(previous.time / duration) + 1) * duration : duration;
      delay = Math.max(0, complete - mix * previous.speed);
    }
    target.queue.push({entry, delay});
    return entry;
  }

  clear(track: number): void {
    const target = this.tracks[track]; if (!target) return;
    for (const old of target.entries) this.finish(track, old);
    for (const queued of target.queue) this.emit("dispose", track, queued.entry);
    target.entries.length = 0; target.queue.length = 0; target.bind();
    this.bindChannels();
  }

  private emit(type: EventType, track: number, entry: TrackEntry): void { this.events.push({type, track, entry, key: null}); }
  private finish(track: number, entry: TrackEntry): void { this.emit("end", track, entry); this.emit("dispose", track, entry); }

  private bindChannels(): void {
    this.skinTracks=this.tracks.some(t=>t.entries.some(e=>(e.animation?.skins.length??0)>0));
    const next = new Set<number>();
    for (const track of this.tracks) for (let i=0;i<track.bindings.length;i++) {
      const channel=track.bindings[i]!.channel;track.lower[i]=next.has(channel)?1:0;next.add(channel);
    }
    for (const channel of this.owned) if (!next.has(channel)) this.resetOnce.add(channel);
    this.owned = Int32Array.from(next);
    const deforms: DeformTarget[]=[];
    for(const track of this.tracks)for(const binding of track.deforms) {
      binding.lower=deforms.some(d=>d.slot===binding.slot&&d.geometry===binding.geometry);
      if(!binding.lower)deforms.push({slot:binding.slot,geometry:binding.geometry});
    }
    for(const old of this.ownedDeforms)if(!deforms.some(d=>d.slot===old.slot&&d.geometry===old.geometry))this.resetDeforms.push(old);
    this.ownedDeforms=deforms;
    const sequences: SequenceTarget[]=[];
    for(const track of this.tracks)for(const entry of track.entries)for(const t of entry.animation?.sequences??[])
      if(!sequences.some(s=>s.slot===t.slot&&s.sequence===t.sequence))sequences.push({slot:t.slot,sequence:t.sequence});
    for(const old of this.ownedSequences)if(!sequences.some(s=>s.slot===old.slot&&s.sequence===old.sequence))this.resetSequences.push(old);
    this.ownedSequences=sequences;
    const groups:DrawOrderGroup[]=[];
    for(const track of this.tracks)for(const entry of track.entries)for(const t of entry.animation?.drawOrders??[])
      if(!groups.includes(t.group))groups.push(t.group);
    for(const old of this.ownedOrders)if(!groups.includes(old))this.resetOrders.push(old);
    this.ownedOrders=groups;
  }

  update(delta: number): void {
    delta *= this.speed;
    let changed = false;
    for (let trackIndex = 0; trackIndex < this.tracks.length; trackIndex++) {
      const track = this.tracks[trackIndex]!;
      for (let i=0;i<track.entries.length;i++) {
        const entry=track.entries[i]!,next=track.entries[i+1];
        const elapsed=entry.delay>0?Math.max(0,delta-entry.delay):delta;entry.delay=Math.max(0,entry.delay-delta);
        if(!next||next.delay>0||next.mixTime<next.mixDuration)entry.time += elapsed * entry.speed;
        entry.mixTime += elapsed;
      }
      let rebound = false;
      while (track.queue.length) {
        const current = track.entries.at(-1)!, queued = track.queue[0]!;
        if (current.time < queued.delay || current.speed <= 0) break;
        const elapsed = (current.time - queued.delay) / current.speed;
        const active=Math.max(0,elapsed-queued.entry.delay);queued.entry.delay=Math.max(0,queued.entry.delay-elapsed);
        track.queue.shift(); queued.entry.time = active * queued.entry.speed; queued.entry.mixTime = active;
        track.entries.push(queued.entry); rebound = true;
        this.emit("interrupt", trackIndex, current); this.emit("start", trackIndex, queued.entry);
      }
      for (let i = 0; i < track.entries.length; i++) {
        const entry = track.entries[i]!, next = track.entries[i + 1];
        if(entry.delay>0)continue;
        const incomingMix = next?.mix()??0;
        collectEvents(entry, trackIndex, entry.eventTime, !next || next.delay>0 || incomingMix < entry.eventThreshold, this.events);
        collectPhysicsResets(entry,entry.eventTime,this.physicsResets);
        entry.eventTime = entry.time;
      }
      const keep=track.entries.length>1&&track.entries.every((e,i)=>i===0||e.delay===0&&e.mixTime>=e.mixDuration)?track.entries.length-1:0;
      if (keep) {
        for (let i = 0; i < keep; i++) this.finish(trackIndex, track.entries[i]!);
        track.entries.splice(0, keep); rebound = true;
      }
      const current=track.entries.at(-1);
      if(current&&current.delay===0&&current.time>=current.trackEnd&&track.queue.length===0) {
        for(const old of track.entries)this.finish(trackIndex,old);track.entries.length=0;rebound=true;
      }
      if (rebound) { track.bind(); changed = true; }
    }
    if (changed) this.bindChannels();
  }

  apply(skeleton: Skeleton): void {
    this.applyPose(skeleton.pose,skeleton.data.setup);
    if(this.skinTracks||skeleton.animationSkin!==-2) {
      let skin=-2;
      for(const track of this.tracks)for(let i=0;i<track.entries.length;i++) {
        const entry=track.entries[i]!,next=track.entries[i+1];
        if(entry.delay>0)continue;
        const outgoing=!!next&&next.delay===0,mix=outgoing?track.mixes[i+1]!:0;
        if(outgoing&&mix>=entry.attachmentThreshold||entry.alpha*track.mixes[i]!*(1-mix)<entry.alphaAttachmentThreshold)continue;
        const keys=entry.animation?.skins;if(!keys?.length)continue;
        let low=0,high=keys.length;
        while(low<high) {const mid=(low+high)>>>1;if(keys[mid]!.time<=track.times[i]!)low=mid+1;else high=mid;}
        if(low)skin=keys[low-1]!.skin??-1;
      }
      skeleton.setAnimationSkin(skin);
    }
    for(const index of this.physicsResets) {
      if(index<0) {for(let i=0;i<skeleton.physics.length;i++)if(skeleton.activeConstraints[i])skeleton.physics[i]?.reset();}
      else if(skeleton.activeConstraints[index])skeleton.physics[index]?.reset();
    }
    this.physicsResets.clear();
    const frame=skeleton.frame;
    if(!frame)return;
    for(const group of this.resetOrders)reorder(frame.order,group,group.slots);
    this.resetOrders.length=0;
    for(const group of this.ownedOrders)reorder(frame.order,group,group.slots);
    for(const track of this.tracks)for(let i=0;i<track.entries.length;i++) {
      const entry=track.entries[i]!,next=track.entries[i+1];
      if(entry.delay>0)continue;
      const timelines=entry.animation?.drawOrders??[];
      for(let t=0;t<timelines.length;t++) {
        const timeline=timelines[t]!;
        if(next&&next.delay===0&&(timeline.group.slots.length!==frame.order.length||track.mixes[i+1]!>=entry.drawOrderThreshold))continue;
        const key=timeline.timing.locate(track.times[i]!,entry.orderCursors[t]);entry.orderCursors[t]=key;
        if(key>=0)timeline.apply(frame.order,key);
      }
    }
    for(const target of this.resetSequences) {
      frame.resolve(target.slot,skeleton.pose[skeleton.data.slotOffset+target.slot*8]!,true);
      const slot=frame.poseSlots[target.slot]!;if(slot.sequence===target.sequence)slot.sequenceIndex=-1;
    }
    this.resetSequences.length=0;
    for(const target of this.ownedSequences) {
      frame.resolve(target.slot,skeleton.pose[skeleton.data.slotOffset+target.slot*8]!,true);
      const slot=frame.poseSlots[target.slot]!;if(slot.sequence===target.sequence)slot.sequenceIndex=-1;
    }
    for(const track of this.tracks) {
      let i=track.entries.length-1;while(i>=0&&track.entries[i]!.delay>0)i--;
      if(i<0)continue;
      const entry=track.entries[i]!,timelines=entry.animation?.sequences??[];
      for(let t=0;t<timelines.length;t++) {
        const timeline=timelines[t]!,slot=frame.poseSlots[timeline.slot]!;
        if(slot.sequence!==timeline.sequence||slot.attachment<0)continue;
        const time=track.times[i]!,key=timeline.timing.locate(time,entry.sequenceCursors[t]);entry.sequenceCursors[t]=key;
        if(key>=0)slot.sequenceIndex=timeline.value(time,key);
      }
    }
    for(const target of this.resetDeforms) {
      frame.resolve(target.slot,skeleton.pose[skeleton.data.slotOffset+target.slot*8]!,true);
      if(frame.poseSlots[target.slot]!.geometry===target.geometry)frame.deform(target.slot)!.fill(0);
    }
    this.resetDeforms.length=0;
    for(const target of this.ownedDeforms) {
      frame.resolve(target.slot,skeleton.pose[skeleton.data.slotOffset+target.slot*8]!,true);
      if(frame.poseSlots[target.slot]!.geometry===target.geometry)frame.deform(target.slot)!.fill(0);
    }
    for(const track of this.tracks)for(const binding of track.deforms) {
      if(frame.poseSlots[binding.slot]!.geometry!==binding.geometry)continue;
      const out=frame.deform(binding.slot)!;
      for(let i=0;i<track.entries.length;i++) {
        const entry=track.entries[i]!,index=binding.timelines[i]!;
        if(entry.delay>0||index<0)continue;
        const timeline=entry.animation!.deforms[index]!,time=track.times[i]!;
        const key=timeline.timing.locate(time,entry.deformCursors[index]);entry.deformCursors[index]=key;
        const alpha=track.contribution(binding.timelines,i);
        if(key>=0)timeline.apply(out,time,key,alpha,entry.additive);
        else if(!binding.lower&&!entry.additive) {
          const retain=i===binding.first?0:1-alpha;
          for(let v=0;v<out.length;v++)out[v]=out[v]!*retain;
        }
      }
    }
  }

  /** Scalar evaluation is also usable without attachment state. */
  applyPose(pose: Float64Array, setup: Float64Array): void {
    for (const channel of this.resetOnce) pose[channel] = setup[channel]!;
    this.resetOnce.clear();
    for (const track of this.tracks) {
      for (let i = 0; i < track.entries.length; i++) {
        const entry = track.entries[i]!;
        track.times[i] = entry.sampleTime();
        track.mixes[i] = i === 0 ? 1 : entry.mix();
      }
      if (track.entries.length === 1) {
        const e = track.entries[0]!;
        if(e.delay===0&&e.alpha===1&&!e.additive&&e.alphaAttachmentThreshold===0) {
          const time=track.times[0]!;
          for(let b=0;b<track.bindings.length;b++) {
            const binding=track.bindings[b]!;
            const index=binding.timelines[0]!,timeline=e.animation!.timelines[index]!;
            const key=timeline.locate(time,e.cursors[index]);e.cursors[index]=key;
            if(key>=0)pose[binding.channel]=timeline.value(time,key);
            else if(!track.lower[b])pose[binding.channel]=setup[binding.channel]!;
          }
          continue;
        }
      }
      for (let b=0;b<track.bindings.length;b++) {
        const binding=track.bindings[b]!,lower=track.lower[b];
        let value=(lower?pose:setup)[binding.channel]!;
        for(let i=0;i<track.entries.length;i++) {
          const entry=track.entries[i]!,index=binding.timelines[i]!;
          if(entry.delay>0||index<0)continue;
          const next=track.entries[i+1],outgoing=next!==undefined&&next.delay===0;
          const alpha=track.contribution(binding.timelines,i,isDiscrete(binding.kind));
          const timeline=entry.animation!.timelines[index]!,time=track.times[i]!;
          const key=timeline.locate(time,entry.cursors[index]);entry.cursors[index]=key;
          if(key<0) {
            if(!lower&&!isDiscrete(binding.kind)&&!entry.additive)
              value=i===binding.first?setup[binding.channel]!:track.blend(b,i,value,setup[binding.channel]!,alpha,false);
            continue;
          }
          const sample=timeline.value(time,key);
          if(isDiscrete(binding.kind)) {
            const threshold=entry.attachmentThreshold;
            if((!outgoing||track.mixes[i+1]!<threshold)&&(binding.kind!=="attachment"||alpha>=entry.alphaAttachmentThreshold))value=sample;
          } else if(entry.additive)value+=(sample-setup[binding.channel]!)*alpha;
          else value=track.blend(b,i,value,sample,alpha,!outgoing);
        }
        pose[binding.channel]=value;
      }
    }
  }
}
