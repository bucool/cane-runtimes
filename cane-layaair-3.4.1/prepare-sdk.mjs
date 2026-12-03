import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const sdk = process.env.LAYAAIR_SDK;
if (!sdk) throw new Error("Set LAYAAIR_SDK to LayaAir 3.4.1's resources/engine directory.");
await mkdir(new URL(".generated/", import.meta.url), { recursive: true });
await copyFile(resolve(sdk, "types/LayaAir.d.ts"), new URL(".generated/LayaAir.d.ts", import.meta.url));
