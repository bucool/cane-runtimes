# Evaluation, ownership and performance

This guide describes the TypeScript Core and its PixiJS and Cocos adapters.
C# and Unity have
their own [performance guide](../cane-csharp/docs/PERFORMANCE.md).

## Core data flow

`SkeletonData` holds shared numeric data, compiled curves, channel plans and a bone /
constraint dependency schedule. Each `Skeleton` owns its pose, world matrices, track
state and mutable geometry. Loading resolves names and indices once. The ordinary
frame does not rebuild a dependency graph or intermediate endpoint poses.

`AnimationState.update()` advances tracks and events; `apply(skeleton)` writes sampled
channels. Hosts can then change pose controls before `skeleton.updateWorld()`. Final
geometry is evaluated once and borrowed by the renderer. `Cane.update()` performs this
sequence; `refresh()` only projects the existing output. Do not run both an automatic
ticker and a separate manual update for the same instance.

Curves use prepared parametric cubic coefficients, one interval per authored segment;
linear/stepped timelines use a compact two-value layout. Monotone curves use a short
Halley solve, with bracketed Newton/bisection for flat tangents and backtracking time handles.
The bracketed fallback is a separate function so the ordinary sampling loop stays small
enough for JavaScript engine inlining; both paths keep the same convergence tolerance.
World constraints defer local-transform recovery until another constraint
reads it or a parent changes. Reading `skeleton.applied` resolves pending local values
without another world solve. Path alignment uses its evaluated direction vector;
public angle queries perform angle conversion when requested.

Final arrays are reused until the next evaluation. Copy only data that must outlive
that evaluation. Deform/clipping/sequence buffers grow when needed; untouched
attachments share empty storage. This is buffer reuse, not a guarantee of zero JavaScript
allocation: events, transitions, topology changes and host-created resources can allocate.
There is no strict/performance mode or legacy evaluator in the replacement Core.

## PixiJS rendering

One ordinary character uses one container and a batched view. Slot objects split the
draw list at their insertion boundaries. The adapter borrows final positions, UVs,
indices, colors and draw order; it does not sample, solve constraints or skin vertices.

The WebGL2/WebGPU batcher packs one-color vertices into 24 bytes and two-color vertices
into 28 bytes, including texture/alpha/color flags. Compatible adjacent draws share
Pixi batches. Clipping and foreign slot objects can introduce extra masks or batches.
Gamma blending uses the normal destination; linear blending needs an additional float
composition pass. Canvas2D has a narrower color contract, described in the
[Pixi guide](../cane-pixi-v8/README.md#rendering-and-slot-objects).

## Cocos rendering

`CaneSkeleton.advance()` applies animation, host pose edits, constraints and final
geometry once. Rendering uploads those final arrays into reusable Cocos buffers;
it does not evaluate animation. With `autoUpdate` enabled, `lateUpdate()` advances
the character. Disable it before taking over updates from game code.

Adjacent compatible draws share buffers and materials; slot objects split their
draw ranges. Positions, UVs and indices refresh from Core output every frame.
Unchanged color spans retain their uploaded values. Oversized draws split at
triangle boundaries. Prefab instances share compiled data, textures and materials
while keeping independent animation state.

Gamma uses ordinary Cocos rendering. Optional Linear integration includes the
existing destination and adds floating-point composition passes, so compare both
runtimes using the same color profile. Measure a published application against an
identical empty engine build when reporting the runtime's incremental size. Count
the full Core, adapter, effects and required engine dependencies, and report the
animation/texture bundle separately. Browser timings do not establish native
performance.

## Measure separate costs

Measure full update plus renderer submission and GPU completion, using the same Pixi
version, backend, texture bytes, resolution and equivalent workload. Warm both runtimes,
alternate measurement order, repeat batches, and run A/A controls to estimate noise.
Include ordinary playback, layering, many instances and combined constraints; one
Spineboy animation is insufficient. Native Rust CPU time is a separate measurement.

Report download, decoding, texture initialization and first render separately. The
indexed binary retains typed views for dense buffers; packed geometry
buffers expand once. The authoring compiler
prepares the complete curve tables before export. Loading validates the indexed slices
in a shared f64 pool. Fixed records avoid generic object-shape decoding; curve predictions
expand once into bit-identical prepared coefficients. Repeated tables are copied locally,
and no curve compilation is deferred to the first animation frame.
There is no lazy compilation or asset cache in this path. Programmatic Timeline inputs
still use the curve compiler when the host explicitly constructs new animations.

Prepared tables expand in memory; their storage encoding retains exact values with
shared times, repeated tables and compact curve predictions. Measure both raw resource
bytes and HTTP-compressed transfers, alongside CPU loading and end-to-end requests.
Faster parsing alone does not establish faster loading over every network.

Core exposes decoding separately from validation and model construction. The Pixi
loader reads the response body while Assets initializes, starts texture requests from
the decoded tables, and yields once before constructing the complete asset. Its scoped
texture parser uses native asynchronous image decoding without starting Pixi image
workers. The load promise includes every animation and texture. Runtime package size
and exported animation file size are separate measurements.

For cold-loading comparisons, use fresh asset caches, rotate runtime order, and
state whether library download and renderer initialization are inside the timer.
Also identify each image decoding path: an official default loader and a tuned
loader can have different startup costs even with identical PNGs. CPU parsing alone
and request-to-render latency answer different questions.

Memory comparisons must state instance count, shared asset ownership and whether they
include ArrayBuffers, native images and GPU resources. Bundle comparisons include the
full Core plus renderer adapter, externalize the same engine, and record minifier,
gzip settings, hashes and both raw/gzip sizes.
