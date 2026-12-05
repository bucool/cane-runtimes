import type { RuntimeDocument } from "./format.js";
import { readMetadata, type BinaryView } from "./binary-model.js";
import { readCurves } from "./binary-curves.js";
import { inflateIndexed } from "./inflate.js";
export const types = {f64: Float64Array, f32: Float32Array, u32: Uint32Array};
const encodings = {...types, u8: Uint8Array, u16: Uint16Array};
function check(valid: unknown): asserts valid {
  if (!valid) throw new Error("Invalid or truncated Cane runtime binary");
}
const integer = (n: number) => Number.isSafeInteger(n) && n >= 0;

/** Indexed records followed by losslessly packed numeric buffers. */
export function readBinary(input: ArrayBuffer | Uint8Array): RuntimeDocument {
  let bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
  check(bytes.length >= 16 && bytes.subarray(0, 8).every((v, i) => v === "CANE2IDX".charCodeAt(i)));
  if (bytes.byteOffset % 8) bytes = Uint8Array.from(bytes);
  let view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length);
  if (view.getUint32(8, true) === 0xffffffff) {
    bytes = inflateIndexed(bytes.subarray(16), view.getUint32(12, true));
    view = new DataView(bytes.buffer);
  }
  check(bytes.length >= 20);
  const dictionaryEnd = 20 + view.getUint32(8, true), limit = dictionaryEnd + view.getUint32(12, true);
  const bodyStart = Math.ceil(limit / 8) * 8, bodyLength = view.getUint32(16, true);
  check(bodyStart + bodyLength === bytes.length);
  const strings: string[] = JSON.parse(new TextDecoder("utf-8", {fatal:true}).decode(bytes.subarray(20, dictionaryEnd)));
  check(Array.isArray(strings) && strings.every(s => typeof s === "string"));
  const metadata = readMetadata(bytes, view, dictionaryEnd, limit, strings);
  const buffers = metadata.buffers.map(b => ({type: b.type, data: readBuffer(bytes, view, bodyStart, b)}));
  return {version: 2, model: metadata.model, buffers};
}

/** The same numeric blocks are carried by binary views and JSON Base64 strings. */
export function readBuffer(bytes: Uint8Array, view: DataView, base: number, b: BinaryView): Float64Array | Float32Array | Uint32Array {
  const bodyLength = bytes.length - base;
  const Type = types[b.type];
  check(Type && integer(b.offset) && integer(b.length));
  let data: Float64Array | Float32Array | Uint32Array;
  if (b.encoding === "packed" || b.encoding === "curves") {
    check(b.type === "f64" && integer(b.bytes!) && b.offset + b.bytes! <= bodyLength);
    const start = base + b.offset, end = start + b.bytes!;
    check(b.encoding !== "curves" || b.offset % 8 === 0);
    data = b.encoding === "curves" ? readCurves(bytes, view, start, end, b.length) : readPacked(bytes, view, start, end, b.length);
  } else {
    const Encoded = encodings[b.encoding];
    check(Encoded && (b.type === b.encoding || b.type === "f64" && b.encoding === "f32" ||
      b.type === "u32" && (b.encoding === "u8" || b.encoding === "u16")));
    const width = Encoded.BYTES_PER_ELEMENT;
    check(b.offset % width === 0 && b.offset + b.length * width <= bodyLength);
    check(!b.bytes || b.bytes === b.length * width);
    const encoded = new Encoded(bytes.buffer as ArrayBuffer, bytes.byteOffset + base + b.offset, b.length);
    data = encoded instanceof Type ? encoded : new Type(encoded);
  }
  return data;
}

function readPacked(bytes: Uint8Array, view: DataView, start: number, end: number, length: number): Float64Array {
  const mask = Math.ceil(length / 4);
  check(start + mask <= end);
  const data = new Float64Array(length); let pos = start + mask;
  for (let i = 0; i < length; i++) {
    const tag = bytes[start + (i >>> 2)]! >> ((i & 3) * 2) & 3;
    if (tag === 1) data[i] = 1;
    else if (tag === 2) { data[i] = view.getFloat32(pos,true); pos += 4; }
    else if (tag === 3) { data[i] = view.getFloat64(pos,true); pos += 8; }
  }
  check(pos === end);
  return data;
}
