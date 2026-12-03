import { copyFile, cp, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const core = {
  name: "cane-core",
  resolveId(id) { return id === "@cane-runtime/core" ? resolve("../cane-ts/cane-core/dist/index.js") : null; },
};

export default [
  {
    input: "dist/index.js", external: ["cc", "cc/env"],
    output: { file: "dist/extension/assets/cane.mjs", format: "es" },
    plugins: [core, {
      name: "creator-extension",
      async closeBundle() {
        await mkdir("dist/extension/assets", { recursive: true });
        for (const name of ["package.json", "main.cjs"])
          await copyFile(`editor/${name}`, `dist/extension/${name}`);
        await copyFile("cocos-assets/cane.effect", "dist/extension/assets/cane.effect");
        await cp("native", "dist/extension/native", { recursive: true });
      },
    }],
  },
  {
    input: "editor/core.mjs", plugins: [core],
    output: { file: "dist/extension/core.mjs", format: "es" },
  },
];
