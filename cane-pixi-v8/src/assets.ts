import { decode, load, type RuntimeAsset, type TextureData } from "@cane-runtime/core";
import { Assets, loadTextures, type Texture } from "pixi.js";

// Native asynchronous image decoding avoids starting two JS workers for an atlas.
Assets.loader.parsers.push({...loadTextures, id: "cane", name: "cane",
  config: {...loadTextures.config, preferWorkers: false}, test: () => false});

/** Texture ownership stays with Pixi Assets. Instances share the loaded resources. */
export async function loadAsset(url: string): Promise<{asset: RuntimeAsset; textures: Texture[]}> {
  let resources!: (value: {textures: readonly TextureData[]; base: URL}) => void;
  const metadata = new Promise<{textures: readonly TextureData[]; base: URL}>(resolve => { resources = resolve; });
  const initialized = Assets.init();
  const document = fetch(url).then(async response => {
    if (!response.ok) throw new Error(`${response.status} loading ${url}`);
    const base = new URL(response.url || url, globalThis.location?.href);
    let input: string | Uint8Array, announced = false;
    if (response.body && (base.pathname.endsWith(".json") || response.headers.get("content-type")?.includes("json"))) {
      const reader = response.body.getReader(), decoder = new TextDecoder();
      const prefix = '{"version":2,"model":{"textures":';
      let text = "";
      try {
        for (;;) {
          const {value, done} = await reader.read();
          text += decoder.decode(value, {stream: !done});
          if (done) break;
          if (!announced && text.startsWith(prefix)) {
            const end = text.indexOf('],"name":', prefix.length);
            if (end >= 0) {
              resources({textures: JSON.parse(text.slice(prefix.length, end + 1)), base});
              announced = true;
            }
          }
        }
      } finally { reader.releaseLock(); }
      input = text;
    } else {
      const bytes = new Uint8Array(await response.arrayBuffer());
      input = bytes[0] === 67 ? bytes : new TextDecoder().decode(bytes);
    }
    const result = decode(input);
    if (!announced) resources({textures: result.model.textures, base});
    return result;
  });
  const wrap = {clamp: "clamp-to-edge", repeat: "repeat", mirror: "mirror-repeat"} as const;
  // Exported JSON exposes textures in its first chunk, overlapping both downloads.
  const images = Promise.all([metadata, initialized]).then(([{textures, base}]) => Promise.all(textures.map(texture => Assets.load<Texture>({
    src: new URL(texture.path, base).href,
    ...(loadTextures.test!(texture.path) ? {parser: "cane"} : {}),
    data: {
      alphaMode: texture.alphaMode === "premultiplied" ? "premultiplied-alpha" : "premultiply-alpha-on-upload",
      minFilter: texture.minFilter, magFilter: texture.magFilter,
      autoGenerateMipmaps: texture.mipmapFilter !== null, mipmapFilter: texture.mipmapFilter ?? "nearest",
      addressModeU: wrap[texture.wrapU], addressModeV: wrap[texture.wrapV],
    },
  }))));
  const [textures, asset] = await Promise.all([images, document.then(async document => {
    await initialized;
    await new Promise(resolve => setTimeout(resolve, 0));
    return load(document);
  })]);
  return {asset, textures};
}
