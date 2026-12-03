const { readFile } = require("node:fs/promises");
const { basename, dirname, extname, resolve } = require("node:path");
const { pathToFileURL } = require("node:url");
const db = (method, ...args) => Editor.Message.request("asset-db", method, ...args);

async function folder(url) {
  if (await db("query-asset-info", url)) return;
  const parent = url.slice(0, url.lastIndexOf("/"));
  if (parent !== "db://assets") await folder(parent);
  await db("create-asset", url, null);
}

async function importFile(file, destination) {
  const { load } = await import(pathToFileURL(resolve(__dirname, "core.mjs")).href);
  const bytes = await readFile(file), binary = extname(file).toLowerCase() !== ".json";
  const runtime = load(binary ? new Uint8Array(bytes) : bytes.toString("utf8"));
  const name = basename(file, extname(file));
  destination ??= `db://assets/Cane/${name}`;
  if (!destination.startsWith("db://assets/")) throw new Error("Import destination must be inside project assets");
  // Read every source before changing the destination so a missing page cannot leave a partial import.
  const pages = await Promise.all(runtime.textures.map(async texture => {
    const path = texture.path.replaceAll("\\", "/");
    if (path.startsWith("/") || path.split("/").includes("..") || path.includes(":"))
      throw new Error(`Texture path must be relative to the export: ${path}`);
    return { path, bytes: await readFile(resolve(dirname(file), path)), metadata: texture };
  }));
  const effect = await db("query-asset-info", "db://cane-runtime/cane.effect");
  if (!effect) throw new Error("Cane effect has not been imported");
  const script = await db("query-asset-info", "db://cane-runtime/cane.mjs");
  const component = Editor.Utils.UUID.compressUUID(script.uuid, false);
  await folder(destination);
  const source = await db("create-asset", `${destination}/${name}.${binary ? "bin" : "json"}`, bytes, { overwrite: true });
  const textures = [];
  for (const page of pages) {
    const url = `${destination}/${page.path}`;
    await folder(url.slice(0, url.lastIndexOf("/")));
    const info = await db("create-asset", url, page.bytes, { overwrite: true });
    const meta = await db("query-asset-meta", info.uuid);
    const texture = Object.values(meta.subMetas).find(value => value.importer === "texture");
    if (!texture) throw new Error(`Image has no Cocos texture: ${page.path}`);
    Object.assign(texture.userData, {
      minfilter: page.metadata.minFilter, magfilter: page.metadata.magFilter,
      wrapModeS: page.metadata.wrapU, wrapModeT: page.metadata.wrapV, mipfilter: page.metadata.mipmapFilter ?? "none",
    });
    meta.userData.fixAlphaTransparencyArtifacts = false;
    await db("save-asset-meta", info.uuid, JSON.stringify(meta));
    textures.push(texture.uuid);
  }
  const ref = (uuid, type) => ({ __uuid__: uuid, __expectedType__: type });
  // Use Creator's prefab importer, including its normal dependency and bundle handling.
  const prefab = [
    { __type__: "cc.Prefab", _name: name, data: { __id__: 1 }, optimizationPolicy: 0 },
    { __type__: "cc.Node", _name: name, _active: true, _layer: 1 << 25,
      _components: [{ __id__: 2 }, { __id__: 3 }], _prefab: { __id__: 4 },
      _lpos: { __type__: "cc.Vec3", x: 0, y: 0, z: 0 },
      _lrot: { __type__: "cc.Quat", x: 0, y: 0, z: 0, w: 1 },
      _lscale: { __type__: "cc.Vec3", x: 1, y: 1, z: 1 } },
    { __type__: "cc.UITransform", node: { __id__: 1 }, _enabled: true,
      _contentSize: { __type__: "cc.Size", width: 100, height: 100 },
      _anchorPoint: { __type__: "cc.Vec2", x: .5, y: .5 } },
    { __type__: component, node: { __id__: 1 }, _enabled: true,
      source: { __id__: 5 }, _animation: "", autoUpdate: true, timeScale: 1 },
    { __type__: "cc.PrefabInfo", root: { __id__: 1 }, asset: { __id__: 0 }, fileId: "cane-root" },
    { __type__: "CaneSource",
      [binary ? "binary" : "json"]: ref(source.uuid, binary ? "cc.BufferAsset" : "cc.JsonAsset"),
      textures: textures.map(uuid => ref(uuid, "cc.Texture2D")), effect: ref(effect.uuid, "cc.EffectAsset") },
  ];
  return db("create-asset", `${destination}/${name}.prefab`, JSON.stringify(prefab, null, 2), { overwrite: true });
}

exports.methods = {
  importFile,
  async importDialog() {
    const result = await Editor.Dialog.select({
      title: "Import Cane animation", properties: ["openFile"],
      filters: [{ name: "Cane", extensions: ["json", "cane2"] }],
    });
    if (result.canceled || !result.filePaths.length) return;
    const asset = await importFile(result.filePaths[0]);
    Editor.Selection.select("asset", asset.uuid);
  },
};
