import { readBuffer } from "./binary.js";
import type { EncodedBuffer } from "./format.js";

const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
const digits = new Uint8Array(128);
for (let i = 0; i < alphabet.length; i++) digits[alphabet.charCodeAt(i)] = i;

/** No DOM or Node dependency; use the native decoder when available. */
function fromBase64(text: string): Uint8Array {
  if (text.length % 4 || !/^[A-Za-z0-9+/]*={0,2}$/.test(text)) throw new Error("Invalid runtime Base64 buffer");
  const native = (Uint8Array as typeof Uint8Array & {fromBase64?: (text: string) => Uint8Array}).fromBase64;
  if (native) return native(text);
  const padding = text.endsWith("==") ? 2 : text.endsWith("=") ? 1 : 0;
  const bytes = new Uint8Array(text.length / 4 * 3 - padding);
  for (let i = 0, at = 0; i < text.length; i += 4) {
    const n = digits[text.charCodeAt(i)]! << 18 | digits[text.charCodeAt(i + 1)]! << 12 |
      digits[text.charCodeAt(i + 2)]! << 6 | digits[text.charCodeAt(i + 3)]!;
    bytes[at++] = n >>> 16;
    if (at < bytes.length) bytes[at++] = n >>> 8;
    if (at < bytes.length) bytes[at++] = n;
  }
  return bytes;
}

export function readJsonBuffer(buffer: EncodedBuffer): Float64Array | Float32Array | Uint32Array {
  const bytes = fromBase64(buffer.data);
  return readBuffer(bytes, new DataView(bytes.buffer, bytes.byteOffset, bytes.length), 0,
    {...buffer, offset: 0, bytes: bytes.length});
}
