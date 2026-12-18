# @cane-runtime/pixi-v8

**English** | [简体中文](README.zh-CN.md)

PixiJS **8.18.1** adapter for loading and rendering Cane skeletal animations.

## Use

Import before `Application.init` so Pixi registers the render pipes.

```ts
import { Application } from "pixi.js";
import { Cane, loadAsset } from "@cane-runtime/pixi-v8";

const app = new Application();
await app.init({ preference: "webgl" });
const { asset, textures } = await loadAsset("/hero.caneb");
const hero = new Cane(asset, textures);
app.stage.addChild(hero);
hero.state.set(0, asset.data.animations.get("walk")!, true);
hero.useTicker(app.ticker);
```

`loadAsset` accepts a `.json` or `.caneb` animation and loads its external images with
Pixi Assets. Textures are shared, owned by Pixi Assets; destroying a character does
not destroy them. Call `Assets.unload` when no user of the resource remains.
Exported JSON puts texture metadata first. With a response stream, texture requests
start while the remaining animation data downloads. Other JSON field orders and
hosts without streaming use the full-document path. Texture requests begin before
curve preparation, and native asynchronous image decoding can overlap that work.
Cane selects its own Pixi texture parser with
`preferWorkers: false`, avoiding worker startup for an atlas while preserving Pixi's
image fallback and resource lifecycle. SVG, compressed textures and other formats
retain Pixi's parser selection; other Pixi asset loads retain their settings.
The returned promise waits for all textures and animations to be ready.
Storage color space, alpha association, filtering, mipmaps and wrapping come from the
exported texture records and are configured before upload. Resources sharing a URL
must use the same settings, since Pixi Assets caches by URL. A lower-level `CaneView`
accepts texture color-space records as its third constructor argument.

`Cane` owns an independent `Skeleton` and `AnimationState`. `update(deltaSeconds)`
advances playback, evaluates constraints and final geometry, then marks the view dirty.
Automatic updates are opt-in with `useTicker`; `useTicker(null)` stops them.
`beforeWorldUpdate` runs after animation and before constraints for procedural controls.
`afterGeometryUpdate` runs before projection for host edits to final draw buffers.
`refresh()` only projects already evaluated geometry and never advances animation.
Set `hero.onEvent` to receive animation keys and track lifecycle events after each
evaluated frame. `Cane.update` consumes the event queue even without a callback, so
unobserved events do not accumulate. Direct Core hosts consume `state.events` themselves.

For example, `hero.skeleton.frame!.setAttachment(slotIndex, attachmentIndex)` replaces
an attachment. Update world/geometry after changing host pose or skins, then refresh.
All core lookup and animation controls remain available through `skeleton` and `state`.

## Rendering and slot objects

One normal character uses one container and one batched view, regardless of attachment
count. The view borrows final vertices and UVs, respects active buffer counts and retains
numeric slot records. Static triangle indices are shared; mutable clipping indices are
checked for topology changes. Rendering does not sample animation or recompute skinning.
Cane's Y-up positions convert to Pixi's Y-down coordinates when GPU vertices are packed.

`setSlotObject(slotIndex, object, followAttachment = true, before = false)` places a Pixi object after
that slot, follows the slot bone, and retains the object's own local transform. It splits
the draw list only at attached objects. Pass null to remove and retrieve the object.
Set `before` to insert it before the slot's attachment and use the preceding clip boundary.
Slot objects follow the evaluated clipping boundary, including concave polygons,
deformation, reflected bones, inverse hulls and end-slot changes. Ordinary masks use
stencil; nested inverse masks use Pixi's alpha-mask isolation to preserve parent masks.
`destroy()` detaches slot objects; `destroy({children: true})` destroys them.

`CaneView` is the lower-level projection for hosts that manage their own skeletons.
It accepts final `Draw` arrays; it does not own animation or textures.

Pixi tries WebGL 2 first and falls back to WebGL 1. To request WebGL 1 directly, use
`await app.init({ preference: "webgl", preferWebGLVersion: 1 })`.
WebGL 1, WebGL 2 and WebGPU support one/two-color tint, normal/additive/multiply/screen
blending, and straight and premultiplied textures. WebGL 1 uses the default gamma
composition and converts linear textures to sRGB after hardware filtering. Repeat
and mipmaps require power-of-two dimensions. Large batches with 32-bit indices
require `OES_element_index_uint`.

On WebGL 2 and WebGPU, set `hero.blendColorSpace = "linear"` for linear-light blending. Ordinary sRGB textures
use hardware filtering; color-space conversion uses a separate sampling path.
Canvas2D retains geometry, clipping, alpha and blend modes, but cannot provide exact
RGB tint, two-color tint or linear composition. Read `CANE_PIXI_CANVAS_CAPABILITIES`
before selecting that backend. Linear composition requires a destination with one
sRGB-encoded rgba8unorm/bgra8unorm color attachment at mip/layer zero.
Stencil masks and depth/stencil attachments are preserved on WebGL2 and WebGPU.
WebGL2 linear composition requires `EXT_color_buffer_float`; an active raw scissor
or partial color-write mask is not supported.

## Build

From this package, `pnpm run build` builds Core, TypeScript declarations and the browser
IIFE. PixiJS remains external. The IIFE exports Core plus the adapter as `CanePixi` and
expects Pixi as `globalThis.PIXI`. Build output stays under `dist/`.

The [runtime contract](../specification/runtime/RUNTIME.md) defines data,
ownership and mathematical behavior. Core and native compiler tests cover exported
geometry and queries. Renderer checks cover pixels and slot masks on WebGL 1,
WebGL 2 and WebGPU, with linear composition checks on WebGL 2 and WebGPU.
Performance is workload- and device-dependent; measure full frames and startup
separately as described in the [performance guide](../docs/PERFORMANCE.md).
