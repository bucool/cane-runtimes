# @cane-runtime/three

[简体中文](README.zh-CN.md)

Play Cane v2 JSON and `.cane2` exports in a Three.js r184 scene with `WebGLRenderer`.
The adapter uses the workspace TypeScript Core. The character occupies its local XY
plane, with positive Y up. Both orthographic and perspective cameras can render it.

## Install

Build the two npm tarballs from the repository root.

```sh
pnpm install --frozen-lockfile
pnpm --dir cane-three build
pnpm --dir cane-ts/cane-core-v2 pack
pnpm --dir cane-three pack
```

In the game project, install both local archives alongside Three.js r184. Replace the paths with the generated files.

```sh
npm install three@0.184.0 /path/to/cane-runtime-core-v2-0.1.0.tgz /path/to/cane-runtime-three-0.1.0.tgz
```

## Playback

```ts
import { Timer } from "three";
import { CaneSkeleton, loadAsset } from "@cane-runtime/three";

const asset = await loadAsset("/characters/hero.cane2");
const hero = new CaneSkeleton(asset);
scene.add(hero);
hero.state.set(0, asset.runtime.data.animations.get("walk")!, true);

const timer = new Timer();
renderer.setAnimationLoop(time => {
  timer.update(time);
  hero.update(timer.getDelta());
  renderer.render(scene, camera);
});
```

Each character owns its skeleton, tracks, constraint state and draw buffers. Instances
can share an asset. The package also exports the Core controls for skins, weighted
meshes, sequences, events, constraints, coordinate conversion and hit tests.

- `beforeWorldUpdate(skeleton)` is the place for procedural bone or IK target edits.
  `afterGeometryUpdate(skeleton)` sees the result after constraints and clipping.
  `refresh()` uploads already evaluated output. `onEvent(event)` receives keyed
  and lifecycle events after evaluation.
- `hero.boneAnchor(boneIndex).add(object)` follows the bone including shear and
  reflection. `hero.setSlotObject(slotIndex, object, {before, followAttachment, clip})`
  places a game object in animated slot order. The defaults are after the attachment,
  follow its visibility, and apply its clipping boundary. Native materials follow
  the slot's opacity. Custom shader materials can supply an `opacity` uniform. Pass `null` to detach. Set distinct Three `renderOrder` values
  on overlapping characters when their slot contents must form separate layers.
- Scene movement and rotation are supplied to active Core physics constraints.
  Call `hero.resetHostMotion()` after a teleport to start a new movement reference.
- `asset.setTexture(index, page)` updates all characters sharing that page.
  Supply an HTML image/canvas, an unflipped ImageBitmap decoded with
  `premultiplyAlpha: "none"`, or an RGBA8/16F/32F Three DataTexture. The export
  supplies alpha association, color space, filtering, mipmaps and wrap modes.
- Normal, additive, multiply and screen blends use the final light and dark tints.
  The default samples in sRGB for the normal Three sRGB canvas. For linear rendering,
  use `loadAsset(url, {blendSpace: "linear"})`, draw into a linear target and apply
  Three's output conversion when presenting it.
- The default surface is unlit. To receive scene lighting, supply
  `createMaterial: () => new MeshStandardMaterial({roughness: 1})` in the load options.
  `castShadow` and `receiveShadow` on the character propagate on refresh.
  Lighting uses the local +Z surface normal.
- Dispose characters with `hero.dispose()` and call `asset.dispose()` after its last
  user. Caller-supplied images, textures and mounted game objects remain caller-owned.

Build with `pnpm --dir cane-ts --filter @cane-runtime/three build` from the repository
root. Consumers use the ESM package, its declarations, and the same Three instance
as their scene. See the [runtime contract](../specification/runtime/RUNTIME_V2.md).
