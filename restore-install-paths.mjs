import { existsSync, realpathSync, symlinkSync } from "node:fs";
import { join, relative } from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL(".", import.meta.url));
const formerLocations = {
  "cane-ts": ["cane-pixi-v8", "cane-three", "cane-cocos-3.8.8", "cane-layaair-3.4.1"],
  "cane-csharp": ["cane-unity", "cane-unity-addressables", "cane-unity-uitoolkit", "cane-unity-urp"],
  "cane-cpp": ["cane-unreal", "cane-godot"],
  "cane-lua": ["cane-urhox"],
};

for (const [language, engines] of Object.entries(formerLocations)) {
  const parent = join(root, language);
  for (const engine of engines) {
    const target = join(root, engine);
    if (!existsSync(target)) continue;
    const link = join(parent, engine);
    if (existsSync(link) && realpathSync(link) === realpathSync(target)) continue;
    if (process.platform === "win32") symlinkSync(target, link, "junction");
    else symlinkSync(relative(parent, target), link, "dir");
  }
}
