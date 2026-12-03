import { resolve } from "node:path";
import terser from "@rollup/plugin-terser";

const core = {
  name: "cane-core",
  resolveId(id) { return id === "@cane-runtime/core" ? resolve("../cane-ts/cane-core/dist/index.js") : null; },
};
export default {
  input: "dist/index.js",
  output: { file: "dist/cane-layaair.min.js", format: "iife", name: "Cane" },
  plugins: [core, terser()],
};
