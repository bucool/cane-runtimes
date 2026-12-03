# Cane for LayaAir 3.4.1

This TypeScript adapter loads the existing Cane JSON and `.cane2` exports.
It uses the current Core for animation, constraints, skins, clipping, final
geometry, UVs and tint. Laya owns scene transforms, UI, GPU resources and input.
The package contains no Spine runtime dependency or previous Cane adapter.

## Build and load

Install workspace dependencies, then point the build at the official SDK:

```powershell
$env:LAYAAIR_SDK = "E:/LayaAirIDE/resources/engine"
pnpm --filter @cane-runtime/layaair-3.4.1 prepare:sdk
pnpm --filter @cane-runtime/layaair-3.4.1 build
pnpm --filter @cane-runtime/layaair-3.4.1 bundle
```

Run these commands in `cane-ts`. SDK declarations are copied into the ignored
`.generated` directory; no engine source is redistributed. The optional package
build also builds its Core reference. The workspace's default Core/Pixi/Cocos
build does not require this SDK.

Use the ESM package in a TypeScript game, or load `dist/cane-layaair.min.js`
after Laya's engine scripts. The IIFE exports Core and the adapter as `Cane`.
Both forms expect LayaAir 3.4.1's global `Laya`; they do not bundle the engine.

```ts
import { CaneSkeleton } from "@cane-runtime/layaair-3.4.1";

const node = Laya.stage.addChild(new Laya.Sprite());
node.pos(400, 600);
const player = node.addComponent(CaneSkeleton);
await player.load("heroes/hero.cane2"); // JSON uses the same API.
player.setAnimation("walk", true);
```

Keep exported images at their relative paths. Resources are loaded through
Laya's loader, so repeated URLs share the compiled asset and atlas pages.
Initialize Laya before constructing rendering resources.

## Playback and game objects

- `player.state` and `player.skeleton` expose the complete indexed Core API:
  tracks, queues, mixing, skins, attachment overrides, constraints, Physics,
  deform, sequences, events, bounds and geometry queries. See the
  [Core guide](../cane-ts/cane-core/README.md).
- `autoUpdate` defaults to true. Set it to false and call `advance(seconds)`
  for manual playback. `timeScale` affects automatic updates. Core is evaluated
  once per advance; `upload()` uploads an already evaluated pose.
- `beforeWorld(skeleton, delta)` runs after animation application, before
  constraints. It is the place for game-driven pose edits.
- `onEvent(event)` receives the ordered Core event batch after evaluation.
  Callbacks may change tracks without discarding the remaining batch.
- `attach(slotNameOrIndex, sprite, options)` inserts a game object at a slot.
  Options are `before`, `followAttachment` and `clip`; defaults place it after
  the slot, keep it visible when the attachment is hidden, and apply clipping.
  `attachBone(boneNameOrIndex, sprite)` follows a bone above the final draw.
  The game object's local transform is retained; the owned anchor follows the
  full evaluated affine, including shear and reflection.
- `detach(sprite)` returns an attached object to the player's node. Destroying
  a node uses ordinary Laya child ownership; detach objects first to retain them.

Core coordinates are Y-up. Rendering and mounted anchors map Y to Laya's Y-down
space once. Host sprites, masks and local game-object transforms use Laya units.
Core query coordinates remain Y-up.

## Scene and UI integration

The component extends Laya's `BaseRenderNode2D` and can be added to a Sprite or
UI container. Parent transforms, inherited opacity, `scrollRect` and Sprite
masks apply through the engine. Core clipping affects both animation geometry
and mounted slot objects, including inverse clipping.

Bounds are computed from the current final geometry when requested, and cached
until the next upload. `gpuSkinning` defaults to true: eligible meshes keep binding
vertices on the GPU and upload the Core matrix palette. Deformed/clipped meshes,
custom materials and device limits use CPU vertices automatically. Set it to false
to use CPU skinning throughout; exact Core geometry queries remain available in either
mode. CPU frames upload positions separately from unchanged UVs and colors. Draw order is preserved;
slot objects split batches only where necessary.

For automatic geometry-based mouse dispatch, use Laya's `mouseThrough` mode
with mouse events enabled, or supply a host `hitArea`/explicit UI dimensions.
Laya 3.4.1's direct `Sprite.hitTestPoint` fallback aliases its own temporary
rectangle for render-node bounds; use an explicit `hitArea` for that method.
The adapter does not replace the host's input policy.

## Textures and materials

`new CaneAsset(source, textures)` accepts compiled Core data, a Cane document,
JSON text or binary bytes plus existing `Texture2D` pages. Each renderer retains
its asset; the asset retains source pages. Caller-provided pages keep their
pixels and sampler settings. Retain a page with Laya's resource reference API
when its lifetime must extend beyond the asset. URL-loaded pages are owned and
released by the asset. Release the loader cache according to the game's normal
Laya resource lifecycle after all users are done.

`asset.setTexture(index, texture)` replaces a page for all its renderers.
Passing the same texture refreshes converted views after an in-place upload.
Clearing `player.asset` cancels pending loads. Only the latest `load()` can
replace the player; completion after destruction cannot revive it.

The default `linearColor = false` matches ordinary Laya 2D Gamma composition.
Texture color space and straight/premultiplied alpha come from the export.
Conversion unpremultiplies stored colors, transfers them, then premultiplies
in the composition space **before** filtering. Independent min/mag filters,
mip filtering, repeat/mirror/clamp and non-power-of-two pages are supported on
the verified WebGL2 backend. Borrowed pages have independent texture views;
owned pages with matching storage can be used directly.

Set `linearColor = true` only when the host supplies a linear composition
target and handles its display transfer. It does not change the rest of Laya's
pipeline. Straight-alpha/color-space conversion uses filterable RGBA16F render
targets. Mips are generated from converted texels.

Assign `sharedMaterial` to use a compatible custom material template, or clear
it to restore shared asset materials. Templates must retain the bundled shader's
vertex attributes, texture and coordinate convention. `updateMaterial()`
rebuilds variants after template edits; `getDrawMaterial(page, blend)` exposes
the first current variant. Its optional third argument selects a GPU influence count
(zero selects CPU). Clone the CPU variant when making a custom template, since custom
templates use the CPU vertex layout. Core's light/dark tint, host opacity and Normal/Additive/Multiply/
Screen blend equations apply once. Laya's light reception is controlled by
the inherited `lightReceive` and `layer` properties.
Load Laya's optional `laya.light2D.js` module before engine initialization to use
native 2D lights, then place the player in a Laya Scene with those lights.

## Scope

This is a pre-1.0 source package. Rendering, pixel equations, masks, texture
sampling and lifecycle are exercised in the actual LayaAir 3.4.1 WebGL2 engine.
WebGPU, WebGL1, native/mobile backends and IDE scene serialization have not been
certified. Registering `CaneSkeleton` with `ClassUtils` permits class lookup;
the examples above describe programmatic resource/component creation.

See the [architecture](../docs/ARCHITECTURE.md) and
[runtime contract](../specification/runtime/RUNTIME.md) for Core/adapter boundaries.
