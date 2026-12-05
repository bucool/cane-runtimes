# Cane for Godot

Godot 4.5+ GDExtension over the independent [C++ Core](../cane-cpp/README.md).
The integration targets Windows x64 with Godot 4.5.2, using the Compatibility,
Mobile or Forward+ renderer. Build the extension for the platform and precision
of the host engine.

## Build

Use CMake 3.20+, C++17 and a Godot 4.5 `godot-cpp` checkout. On Windows, use
Visual Studio 2022 with a standard library supporting floating-point `from_chars`.
Keep build output outside the source directories.

```sh
cmake -S cane-cpp -B .tmp/cpp/godot-build \
  -DCANE_BUILD_GODOT=ON -DCANE_GODOT_CPP_SOURCE=/path/to/godot-cpp \
  -DGODOTCPP_TARGET=template_release -DCMAKE_BUILD_TYPE=Release
cmake --build .tmp/cpp/godot-build --config Release --parallel
```

Core and adapter use the same C++ runtime library. For MSVC, select it for the
whole build with `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` if using static CRT.
The SDK build profile includes the Godot classes used by the adapter; it does not
remove Core animation features. Match `godot-cpp` precision and platform to the
Godot executable. Windows x64 with Godot 4.5.2 is the current development target.

Copy `cane.gdextension` and the compiled library into a project, preserving the
manifest's `bin/` paths. The library is emitted under the build's `bin/Release/`
directory for a multi-configuration generator. Adapt the manifest entries for
other platforms you build. The Godot SDK is MIT licensed; retain its copyright
and [license notice](THIRD_PARTY.md) when distributing a linked library.

## Assets and playback

`CaneAsset` loads `.json` and `.caneb` animation documents and referenced texture pages. It does
not alter these input files. Ordinary JSON remains a Godot JSON resource. Use a
type hint when loading animation data explicitly:

```gdscript
var asset = ResourceLoader.load("res://character/hero.caneb", "CaneAsset")
var character = CaneSprite.new()
character.asset = asset
add_child(character)
var player = character.get_player()
var entry = player.set_animation(0, "walk", true, 0.15)
```

`CaneSprite` renders in a 2D scene. `CaneControl` renders in UI and can fit the
setup-pose bounds into its rectangle; animation does not change the fit scale.
Godot Control clipping applies through the canvas hierarchy. Every node owns a
separate player and shares the asset's compiled data and texture resources.

Use `asset.set_texture(page, texture)` to replace one page, or assign the complete
`textures` array. Reading that array returns a snapshot. Texture `changed` signals
refresh converted pixels and generated mipmaps for every sharing player, including
paused scene/UI nodes, without resetting animation state.

`playing` enables automatic updates; set it to `false` and call `player.advance`
for an external clock. `autoplay` names an animation to start when an asset is
assigned. `preview` allows automatic playback in the editor. Scene pause and
process modes use Godot's normal node scheduling.
Headless mode runs playback, queries and mount transforms without creating GPU draw resources.
Self modulation, visibility layers and light masks synchronize before drawing even
when playback or node processing is disabled. Unchanged properties do not resubmit
rendering-server state, and style synchronization does not evaluate animation.

The editor integration includes original atlas pages in an exported PCK. This
preserves transparent texels in premultiplied pages; Godot's normal texture
import remains available to other scene resources. Source bytes and texture
references also survive saving a `CaneAsset` as a Godot resource. When distributing
a PCK separately, place the native library beside the executable, as required by
Godot's exported GDExtension library lookup.

## Player interface

- `set_animation`, `add_animation`, `get_current`, `get_queued`, `remove_queued`
  and `clear_track` manage tracks. An empty animation name creates an empty fade.
- `CaneTrackEntry` exposes time, speed, alpha, start/end range, delay, track end,
  loop/reverse/additive modes, mix duration/curve and event/attachment/order
  thresholds. `seek(time, emit_events)` and rotation-direction reset delegate to
  Core. Entry handles remain valid after their track has ended.
- `before_world` permits host pose edits after animation and before constraints.
  `frame_updated` follows final geometry. `animation_event` emits type, track,
  entry and payload in Core order. Replacing the asset stops the previous
  evaluation and its remaining notifications; recursive `advance` is ignored.
- Bone and constraint pose access, skins, attachments, deformation, sequences,
  draw order, tint, wind/gravity and Physics operations modify the instance.
  Texture replacement on the shared asset preserves its players' animation state.
- Bounds, intersections, attachment points/vertices, Slider/Path samples and
  transform-offset matching query evaluated Core data. `get_draws` returns an
  owned scripting snapshot; rendering uses the borrowed Core buffers directly.

Packed pose arrays keep Core's channel order, degrees and Y-up coordinates.
Godot transforms, point/segment queries, wind/gravity and returned render vertices
use Y-down coordinates; returned rotations use radians. Engine conversion happens
once at this boundary. The adapter does not evaluate animation or constraints.

## Runtime appearance

`asset.add_texture(texture, settings)` appends a page and returns its index. This
updates the shared rendering resources without rebuilding players or resetting
tracks. Settings use the following integer values:

| Setting | Values | Default for a new page |
| --- | --- | --- |
| `color_space` | 0 sRGB, 1 linear | 0 |
| `alpha_mode` | 0 straight, 1 premultiplied | 0 |
| `min_filter`, `mag_filter` | 0 nearest, 1 linear | 1 |
| `mipmap_filter` | -1 none, 0 nearest, 1 linear | -1 |
| `wrap_u`, `wrap_v` | 0 clamp, 1 repeat, 2 mirror | 0 |

`texture_settings` contains a snapshot of every page's settings. Assign a changed
array to update sampling and invalidate materials. These settings and added
textures survive Godot resource saving; the original JSON/binary bytes stay intact.

`player.add_attachment(definition)` constructs an instance-local attachment and
returns its index. Other players sharing the asset keep their own attachments.
Creation copies input arrays; subsequent dictionary/array edits have no effect.

```gdscript
var page = asset.add_texture(equipment_texture)
var sword = player.add_attachment({
    "type": "region", "name": "equipped-sword", "texture": page,
    "width": 32.0, "height": 96.0, "x": 0.0, "y": 40.0
})
player.set_attachment(player.find_slot("weapon"), sword)
player.advance(0.0)
```

Construction dictionaries use Core's Y-up coordinates and degrees, including
`placement`. Atlas UVs retain the texture's normal coordinates. Region construction
delegates atlas trimming/rotation to Core. Its optional `region` dictionary accepts
`u`, `v`, `u2`, `v2`, `original_width`, `original_height`, trimmed `width`, `height`,
`offset_x`, `offset_y`, and atlas `rotation` (0/90/180/270). By default it covers the
whole page; original/trimmed dimensions default to one unit. Top-level width and
height set the displayed size, and x/y/rotation set its bone-local placement.

Other attachment definitions use `geometry`, with flat `positions` XY pairs.
Weighted geometry also specifies `bones`, `weights` and `starts`: positions contain
one bone-local XY pair per influence, and starts delimit each vertex's influences.
Alternatively, `geometry: {"source": attachment_index}` shares existing geometry.

| `type` | Additional fields |
| --- | --- |
| `mesh` | `texture`, flat `uvs`, triangle `indices`, optional `color` and `placement` |
| `bounding` | Polygon geometry |
| `point` | One-vertex geometry, optional `rotation` |
| `path` | Cubic geometry, `closed`, `constant_speed`, cumulative `lengths` for nonconstant speed |
| `clipping` | Polygon geometry, `end_slot`, `convex`, `inverse` |

A top-level `source` clones an existing attachment, sharing its geometry and
sequence. Omitted fields retain their values; new geometry is needed only when
changing the binding. Shared geometry preserves linked-mesh deformation identity.
Meshes accept `sequence`, an array of dictionaries with `texture`, optional `uvs`
and optional `geometry`; `setup_index` selects the initial frame. An empty sequence
removes it. `set_sequence` selects a frame through Core.

`set_skins` accepts an ordered array of existing skin names and custom dictionaries.
Custom `bindings` are flat placeholder/attachment index pairs; `bones` and
`constraints` enable skin-required elements. Later bindings win, and attachment
index -1 hides a placeholder. Look up placeholders with
`find_attachment_key(slot, name)`. For example:

```gdscript
var key = player.find_attachment_key(player.find_slot("weapon"), "weapon")
player.set_skins(["base", {"bindings": [key, sword]}])
```

Selecting a skin does not clear explicit slot overrides. Use
`set_attachment(slot, -2)` to restore that slot's animated skin placeholder.
Dynamic attachment indices last until the player receives another asset. They are
instance state and are not saved into the shared resource.

## Bone and slot mounts

Add a `CaneMount` directly beneath a `CaneSprite` or `CaneControl`. Set `target`
to a bone name, or enable `slot` and use a slot name. Its children retain their
own transforms as offsets from the evaluated bone. UI fitting applies to mounts
and skeleton geometry together.

Slot mounts draw after their slot; `before` moves them before it. Animated draw
order moves the mount with its slot. `follow_attachment` hides the mount when the
slot has no attachment. `inherit_color` applies Core's evaluated slot/skeleton
color, and `clipping` applies the slot's current concave or inverse clipping
boundary. These options can be disabled independently. The node's own `visible`
and `modulate` still control its subtree. Bone mounts draw above the skeleton.

Keep mounted content at the host's Z layer to preserve slot interleaving. Godot
canvas groups provide the mask without replacing child materials. Ordinary Control
rectangle clipping is supported by the canvas hierarchy.
Masks follow host/camera transforms and viewport resizing even while playback is
paused; this refreshes mask geometry without sampling animation again.

Godot 4.5 does not support nesting `CanvasItem.clip_children` or putting it inside a
`CanvasGroup` ([engine restriction](https://docs.godotengine.org/en/4.5/classes/class_canvasitem.html#class-canvasitem-property-clip-children)).
The same restriction applies to the native canvas group used by a clipped mount.
When combining these masks, isolate the inner subtree in a transparent
`SubViewport`, and display its texture at the original position. Use a
`CanvasItemMaterial` with `BLEND_MODE_PREMULT_ALPHA` and `LIGHT_MODE_UNSHADED` on
the presenting `Sprite2D` or `TextureRect` so transparent pixels are not multiplied
by alpha a second time. Size the viewport for the required content resolution.
The inner subtree retains its materials and its own animation clock. For UI input,
use Godot's viewport input routing or `SubViewportContainer` as appropriate.

Isolation works for a Cane mount within an ancestor canvas group, a masked child
inside a mount, and nested clipped Cane mounts. Each render target has an independent
backbuffer. It adds an offscreen pass only where the host requests this composition;
ordinary characters and single masks do not need one. Native child masks retain
Godot's own alpha behavior; this boundary does not change their shader semantics.

## Rendering

Rendering uses reusable meshes, ordered batching, final Core clipping/UVs and
light/dark tint. The renderer uses an unshaded Gamma canvas in regular SDR 2D
viewports (`use_hdr_2d = false`). Source linear textures
are transferred per texel before filtering, preserving their alpha association.
Normal and additive use native blending; multiply and screen compose against the
destination per triangle to preserve overlap and transparent-target alpha.

Texture pages retain their independent U/V clamp/repeat/mirror modes, minification
and magnification filters, and nearest/linear mip selection. Common samplers use
Godot's native filtering; combinations without a matching canvas sampler use
explicit texel sampling. Missing requested mips are generated without changing
the original resource.
