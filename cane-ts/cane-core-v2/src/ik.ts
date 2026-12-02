import { DEG, RAD, wrapAngle } from "./math.js";
import type { Skeleton } from "./skeleton.js";

export interface Ik {
  kind: "ik";
  name: string; bones: readonly number[]; target: number;
  mix?: number; bend?: number; softness?: number; compress?: boolean; stretch?: boolean;
  /** 0: unchanged, 1: preserve aspect ratio, 2: preserve area. */
  scaleY?: 0 | 1 | 2;
}

function scaleBone(pose: Float64Array, p: number, factor: number, mode: number): void {
  pose[p + 3] = pose[p + 3]! * factor;
  if (mode === 1) pose[p + 4] = pose[p + 4]! * factor;
  else if (mode === 2 && factor !== 0) pose[p + 4] = pose[p + 4]! / factor;
}

/** Invert the effective inherited basis, excluding this bone's local transform. */
function targetInParent(s: Skeleton, bone: number, tx: number, ty: number): [number, number] | null {
  const p = bone * 8, w = bone * 6, pose = s.working, world = s.world;
  const a = world[w]!, b = world[w + 1]!, c = world[w + 2]!, d = world[w + 3]!;
  const det = a * d - b * c;
  if (det === 0) return null;
  const dx = tx - world[w + 4]!, dy = ty - world[w + 5]!;
  const parent=s.data.parents[bone]!,inherit=pose[p+7]!;
  // Ordinary inheritance already supplies the effective basis; avoid undoing
  // this bone's world matrix and rebuilding the same parent basis with trig.
  if(parent<0||inherit===1)return [dx/s.scaleX,dy/s.scaleY];
  if(inherit===0) {
    const q=parent*6,pa=world[q]!,pb=world[q+1]!,pc=world[q+2]!,pd=world[q+3]!;
    const parentDet=pa*pd-pb*pc;
    return parentDet===0?null:[(pd*dx-pc*dy)/parentDet,(pa*dy-pb*dx)/parentDet];
  }
  const lx = (d * dx - c * dy) / det, ly = (a * dy - b * dx) / det;
  const ax = (pose[p + 2]! + pose[p + 5]!) * DEG, ay = (pose[p + 2]! + pose[p + 6]! + 90) * DEG;
  return [Math.cos(ax) * pose[p + 3]! * lx + Math.cos(ay) * pose[p + 4]! * ly,
    Math.sin(ax) * pose[p + 3]! * lx + Math.sin(ay) * pose[p + 4]! * ly];
}

function one(s: Skeleton, bone: number, tx: number, ty: number, mix: number, compress: boolean, stretch: boolean, scaleY: number): void {
  const p = bone * 8, pose = s.working, target = targetInParent(s, bone, tx, ty);
  if (!target) return;
  let [x, y] = target;
  let angle = Math.atan2(y, x) * RAD - pose[p + 5]! - (pose[p + 3]! < 0 ? 180 : 0);
  if (pose[p + 7]! >= 3) {
    const parent = s.data.parents[bone]!, w = bone * 6, q = parent * 6;
    if (parent >= 0 && s.scaleX !== 0 && s.scaleY !== 0) {
      const a = s.world[q]! / s.scaleX, b = s.world[q + 1]! / s.scaleY;
      const c = s.world[q + 2]! / s.scaleX, d = s.world[q + 3]! / s.scaleY;
      const det = a * d - b * c;
      if (det === 0) return;
      x = (tx - s.world[w + 4]!) / s.scaleX; y = (ty - s.world[w + 5]!) / s.scaleY;
      const sign = pose[p + 7] === 3 && det < 0 ? -1 : 1;
      const direction = Math.atan2(y, x) - sign * pose[p + 5]! * DEG - (pose[p + 3]! < 0 ? Math.PI : 0);
      const ux = Math.cos(direction), uy = Math.sin(direction);
      angle = Math.atan2((a * uy - b * ux) / det, (d * ux - c * uy) / det) * RAD;
    }
  }
  pose[p + 2] = pose[p + 2]! + wrapAngle(angle - pose[p + 2]!) * mix;
  if (compress || stretch) {
    const length = s.data.lengths[bone]! * Math.abs(pose[p + 3]!), distance = Math.hypot(x, y);
    if (length > 0 && ((compress && distance < length) || (stretch && distance > length)))
      scaleBone(pose, p, 1 + (distance / length - 1) * mix, scaleY);
  }
  s.updateBone(bone);
}

function two(s: Skeleton, bone: number, child: number, tx: number, ty: number, mix: number, bend: number, softness: number, stretch: boolean, scaleY: number): void {
  const pose = s.working, p = bone * 8, c = child * 8;
  const target = targetInParent(s, bone, tx, ty);
  if (!target) return;
  let [x, y] = target;
  const sx = pose[p + 3]!, sy = pose[p + 4]!, childLength = s.data.lengths[child]! * pose[c + 3]!;
  const uniform = Math.abs(Math.abs(sx) - Math.abs(sy)) < 1e-8;
  if (!uniform || stretch) pose[c + 1] = 0;
  const ox = sx * pose[c]!, oy = sy * pose[c + 1]!;
  const length1 = oy === 0 ? Math.abs(ox) : Math.hypot(ox, oy), length2 = Math.abs(sx * childLength);
  if (length1 === 0) {
    s.updateBone(child); one(s, child, tx, ty, mix, false, stretch, scaleY); return;
  }
  let distance = Math.hypot(x, y);
  if (childLength === 0) {
    const angle = (Math.atan2(y, x) - Math.atan2(oy, ox)) * RAD;
    pose[p + 2] = pose[p + 2]! + wrapAngle(angle - pose[p + 2]!) * mix;
    pose[p + 5] = 0; pose[p + 6] = 0;
    if (stretch && uniform && distance > length1) scaleBone(pose, p, 1 + (distance / length1 - 1) * mix, scaleY);
    s.updateBone(bone); s.updateBone(child); return;
  }
  softness *= Math.abs(sx) * (1 + Math.abs(pose[c + 3]!)) / 2;
  if (softness > 0 && distance > length1 + length2 - softness) {
    const u = (distance - length1 - length2 + softness) / (2 * softness);
    const softened = u >= 1 ? length1 + length2 : distance - softness * u * u;
    x *= softened / distance; y *= softened / distance; distance = softened;
  }
  let vx: number, vy: number, childAngle: number;
  if (uniform) {
    const cosine = Math.max(-1, Math.min(1, (distance * distance - length1 * length1 - length2 * length2) / (2 * length1 * length2)));
    if (Math.abs(bend) === 1 && cosine > -1 && cosine < 1) {
      // Rotate the first segment directly; only the final joint angles need atan2.
      const sine = Math.sqrt(1 - cosine * cosine) * bend;
      vx = (ox * cosine - oy * sine) * length2 / length1;
      vy = (oy * cosine + ox * sine) * length2 / length1;
    } else {
      const direction = Math.atan2(oy, ox) + Math.acos(cosine) * bend;
      vx = Math.cos(direction) * length2; vy = Math.sin(direction) * length2;
    }
    childAngle = Math.atan2(vy / (sy * childLength), vx / (sx * childLength));
    if (stretch && softness === 0 && distance > length1 + length2) {
      scaleBone(pose, p, 1 + (distance / (length1 + length2) - 1) * mix, scaleY);
    }
  } else {
    // A circle intersects the endpoint ellipse: solve for cos(child rotation).
    const a = sx * childLength, b = sy * childLength;
    const qa = a * a - b * b, qb = 2 * ox * a, qc = ox * ox + b * b - distance * distance;
    const discriminant = qb * qb - 4 * qa * qc;
    let cosine = NaN;
    if (discriminant >= 0) {
      const root = Math.sqrt(discriminant), q = -0.5 * (qb + (qb < 0 ? -root : root));
      const c1 = q / qa, c2 = q === 0 ? -qb / (2 * qa) : qc / q;
      if (Math.abs(c1) <= 1) cosine = c1;
      if (Math.abs(c2) <= 1 && (!Number.isFinite(cosine) || Math.abs(ox + a * c2) < Math.abs(ox + a * cosine))) cosine = c2;
    }
    if (!Number.isFinite(cosine)) {
      const candidates = [-1, 1, Math.max(-1, Math.min(1, -qb / (2 * qa)))];
      let error = Infinity;
      for (const candidate of candidates) {
        const radius = Math.hypot(ox + a * candidate, b * Math.sqrt(1 - candidate * candidate));
        const e = Math.abs(radius - distance);
        if (e < error) { error = e; cosine = candidate; }
      }
    }
    const sine = Math.sqrt(Math.max(0, 1 - cosine * cosine)) * bend * Math.sign(ox * b);
    vx = a * cosine; vy = b * sine; childAngle = Math.atan2(sine, cosine);
  }
  const parentAngle = (Math.atan2(y, x) - Math.atan2(oy + vy, ox + vx)) * RAD;
  pose[p + 2] = pose[p + 2]! + wrapAngle(parentAngle - pose[p + 2]!) * mix;
  pose[p + 5] = 0; pose[p + 6] = 0;
  pose[c + 2] = pose[c + 2]! + wrapAngle(childAngle * RAD - pose[c + 5]! - pose[c + 2]!) * mix;
  s.updateBone(bone); s.updateBone(child);
}

function tip(s: Skeleton, bone: number): [number,number] {
  const w=bone*6,length=s.data.lengths[bone]!;
  return [s.world[w+4]!+s.world[w]!*length,s.world[w+5]!+s.world[w+1]!*length];
}

function chain(s: Skeleton, ik: Ik, o: number, tx: number, ty: number): void {
  const bones=ik.bones,last=bones[bones.length-1]!,root=bones[0]!,rx=s.world[root*6+4]!,ry=s.world[root*6+5]!;
  let reach=0;
  for(let i=0;i<bones.length;i++) {
    const b=bones[i]!,p=b*8;s.ikPose[i*3]=s.working[p+2]!;s.ikPose[i*3+1]=s.working[p+3]!;s.ikPose[i*3+2]=s.working[p+4]!;
    const next=bones[i+1],end=next===undefined?tip(s,last):[s.world[next*6+4]!,s.world[next*6+5]!];
    reach+=Math.hypot(end[0]!-s.world[b*6+4]!,end[1]!-s.world[b*6+5]!);
  }
  const distance=Math.hypot(tx-rx,ty-ry),softness=s.working[o+2]!;
  if(softness>0&&distance>reach-softness&&distance>0) {
    const u=(distance-reach+softness)/(2*softness),falloff=Math.max(0,1-u);
    const softDistance=distance-softness*(u-(1-falloff*falloff)*.5);
    tx=rx+(tx-rx)*softDistance/distance;ty=ry+(ty-ry)*softDistance/distance;
  }
  if(reach>0&&(s.working[o+3]!==0&&distance<reach||s.working[o+4]!==0&&distance>reach)) {
    scaleBone(s.working,root*8,distance/reach,s.working[o+5]!);for(const b of bones)s.updateBone(b);
  }
  const tolerance=Math.max(reach*1e-5,1e-6)**2;
  const error=()=>{const [x,y]=tip(s,last);return (x-tx)**2+(y-ty)**2;};
  const end=tip(s,last),collinear=bones.slice(1).every(b=>Math.abs((s.world[b*6+4]!-rx)*(end[1]-ry)-(s.world[b*6+5]!-ry)*(end[0]-rx))<=reach*reach*1e-10);
  if(collinear&&distance<reach&&error()>tolerance) {
    const p=bones[1]!*8+2;s.working[p]=s.working[p]!+5*Math.sign(s.working[o+1]!);
    for(let i=1;i<bones.length;i++)s.updateBone(bones[i]!);
  }
  for(let iteration=0;iteration<128;iteration++) {
    const before=error();if(before<=tolerance)break;
    for(let i=bones.length-1;i>=0;i--) {
      const b=bones[i]!,end=tip(s,last),p=b*8+2,original=s.working[p]!,oldError=error();
      // World-space derivative also handles inheritance that changes the effective basis.
      s.working[p]=original+.001;for(let j=i;j<bones.length;j++)s.updateBone(bones[j]!);
      const moved=tip(s,last),dx=(moved[0]-end[0])/.001,dy=(moved[1]-end[1])/.001;
      const length=dx*dx+dy*dy;
      let delta=length===0?0:Math.max(-45,Math.min(45,((tx-end[0])*dx+(ty-end[1])*dy)/length));
      let accepted=false;
      for(let attempt=0;attempt<6;attempt++) {
        s.working[p]=original+delta;for(let j=i;j<bones.length;j++)s.updateBone(bones[j]!);
        if(error()<oldError){accepted=true;break;}delta*=.5;
      }
      if(!accepted){s.working[p]=original;for(let j=i;j<bones.length;j++)s.updateBone(bones[j]!);}
    }
    if(before-error()<=tolerance*1e-4)break;
  }
  const mix=s.working[o]!;
  if(mix!==1)for(let i=0;i<bones.length;i++) {
    const b=bones[i]!,p=b*8,original=s.ikPose[i*3]!;
    s.working[p+2]=original+wrapAngle(s.working[p+2]!-original)*mix;
    for(let axis=0;axis<2;axis++){const initial=s.ikPose[i*3+1+axis]!;s.working[p+3+axis]=initial+(s.working[p+3+axis]!-initial)*mix;}
    s.updateBone(b);
  }
}

export function solveIk(s: Skeleton, ik: Ik, offset: number): void {
  const mix = s.working[offset]!;
  if (mix === 0) return;
  const target = ik.target * 6, tx = s.world[target + 4]!, ty = s.world[target + 5]!;
  const stretch = s.working[offset + 4] !== 0, scaleY = s.working[offset + 5]!;
  if(ik.bones.length>2)chain(s,ik,offset,tx,ty);
  else if(ik.bones.length===1)one(s,ik.bones[0]!,tx,ty,mix,s.working[offset+3]!==0,stretch,scaleY);
  else two(s,ik.bones[0]!,ik.bones[1]!,tx,ty,mix,s.working[offset+1]!,s.working[offset+2]!,stretch,scaleY);
}
