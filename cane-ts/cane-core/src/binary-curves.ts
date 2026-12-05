function check(valid: unknown): asserts valid {
  if (!valid)
    throw new Error("Invalid or truncated runtime curves");
}
/** Expand exact predictions once; frame sampling keeps its original f64 tables. */
export function readCurves(bytes: Uint8Array, view: DataView, start: number, end: number, length: number): Float64Array {
  check(start + 8 <= end);
  const segments = view.getUint32(start, true), timeInfo = view.getUint32(start + 4, true), timeCount = timeInfo >>> 1, timeWidth = timeInfo & 1 ? 8 : 4, timeStart = start + 8;
  check(timeStart + timeCount * timeWidth <= end);
  const times = new (timeWidth === 4 ? Float32Array : Float64Array)(bytes.buffer as ArrayBuffer, bytes.byteOffset + timeStart, timeCount), width = timeCount <= 256 ? 1 : timeCount <= 65536 ? 2 : 4;
  let pos = timeStart + timeCount * timeWidth;
  function uint() {
    const a = bytes[pos++]!;
    if (a < 128) return a;
    const b = bytes[pos++]!, low = (a & 127) | ((b & 127) << 7);
    if (b < 128) return low;
    const c = bytes[pos++]!, mid = low | ((c & 127) << 14);
    if (c < 128) return mid;
    const d = bytes[pos++]!, high = mid | ((d & 127) << 21);
    if (d < 128) return high;
    const last = bytes[pos++]!;
    check(last < 16 && pos <= end);
    return (high | (last << 28)) >>> 0;
  }
  check(segments <= end - pos);
  const plan = new Uint32Array(segments), offsets = new Uint32Array(segments + 1);
  let total = 0, flagCount = 0;
  for (let s = 0; s < segments; s++) {
    const code = plan[s] = uint(), count = code >>> 2;
    check((code & 3) < 3);
    if ((code & 3) === 2) {
      check(count < s);
      total += offsets[count + 1]! - offsets[count]!;
    }
    else {
      flagCount += count;
      total += count * ((code & 1) ? 9 : 3);
    }
    check(total <= length);
    offsets[s + 1] = total;
  }
  check(total === length && pos + flagCount <= end);
  let flag = pos;
  pos += flagCount;
  const out = new Float64Array(length), bits = new Uint32Array(1), float = new Float32Array(bits.buffer);
  for (let s = 0; s < segments; s++) {
    const count = plan[s]! >>> 2, offset = offsets[s]!;
    if ((plan[s]! & 3) === 2) {
      out.copyWithin(offset, offsets[count]!, offsets[count + 1]!);
      continue;
    }
    const stride = plan[s]! & 1 ? 8 : 2, base = offset + count;
    for (let i = 0; i < count; i++) {
      check(pos + width <= end);
      const t = width === 1 ? bytes[pos]! : width === 2 ? view.getUint16(pos, true) : view.getUint32(pos, true);
      pos += width;
      check(t < timeCount);
      out[offset + i] = times[t]!;
      const flags = bytes[flag + i]!;
      check((flags & 128) === 0);
      const kind = flags >> 3 & 3;
      let value = kind === 2 ? 1 : 0;
      if (kind === 0) {
        value = view.getFloat32(pos, true);
        pos += 4;
      }
      else if (kind === 3) {
        value = view.getFloat64(pos, true);
        pos += 8;
      }
      out[base + i * stride] = value;
    }
    for (let i = 0; i < count; i++) {
      const f = bytes[flag++]!, mode = f & 7, at = base + i * stride, slope = stride === 2 ? at + 1 : at + 5;
      if (mode === 0)
        continue;
      if (mode === 2) {
        out[slope] = view.getFloat64(pos, true);
        pos += 8;
        continue;
      }
      if (mode === 5) {
        check(stride === 8);
        for (let j = 1; j < 8; j++) {
          out[at + j] = view.getFloat64(pos, true);
          pos += 8;
        }
        continue;
      }
      check(i + 1 < count);
      const dt = out[offset + i + 1]! - out[offset + i]!, dv = out[at + stride]! - out[at]!;
      if (mode === 1) {
        out[slope] = dv / dt;
        continue;
      }
      check(stride === 8 && (mode === 3 || mode === 4));
      let n = uint();
      bits[0] = 0x3e800000 + ((n >>> 1) ^ -(n & 1));
      const x1 = float[0]!;
      n = uint();
      bits[0] = 0x3f400000 + ((n >>> 1) ^ -(n & 1));
      const x2 = float[0]!;
      let u = 0, v = 0;
      if (!(f & 32)) {
        u = view.getFloat32(pos, true);
        pos += 4;
      }
      if (!(f & 64)) {
        v = view.getFloat32(pos, true);
        pos += 4;
      }
      const y1 = mode === 3 ? u * dv : u, y2 = mode === 3 ? v * dv : dv + v;
      out[at + 1] = (x1 >= 0 && x1 <= 1 && x2 >= 0 && x2 <= 1 ? 1 : -1) / dt;
      out[at + 2] = 3 * x1;
      out[at + 3] = 3 * x2 - 6 * x1;
      out[at + 4] = 1 + 3 * x1 - 3 * x2;
      out[at + 5] = 3 * y1;
      out[at + 6] = 3 * y2 - 6 * y1;
      out[at + 7] = dv + 3 * y1 - 3 * y2;
    }
  }
  check(pos === end);
  return out;
}
