# Cane for Unreal Engine

Native Unreal adapter over the independent [C++ Core](../cane-cpp/docs/CORE.md).
The validated profile is Unreal Engine 5.8.3, Windows x64, D3D11 and SDR output,
including Shipping packages. Core/asset, scene, UMG, native material and game-control
checks cover original JSON/binary exports and shared reference frames.

## Build

Build Core with the same compiler, architecture and C runtime as your Unreal target:

```powershell
cmake -S cane-cpp -B .tmp/unreal-core -G "Visual Studio 17 2022" -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
cmake --build .tmp/unreal-core --config Release --parallel
```

Copy `cane-unreal` to `<Project>/Plugins/Cane` and set `CANE_CORE_ROOT` to the
absolute path of the checkout's `cane-cpp/cane-core`. For a shared installation,
put the plugin inside a dedicated directory and add that parent directory to
`AdditionalPluginDirectories`. Unreal scans its subdirectories for plugins.
Enable `Cane` and add `CaneRuntime` to the game module's dependencies.

Put the compiled Core library in the installed plugin's
`Binaries/ThirdParty/Win64/cane_core.lib`, or set `CANE_CORE_LIBRARY` to its
absolute path. The plugin also locates Core automatically in the repository
layout or in a standalone `cane-core` beside the plugin. Core needs
exceptions for decoding errors; the adapter catches these at the asset boundary.
The runtime module has no dependency on UnrealEd or the Cane editor. Add `UMG`
to your own game module too when calling Unreal widget APIs directly.

## Assets and playback

Import the existing `.cane2` or Cane `.json` export. Texture paths are resolved
relative to the export. Source animation bytes are preserved inside `UCaneAsset`;
textures become referenced Unreal subassets and are included when cooking the
asset. Reimport replaces data only after all source files decode successfully.
The importer creates shared, editable default materials under `/Game/Cane/Materials`.

Add `UCaneComponent` to an actor, assign its asset, and select an animation.
`UCaneWidget` supplies UMG playback with independent player state and stable
setup-pose fitting. `GetPlayer()` exposes animation queues and mixing, pose and
constraint edits, skins, attachments, deformation, Physics controls and queries.
An empty animation name sets or queues an empty animation for fading a track out.
`UCaneTrackEntry::GetSettings/SetSettings` controls range, speed, alpha, reverse,
additive mixing and transition thresholds. Retained entry handles remain valid
after their animation leaves the track.
Resource names are case-sensitive `FString` values. Their spelling is preserved
in both the editor and Shipping builds, including names that differ only by case.

`BeforeWorld` runs after animation application and before constraints. Apply host
pose edits there. `FrameUpdated` runs after final geometry is ready, followed by
ordered animation events. Recursive advancement is ignored; replacing an asset
inside a callback stops delivery from the replaced player. Use these objects on
the game thread. Different players share immutable Core data and own separate state.

Player coordinates remain Y-up, in degrees. The scene component maps Cane XY to
Unreal XZ, facing positive Y; UMG maps Y-up into its downward screen coordinates.
The named color methods accept and return Unreal `FLinearColor`; the adapter
converts RGB at the Core boundary. Raw pose arrays and native Core data retain
Core's documented channel encoding. Alpha is never gamma converted.
`FCaneAffine` preserves evaluated 2D shear. Native `FTransform` followers represent
translation, rotation and scale and cannot preserve an arbitrary sheared matrix.

`UCaneMount` follows a bone or slot and exposes the final slot color.
`UCaneBoneDriver` applies its world position to a bone during `BeforeWorld`.
`Playing` controls automatic advancement; manual `Advance` and `Refresh` remain
available. `Preview` enables animation in the editor.

## Rendering boundary

Core supplies final geometry, UVs, tint, clipping and order. The adapter uploads
these buffers; it does not independently sample animation or solve constraints.
Scene buffers are retained and resized only when capacity grows. Render-thread
snapshots have independent lifetime, with reusable staging arrays.

The current native material path uses **Linear** composition. Imported texels are
converted to that working space before filtering, preserving straight/PMA alpha
association; Core's sRGB light/dark tints are decoded once per draw before upload. Default
materials are unlit. This is separate from animation evaluation. Native scene
blend tests cover final RGB; UMG tests also cover transparent-target alpha.

Default UMG draws use explicit normal/add/multiply/screen RGBA blend factors.
For an 8-bit or 10-bit SDR window the covered destination is decoded, composed in linear space,
then encoded back to sRGB. Floating-point render targets remain linear. Set
`LinearTarget` when using a custom linear 8-bit target, including a WidgetComponent
configured without gamma correction. Optional `Materials` entries override each
blend mode using native Unreal UI materials; their shader and blending policy are
then the material author's responsibility.

`SetTexture`, `AddTexture` and `SetTextureSettings` change shared rendering
resources without resetting animation. Replacement pages must sample into linear
RGB: normal straight-alpha sRGB textures may use Unreal's sRGB flag; premultiplied
pages must be associated in linear space. The importer prepares exported pages
automatically. Minification and magnification filters are independent; optional
nearest/linear mip filtering and U/V clamp/repeat/mirror are retained. Mip filtering
requires the supplied texture to contain its mip chain.

Native C++ users can construct any Core attachment with `GetSkeleton()->add_attachment`
and assign it through `SetAttachment`. New attachments belong to that player.
`AddTexture` returns the page index to use in its geometry/sequence. Core still
owns region/atlas construction, deformation, final clipping and draw order.

## Game controls

The adapter retains the C++ Core's animation and deformation capabilities:

| Capability | Entry point |
| --- | --- |
| JSON and binary exports, shared immutable data | `UCaneAsset`, `GetData()` |
| Multiple tracks, queues, mixing, reverse, additive, ranges, time scaling and events | `UCanePlayer`, `UCaneTrackEntry` |
| Bone inheritance, IK, transform/path/slider constraints and Physics | Core evaluation; `Get/SetConstraintPose`, Physics controls |
| Region/weighted mesh, linked geometry, deform, sequences, clipping and draw order | Core output; attachment/deform/sequence/order setters |
| Skin combinations, skin-dependent bones/constraints and dynamic equipment | `SetSkins`, native Core attachments and texture-page APIs |
| Bounds, point/segment tests, point attachments and path sampling | Player queries and native `GetSkeleton()` |
| Scene rendering, UMG, linear light/dark tint and four blend modes | `UCaneComponent`, `UCaneWidget` |
| Bone/slot followers and host-driven bones | `UCaneMount`, `UCaneBoneDriver` |

Pose setters edit the current pose. Call `Refresh()` to evaluate those edits without
advancing time, or use `BeforeWorld` to apply them after animation on every frame.
Replacing source data resets its players; changing textures preserves their tracks.
Runtime names retain exact case. An invalid animation name returns null.

## Custom scene materials

Override one of the component's four material slots (normal, additive, multiply,
screen). Each page receives a dynamic instance with `Page`, `PMA` and `Sampling`
parameters. UV0 contains final texture coordinates. UV1/UV2 contain light RG/BA;
UV3/UV4 contain dark RG/BA. RGB is linear and alpha is unchanged. Geometry has a
positive-Y normal, an X tangent and a negative-Z bitangent before the component
transform. Materials can use native Unreal lighting, normal maps and opacity masks.

For a masked lit variant, duplicate the normal material, select Default Lit and
Masked, and route the custom expression's straight RGB to Base Color and its alpha
to Opacity Mask. Change its final return to `float4(rgb, alpha)`; the default
AlphaComposite material instead outputs premultiplied RGB for blending.
The ordinary scene path follows Unreal's render-target alpha rules: for example,
SceneColor HDR capture stores inverse opacity. Default UMG composition supplies
the normal/add/multiply/screen RGBA contract for transparent UI targets.

Followers expose native transforms and slot color; they do not place an arbitrary
Unreal object inside Core clipping. Use a Core attachment when equipment needs
the skeleton's exact clipping and draw order. `FCaneAffine` is available when a
consumer needs the complete sheared 2D transform.
