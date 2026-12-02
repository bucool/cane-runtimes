# @cane-runtime/core-v2

**English** | [简体中文](README.zh-CN.md)

Renderer-neutral TypeScript animation kernel, rebuilt around shared indexed data and
instance-owned state. The old Runtime API and evaluator are removed. This working tree
uses the replacement v2 contract; existing published v1 packages are unchanged.

The target is the capability set of official Spine 4.3.13, described in the
[new contract](../../specification/runtime/RUNTIME_V2.md). Historical v1 specification
locks and fixture results do not certify this implementation.

The current kernel separates shared numeric `SkeletonData` from each `Skeleton` pose,
world matrices and buffers. Exported curves share one prepared f64 pool, with a parametric
cubic per authored interval, read directly without load-time coefficient copies.
Bone/constraint dependencies compile
into an update schedule. Animation tracks bind scalar channels when their structure
changes, and transitions mix those channels without constructing endpoint poses.
Geometry writes weighted or unweighted final vertices into caller-owned float32 buffers.
World constraints recover local transforms only before a subsequent local read or parent
change. `skeleton.applied` resolves remaining local values without another world solve.

Slider attachment effects keep input deformation separate from applied deformation
only for affected slots. Edit input with `frame.deform(slot)`; inspect final state
through `frame.slots` and `frame.appliedOrder`. `frame.bounds`, `containsPoint` and
`intersectSegment` read final geometry, including clipping, without resampling.

`updateGeometry()` eagerly produces CPU vertices. An adapter may pass a positive
influence limit to request `draw.skinning` for undeformed, unclipped meshes. Core
provides immutable binding attributes, the evaluated matrix palette and `skinningShader`
GLSL math. Reading `draw.vertices` or a query still materializes the exact CPU result
from that frame's matrix snapshot. GPU arithmetic uses device float precision;
unsupported layouts, clipping and deformation keep the CPU path. Exports are unchanged.

```ts
import { Animation, AnimationState, BoneChannel, Skeleton, SkeletonData, Timeline } from "@cane-runtime/core-v2";

const idle = new Animation("idle", [new Timeline(BoneChannel.Rotation, [
  { time: 0, value: -15 }, { time: 1, value: 15 },
], "angle")]);
const data = new SkeletonData([{ name: "root", parent: -1 }], [idle]);
const skeleton = new Skeleton(data);
const state = new AnimationState();
state.set(0, idle, true);

state.update(1 / 60);
state.apply(skeleton);
// Apply host pose controls here, before constraints and world evaluation.
skeleton.updateWorld();
```

`load(input)` accepts v2 JSON, a `RuntimeDocument`, or binary bytes and returns a
fully compiled asset. Hosts that need to overlap resource I/O can call `decode(input)`
first, read `document.model.textures`, and pass the same document to `load` for
validation and model construction. Dense binary tables remain typed views over the input;
losslessly packed buffers expand once. JSON exports retain named model fields and
carry the same lossless numeric blocks as Base64 strings. Programmatic documents
can also supply plain or typed numeric arrays. JSON texture metadata is available
before numeric blocks expand, so texture I/O can overlap model preparation.
The exporter writes texture metadata first; the Pixi loader also overlaps image
requests with the remainder of the JSON download when a response stream is available.
`decode` alone does not validate the complete model.

`Timeline` also accepts packed `Float64Array` keys: seven numbers per key, in the order
`time, value, curveKind, x1, y1, x2, y2`. Curve kinds are 0 (linear), 1 (stepped),
2 (normalized controls), and 3 (value offsets from the corresponding endpoints).
This programmatic input must contain complete keys in nondecreasing time order.
Serialized exports instead contain prepared timeline slices validated by `load`.
`Key[]` construction remains supported. Compilation neither changes nor retains source keys.
Regenerate earlier development runtime exports, including array-based JSON. Native
projects are unchanged. Account for transfer bytes when comparing network loading,
separately from CPU parsing.

Compiled inputs use parent-first indices and valid bound channel offsets. Serialized
input validation and format compilation belong at the loading boundary, not in frame
loops. Shared data must not be mutated while instances are evaluating it. Instance
arrays are borrowed until the next evaluation; copy them explicitly to retain a snapshot.

Tracks, transitions, events, IK, Transform, Slider, Path, Physics, attachments, clipping,
animated deformation, composite skins, sequences and draw order are covered by the new
capability tests. The v2 loader accepts JSON or `.cane2`; the native editor compiler
emits the same indexed representation. Independent Rust/TypeScript comparisons include
combined constraints and real exported animations. See each adapter guide for its
renderer and tooling support boundary. Numerical differences from Spine, including
path arc sampling and Physics stepping, are explicit in the new contract.
