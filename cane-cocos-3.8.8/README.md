# Cane for Cocos Creator 3.8.8

This adapter uses the existing TypeScript Core for
animation, constraints, clipping, final vertices, UVs and attachment tint.
Cocos owns imported assets, shared materials, GPU buffers and node transforms.

The implementation is new; it does not include the previous Cocos adapter or its
API. It loads Cane JSON and binary exports without changing their contents.
The validation scope and backend limits are described below. This is a pre-1.0
source package, not a registry release or a universal Spine-parity certification.

## Install and import

Build this package from the TypeScript workspace:

```sh
pnpm --filter @cane-runtime/core build
pnpm --filter @cane-runtime/cocos-3.8.8 build
pnpm --filter @cane-runtime/cocos-3.8.8 bundle
```

Copy `dist/extension` into the Creator project's `extensions/cane-runtime`
directory and enable the extension. Use **Cane → Import animation** to select an
`.json` or `.caneb` document. Keep its exported texture paths beside it.
The importer copies the animation and texture bytes unchanged and creates a
normal Creator prefab with resource references. Binary files use a `.bin`
extension inside Creator so its built-in BufferAsset importer handles them.

Drag the prefab into a Canvas. Its source, textures and effect are serialized
with the prefab; `animation` selects the starting clip, or an empty string shows
the setup pose. Changing `animation` updates the preview immediately, including
when `autoUpdate` is disabled. Returning to an empty selection clears the tracks
and restores the setup pose. Use `setAnimation` for track playback from game code.
In the editor, reimported JSON/binary source data refreshes prefab instances;
an explicitly assigned programmatic `asset` takes precedence over prefab source.

```ts
import { instantiate, Prefab, resources } from "cc";
import { CaneSkeleton } from "db://cane-runtime/cane.mjs";

resources.load("heroes/hero", Prefab, (error, prefab) => {
  if (error) throw error;
  const node = instantiate(prefab);
  canvas.addChild(node);
  node.getComponent(CaneSkeleton)!.setAnimation("walk", true);
});
```

Place the imported folder in `resources` when using `resources.load`, or use
Creator's normal AssetBundle loading. Retain/release prefabs according to the
host game's resource lifetime.

## Game integration

- `skeleton` and `state` expose the current indexed Core API: tracks, mixing,
  skins, constraints, events, overrides, bounds and geometry queries. The module
  also exports Core's types and constructors.
- `autoUpdate` and `timeScale` control automatic playback. With automatic updates
  disabled, call `advance(delta)` yourself. One advance evaluates Core once.
- `beforeWorld` runs after animation application and before constraints/world
  geometry. `onEvent` receives Core playback events.
- `attach(slot, node, options)` places a game object before or after a slot,
  follows its bone including shear/reflection, and applies the slot's clipping
  boundary. Options are `before`, `followAttachment` and `clip`.
  Attachment visibility controls traversal without deactivating the game object.
  `detach(node)` returns the object to the renderer node.
- `CaneAsset.create(source, textures, effect)` supports programmatic construction
  from Cane JSON, binary or an already loaded Core asset. Renderers retain assets;
  the last renderer releases their materials, texture views and texture references.
  Prefab instances share compiled data and live resources. Pass the bundled
  `cane.effect` at creation; it also provides the texture conversion pass. Use
  `asset.effect` or `customMaterial` for subsequent drawing overrides.
- `asset.setTexture(index, texture)` replaces a shared page with balanced resource
  references. Texture views preserve each export's sampling settings without
  changing the host texture's sampler. Calling it with the same texture refreshes
  its view after an in-place image upload.
- Assigning `asset.effect` refreshes shared material variants and releases the
  previous effect. `customMaterial` overrides the effect for one renderer using
  a compatible shader with the same vertex attributes and atlas sampler as
  `cocos-assets/cane.effect`. Its uniforms and shader options are copied; Cane
  supplies the atlas alpha convention and each draw's blend mode. Use
  `getDrawMaterial(textureIndex, blendMode).setProperty(...)` to update a live
  variant, or call `updateMaterial()` after editing its template. Clearing
  `customMaterial` restores the shared asset materials.

Rendering consumes Core's final draw order, UVs, light/dark tint and clipped
geometry. Cocos adds the node transform and inherited UI opacity once. Draws
larger than the engine's index/buffer limits are split without dropping triangles.
Host masks and slot masks use Cocos stencil rendering.

## Texture and composition colors

The renderer defaults to Gamma composition. Both sRGB and linear texture storage
are supported, with straight or premultiplied alpha as declared in the export.
Ordinary sRGB artwork in RGBA8 storage shares the host image without a copy.
Linear artwork and hardware sRGB textures are converted once into an owned
RGBA16F image, shared by the asset's instances. The source image is retained and
unchanged. These paths require filterable RGBA16F render targets.

Creator 3.8.8's native GLES3 backend creates invalid uncompressed `SRGB8_A8`
storage in the tested Windows build; its own Sprite also samples black. Use
ordinary RGBA8 storage on that backend and retain the exported `colorSpace`
metadata. Hardware sRGB input is validated on WebGL2 and WebGPU; the native
`SRGB8_A8` path is not certified.

Conversion happens per texel before filtering. Premultiplied colors are transferred
as straight RGB and premultiplied again; alpha is preserved. Mipmaps are generated
from the converted colors. Changing a page or explicitly refreshing it with
`setTexture` rebuilds the converted image when it is next used. Rendering effect
overrides do not replace the original texture conversion effect.

For Linear composition, install the color integration once for the Creator
**Builtin** render pipeline, then opt individual renderers in:

```ts
import { installColorPipeline } from "db://cane-runtime/cane.mjs";

const restorePipeline = installColorPipeline(caneEffect);
character.linearColor = true;
// When the integration is no longer needed:
// restorePipeline();
```

The integration preserves draw order. Each contiguous Linear segment includes
the existing destination, composes in RGBA16F, then returns to the destination's
Gamma format before ordinary host UI continues. Transparent PMA boundaries use
straight-color transfer and preserve alpha. Stencil state survives the boundaries,
including masks surrounding both Cane and host objects. Cameras without Linear
draws continue through the original pipeline. This requires sampled RGBA16F render
targets. Custom drawing effects must retain `CANE_LINEAR_BLEND` as a declared
shader variant, as in the bundled effect, as well as its vertex/sampler contract.

The distributed extension includes a small native plugin for Creator 3.8.8's
unbound RenderScene batch accessors. Creator's normal native-plugin build discovers
it in the extension automatically. It borrows final engine batches; Core remains
TypeScript and no animation evaluation or vertex generation is moved to C++.
The plugin is used only by the optional color-pipeline integration.

## Current validation scope

WebGL2, WebGPU and Windows JSB/GLES3 are exercised in the real Creator 3.8.8 engine,
including prefab import, masks, slot order/transforms, sampler isolation, resource
lifetimes, Gamma/Linear composition, multiple cameras and partial viewports.
Other native platforms have not been validated in this checkout. The native
plugin includes the Creator build entries for Windows, Android, iOS and macOS;
these entries alone do not establish platform acceptance. The real editor
import/build APIs and resulting prefabs were tested; manual editor UI operation
was not part of this validation.
Texture storage color space and the renderer's working color space are separate;
linear texture storage does not select Linear composition.

Keep the Core/adapter boundary described in the
[architecture guide](../docs/ARCHITECTURE.md).
