export const DEG = Math.PI / 180;
export const RAD = 180 / Math.PI;

export function wrapAngle(value: number): number {
  return value - 360 * Math.floor((value + 180) / 360);
}

/** Matrices are column-major [a, b, c, d, x, y]. */
export function localToWorld(world: ArrayLike<number>, bone: number, x: number, y: number): [number, number] {
  const i = bone * 6;
  return [world[i]! * x + world[i + 2]! * y + world[i + 4]!,
    world[i + 1]! * x + world[i + 3]! * y + world[i + 5]!];
}

export function worldToLocal(world: ArrayLike<number>, bone: number, x: number, y: number): [number, number] | null {
  const i = bone * 6, a = world[i]!, b = world[i + 1]!, c = world[i + 2]!, d = world[i + 3]!;
  const det = a * d - b * c;
  if (det === 0) return null;
  x -= world[i + 4]!; y -= world[i + 5]!;
  return [(d * x - c * y) / det, (a * y - b * x) / det];
}

/** Recover a local pose in skeleton space, keeping reference signs, shear X and
 * inheritance. A singular parent has no inverse. No instance state is changed. */
export function boneLocalForWorld(parent: ArrayLike<number> | null, world: ArrayLike<number>, reference: ArrayLike<number>): Float64Array | null {
  if (parent && parent[0]! * parent[3]! - parent[1]! * parent[2]! === 0) return null;
  const matrices = new Float64Array(12), local = new Float64Array(reference);
  matrices.set(world);
  if (parent) matrices.set(parent, 6);
  syncBone(0, parent ? 1 : -1, local, matrices, 1, 1, 0, 0);
  return local;
}

/** Compiled bones are parent-first. The root scale applies to every inherit mode. */
export function updateBone(
  i: number, parent: number, pose: Float64Array, world: Float64Array, bases: Float64Array,
  scaleX: number, scaleY: number, x: number, y: number,
): void {
  const p = i * 8, w = i * 6;
  const rotation = pose[p + 2]! * DEG, sx = pose[p + 3]!, sy = pose[p + 4]!;
  const shearX = pose[p + 5]! * DEG, shearY = pose[p + 6]! * DEG;
  const inherit = pose[p + 7]!, local = i * 9;
  let a = 0, b = 0, c = 0, d = 0;
  if (parent < 0 || inherit < 3) {
    // Parent changes need world composition, not another local trigonometric evaluation.
    if (bases[local] !== rotation || bases[local + 1] !== sx || bases[local + 2] !== sy
      || bases[local + 3] !== shearX || bases[local + 4] !== shearY) {
      const ax = rotation + shearX, ay = rotation + Math.PI / 2 + shearY;
      bases[local] = rotation; bases[local + 1] = sx; bases[local + 2] = sy;
      bases[local + 3] = shearX; bases[local + 4] = shearY;
      const cosine = Math.cos(ax), sine = Math.sin(ax);
      bases[local + 5] = cosine * sx; bases[local + 6] = sine * sx;
      bases[local + 7] = (shearX === shearY ? -sine : Math.cos(ay)) * sy;
      bases[local + 8] = (shearX === shearY ? cosine : Math.sin(ay)) * sy;
    }
    a = bases[local + 5]!; b = bases[local + 6]!; c = bases[local + 7]!; d = bases[local + 8]!;
  }
  if (parent < 0) {
    world[w] = a * scaleX; world[w + 1] = b * scaleY;
    world[w + 2] = c * scaleX; world[w + 3] = d * scaleY;
    world[w + 4] = pose[p]! * scaleX + x; world[w + 5] = pose[p + 1]! * scaleY + y;
    return;
  }
  const q = parent * 6;
  let pa = world[q]!, pb = world[q + 1]!, pc = world[q + 2]!, pd = world[q + 3]!;
  world[w + 4] = pa * pose[p]! + pc * pose[p + 1]! + world[q + 4]!;
  world[w + 5] = pb * pose[p]! + pd * pose[p + 1]! + world[q + 5]!;
  if (inherit === 0) {
    world[w] = pa * a + pc * b; world[w + 1] = pb * a + pd * b;
    world[w + 2] = pa * c + pc * d; world[w + 3] = pb * c + pd * d;
    return;
  }
  if (inherit !== 1) {
    pa = scaleX === 0 ? 0 : pa / scaleX; pc = scaleX === 0 ? 0 : pc / scaleX;
    pb = scaleY === 0 ? 0 : pb / scaleY; pd = scaleY === 0 ? 0 : pd / scaleY;
    if (inherit === 2) {
      // Remove orientation/reflection while retaining stretch along the parent's axes.
      const length = Math.hypot(pa, pb);
      let h00 = 0, h01 = 0, h11 = Math.hypot(pc, pd);
      if (length !== 0) {
        const ux = pa / length, uy = pb / length, height = Math.abs(pa * pd - pb * pc) / length;
        h00 = length * ux * ux + height * uy * uy;
        h01 = (length - height) * ux * uy;
        h11 = length * uy * uy + height * ux * ux;
      }
      const na = h00 * a + h01 * b, nc = h00 * c + h01 * d;
      b = h01 * a + h11 * b; d = h01 * c + h11 * d; a = na; c = nc;
    } else {
      const cr = Math.cos(rotation), sr = Math.sin(rotation);
      let ux = pa * cr + pc * sr, uy = pb * cr + pd * sr;
      const length = Math.hypot(ux, uy);
      if (length !== 0) { ux /= length; uy /= length; }
      const sign = inherit === 3 && pa * pd - pb * pc < 0 ? -1 : 1;
      const vx = -uy * sign, vy = ux * sign;
      a = (ux * Math.cos(shearX) + vx * Math.sin(shearX)) * sx;
      b = (uy * Math.cos(shearX) + vy * Math.sin(shearX)) * sx;
      c = (-ux * Math.sin(shearY) + vx * Math.cos(shearY)) * sy;
      d = (-uy * Math.sin(shearY) + vy * Math.cos(shearY)) * sy;
    }
  }
  world[w] = a * scaleX; world[w + 1] = b * scaleY;
  world[w + 2] = c * scaleX; world[w + 3] = d * scaleY;
}

/** Recover constrained local values so a later constraint can use the edited world pose. */
export function syncBone(i: number, parent: number, pose: Float64Array, world: Float64Array,
  scaleX: number, scaleY: number, x: number, y: number): void {
  if (scaleX === 0 || scaleY === 0) return;
  const p = i * 8, w = i * 6, q = parent * 6, mode = pose[p + 7]!;
  let a=world[w]!, b=world[w+1]!, c=world[w+2]!, d=world[w+3]!;
  const sx = pose[p + 3]! < 0 ? -1 : 1, sy = pose[p + 4]! < 0 ? -1 : 1;
  if(parent>=0 && mode===0) {
    // Ordinary inheritance cancels the instance transform in the parent inverse.
    const pa=world[q]!,pb=world[q+1]!,pc=world[q+2]!,pd=world[q+3]!,det=pa*pd-pb*pc;
    if(det===0)return;
    const dx=world[w+4]!-world[q+4]!,dy=world[w+5]!-world[q+5]!;
    pose[p]=(pd*dx-pc*dy)/det;pose[p+1]=(pa*dy-pb*dx)/det;
    const na=(pd*a-pc*b)/det,nc=(pd*c-pc*d)/det;
    b=(pa*b-pb*a)/det;d=(pa*d-pb*c)/det;a=na;c=nc;
  } else {
    a /= scaleX; b /= scaleY; c /= scaleX; d /= scaleY;
    let pa = 1, pb = 0, pc = 0, pd = 1;
    if (parent < 0) { pose[p] = (world[w + 4]! - x) / scaleX; pose[p + 1] = (world[w + 5]! - y) / scaleY; }
    else {
      pa = world[q]! / scaleX; pb = world[q + 1]! / scaleY;
      pc = world[q + 2]! / scaleX; pd = world[q + 3]! / scaleY;
      const det = pa * pd - pb * pc;
      if (det === 0) return;
      const dx = (world[w + 4]! - world[q + 4]!) / scaleX, dy = (world[w + 5]! - world[q + 5]!) / scaleY;
      pose[p] = (pd * dx - pc * dy) / det; pose[p + 1] = (pa * dy - pb * dx) / det;
    }
    if (parent >= 0 && mode >= 3) {
      const det = pa * pd - pb * pc;
      if (det === 0) return;
      const handed = mode === 3 && det < 0 ? -1 : 1;
      const ax = Math.atan2(b * sx, a * sx), direction = ax - handed * pose[p + 5]! * DEG;
      const ux = Math.cos(direction), uy = Math.sin(direction);
      pose[p + 2] = Math.atan2((pa * uy - pb * ux) / det, (pd * ux - pc * uy) / det) * RAD;
      pose[p + 3] = Math.hypot(a, b) * sx; pose[p + 4] = Math.hypot(c, d) * sy;
      pose[p + 6] = wrapAngle(handed * (Math.atan2(d * sy, c * sy) - direction) * RAD - 90);
      return;
    }
    if (parent >= 0 && mode !== 1) {
      if (mode === 2) {
        const length = Math.hypot(pa, pb);
        if (length === 0) return;
        const ux = pa / length, uy = pb / length, height = Math.abs(pa * pd - pb * pc) / length;
        pa = length * ux * ux + height * uy * uy; pc = pb = (length - height) * ux * uy;
        pd = length * uy * uy + height * ux * ux;
      }
      const det = pa * pd - pb * pc;
      if (det === 0) return;
      const na = (pd * a - pc * b) / det, nc = (pd * c - pc * d) / det;
      b = (pa * b - pb * a) / det; d = (pa * d - pb * c) / det; a = na; c = nc;
    }
  }
  pose[p + 2] = Math.atan2(b * sx, a * sx) * RAD - pose[p + 5]!;
  pose[p + 3] = Math.hypot(a, b) * sx; pose[p + 4] = Math.hypot(c, d) * sy;
  pose[p + 6] = wrapAngle(Math.atan2(d * sy, c * sy) * RAD - pose[p + 2]! - 90);
}
