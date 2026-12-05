// RFC 1951. The indexed payload starts at byte 8 so its typed views stay aligned.
function check(ok: unknown): asserts ok {
  if (!ok) throw new Error("Invalid compressed Cane animation");
}

function huffman(lengths: number[], complete = false) {
  const width = Math.max(...lengths), table = new Uint16Array(1 << width);
  const counts = new Uint16Array(16), next = new Uint16Array(16);
  for (const n of lengths) if (n) counts[n]!++;
  let code = 0;
  for (let n = 1; n <= width; n++) {
    code = (code + counts[n - 1]!) << 1;
    next[n] = code;
  }
  const used = code + counts[width]!;
  check(used === table.length || (!complete && width <= 1 && used <= 1));
  lengths.forEach((n, symbol) => {
    if (!n) return;
    let c = next[n]!++, reversed = 0;
    for (let i = 0; i < n; i++, c >>>= 1) reversed = (reversed << 1) | (c & 1);
    for (let i = reversed; i < table.length; i += 1 << n) table[i] = (symbol << 4) | n;
  });
  return table;
}

const fixed = huffman(Array.from({length: 288}, (_, i) => i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8));
const fixedDistances = huffman(Array(32).fill(5));
const order = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];

export function inflateIndexed(input: Uint8Array, size: number): Uint8Array<ArrayBuffer> {
  check(size >= 12 && size <= 256 * 1024 * 1024 && size <= input.length * 1032);
  const out = new Uint8Array(8 + size);
  const view = new DataView(input.buffer, input.byteOffset, input.length);
  let bit = 0, at = 8;
  function peek() {
    const i = Math.floor(bit / 8);
    if (i + 4 <= input.length) return view.getUint32(i, true) >>> (bit & 7);
    check(i < input.length);
    const word = input[i]! | input[i + 1]! << 8 | input[i + 2]! << 16;
    return word >>> (bit & 7);
  }
  function bits(n: number) {
    const v = peek() & ((1 << n) - 1);
    bit += n;
    return v;
  }
  function symbol(table: Uint16Array) {
    const entry = table[peek() & (table.length - 1)]!;
    check(entry);
    bit += entry & 15;
    return entry >>> 4;
  }
  let last;
  do {
    last = bits(1);
    const type = bits(2);
    if (type === 0) {
      bit = Math.ceil(bit / 8) * 8;
      const n = bits(16);
      const inverse = bits(16), start = bit / 8;
      check((n ^ inverse) === 65535 && at + n <= out.length && start + n <= input.length);
      out.set(input.subarray(start, start + n), at);
      at += n; bit += n * 8;
      continue;
    }
    check(type !== 3);
    let literals = fixed, distances = fixedDistances;
    if (type === 2) {
      const nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
      check(nl <= 286 && nd <= 30);
      const alphabet = Array<number>(19).fill(0);
      for (let i = 0; i < nc; i++) alphabet[order[i]!] = bits(3);
      const codes = huffman(alphabet, true), lengths: number[] = [];
      while (lengths.length < nl + nd) {
        const s = symbol(codes);
        if (s < 16) { lengths.push(s); continue; }
        check(s !== 16 || lengths.length);
        const repeat = s === 16 ? bits(2) + 3 : s === 17 ? bits(3) + 3 : bits(7) + 11;
        check(lengths.length + repeat <= nl + nd);
        const value = s === 16 ? lengths[lengths.length - 1]! : 0;
        for (let i = 0; i < repeat; i++) lengths.push(value);
      }
      check(lengths[256]);
      literals = huffman(lengths.slice(0, nl)); distances = huffman(lengths.slice(nl));
    }
    for (;;) {
      const s = symbol(literals);
      if (s === 256) break;
      if (s < 256) { check(at < out.length); out[at++] = s; continue; }
      const i = s - 257, le = (i >>> 2) - 1;
      check(i <= 28);
      const count = i < 8 ? i + 3 : i === 28 ? 258 : 3 + ((4 + (i & 3)) << le) + bits(le);
      const d = symbol(distances), de = (d >>> 1) - 1;
      check(d < 30);
      const distance = d < 4 ? d + 1 : 1 + ((2 + (d & 1)) << de) + bits(de);
      check(distance <= at - 8 && at + count <= out.length);
      for (let end = at + count; at < end; at++) out[at] = out[at - distance]!;
    }
  } while (!last);
  check(at === out.length && Math.ceil(bit / 8) === input.length);
  return out;
}
