# Core integration

Link the CMake target `Cane::Core`. It builds with C and C++17 compilers and the C++ standard library;
it does not load engine objects, call a renderer or execute host callbacks.
Godot and Unreal use the same Core sources.

## Load and evaluate

The host reads files and loads textures. `cane::load(std::string_view)` reads
UTF-8 JSON from `.json` files; `cane::load(bytes, size)` also accepts UTF-8 bytes or a `.caneb` binary. Input storage can be
released after loading. Both return a `RuntimeAsset`, whose compiled `data` is
shared by independent instances. Texture metadata and resource-name tables remain
on the asset for the adapter.

```cpp
#include <cane/load.hpp>
#include <cane/skeleton.hpp>
#include <cane/state.hpp>

auto asset = cane::load(bytes.data(), bytes.size());
cane::Skeleton skeleton(asset.data);
cane::AnimationState state;
const auto index = asset.data->animation_names.at("walk");
auto track = state.set(0, asset.data->animations[index], true, 0.15);

// Each host frame:
state.update(delta_seconds);
state.apply(skeleton);
// Apply host pose edits here, before constraints.
skeleton.update_world(delta_seconds);
skeleton.update_geometry();
for (const auto* draw : skeleton.frame.draws) {
    // Upload final vertices, UVs, indices, light/dark tint, texture and blend mode.
}
for (const auto& event : state.events) {
    // Deliver events in order. The referenced animation is retained by event.entry.
}
state.events.clear();
```

`update_world` also accepts an explicit `PhysicsMode`. Zero elapsed time defaults
to pose evaluation; advancing time updates Physics. This distinction allows
paused redraws and host edits without advancing the simulation.

## Ownership and coordinates

Compiled data, geometry and animation objects are immutable and shared. A skeleton
owns its pose, constraints, physics state and reusable output buffers. An animation
state owns tracks, transitions and event clocks. Do not concurrently mutate one
instance; different instances can share the same immutable data.

Draw pointers and vertex/index views are borrowed until the next geometry update
or instance destruction. Copy them only when a consumer needs a persistent frame.
Rendering must not resample animations, solve constraints, rebuild UVs or compose
Core tint again. Texture transfer, blend-space choice, engine transforms and host
modulation belong to the adapter.

Core uses Y-up coordinates, degrees and double precision. Matrices are
`[a,b,c,d,x,y]`, mapping a point to `[a*px+c*py+x, b*px+d*py+y]`. Final GPU vertices
and UVs are floats. Bone pose channels are x, y, rotation, scaleX, scaleY, shearX,
shearY and inheritance. Access the constraint channels through
`SkeletonData::constraint_offsets`; slot channels start at `slot_offset`.

## Runtime changes and queries

- `TrackEntry` controls time, speed, alpha, ranges, loop/reverse/additive modes,
  transition curves and thresholds. `seek` controls event traversal separately.
  Entry handles remain owned by their shared pointers after leaving a track.
- `Skeleton::set_skins` accepts an ordered combination of skins, including runtime
  bindings and skin-dependent bones/constraints. `add_attachment` adds an
  instance-local immutable attachment. `region_attachment` prepares atlas geometry
  and UVs; shared `Geometry` pointers retain linked-mesh deformation identity.
- `frame.set_attachment(slot, -2)` restores the animated skin placeholder; -1
  hides it. Other indices select an attachment. Resolve/update the slot before
  editing its deformation buffer. Resample final geometry after host changes.
- `world`, `applied`, coordinate conversion, attachment vertices/points, bounds,
  hit tests, Path/Slider samples and transform-offset matching expose evaluated
  Core results. `frame.clipping` provides the final mask boundary for attachments
  mounted by an engine adapter.

The current C++ projection evaluates weighted geometry on the CPU. It does not
expose the optional TypeScript GPU-skinning bindings/shader generator; this is a
rendering-path difference, not a change to supported animation data or deformation.

Compressed `.caneb` files use Mark Adler’s puff decoder. The source distribution includes its [license notice](../cane-core/src/puff/puff.h).
