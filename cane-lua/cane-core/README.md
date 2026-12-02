# Cane Lua Core

Copy `cane.lua` and the `cane/` directory into a Lua 5.4 module search path. The Core uses standard Lua numbers, bit operations and `string.pack`. The same entry point accepts a binary string, v2 JSON text or a decoded v2 document.

```lua
local cane = require("cane")
local data = cane.load(bytes)
local character = cane.Skeleton.new(data)
local state = cane.AnimationState.new()
state:set(1, data.animations[data.animationNames.walk], true)

local function update(seconds)
    state:update(seconds)
    state:apply(character)
    character:updateWorld(seconds)
    local draws = character:updateGeometry()
    return draws, state:drain()
end
```

Share loaded data across characters. Each character owns its pose, physics, active skins, geometry, deformation and playback state. Numeric results in `character.frame` are borrowed until the next evaluation. Draws are in authoring order. Use `vertexCount` and `indexCount` when reading clipped buffers.

## Playback and controls

- Tracks, bones, slots, attachments, skins and textures use Lua indices starting at 1. Export IDs and names resolve through lookups such as `data.boneIds`, `data.slotNames` and `data.animationNames`. Mesh triangle indices and weighted influence offsets retain their GPU zero-based representation.
- `state:set(track,animation,loop,mixSeconds)` replaces a track. `state:add(track,animation,loop,delay,mixSeconds)` queues an entry. Pass `nil` as the animation for an empty mix. Use `current`, `queued`, `removeQueued` and `clear` to inspect or control a track.
- Each returned entry exposes `alpha`, `additive`, `speed`, `rangeStart`, `rangeEnd`, `reverse`, `loop`, mixing and attachment thresholds, and `seek(time,emitEvents)`. Set `mixCurve` to a `cane.timeline(keys)` for a custom transition. `state:drain()` returns ordered lifecycle and keyed events, including audio metadata.
- Edit `character.pose` between state application and world evaluation for continuous game control. Each bone occupies eight channels in the sequence X, Y, rotation in degrees, scale X/Y, shear X/Y and inheritance. The first channel of bone `i` is `(i-1)*8+1`. Each constraint has its own `offset`. `character:applied()` returns the resolved local pose after constraints.
- `localToWorld` and `worldToLocal` convert points. `cane.boneLocalForWorld(parentMatrix,worldMatrix,referencePose)` recovers local controls. Matrices are `{a,b,c,d,x,y}`. `pathPoints`, `pathExtent`, `pathSampleAt`, `sliderSample` and `matchedTransformOffsets` expose evaluated constraints. `updateWorld(seconds,mode)` accepts `"reset"`, `"pose"`, `"update"` and `"none"`. Host physics controls include `wind`, `gravity`, `physicsTranslate`, `physicsRotate` and `physicsReset`.
- `setSkins({nameOrIndex,...})` composes skins. Each host skin can supply a table with `bindings`, `bones` and `constraints`. Bindings map `data.slotKeys[slot][keyName]` to an attachment index. `addAttachment(attachment)` registers an instance-local mesh, point, path, clip or bounding shape. `setAttachment(slot,nil)` follows the skin, `0` hides the slot and a positive value selects that attachment. `deform(slot)` returns writable local offsets for the active geometry.
- `cane.geometry(positions,starts,bones,weights)` creates geometry. Unweighted meshes supply only XY pairs. Weighted meshes supply a zero-based cumulative offset per vertex plus one final offset, and parallel one-based bones, weights and bone-local XY pairs per influence. `cane.regionAttachment(name,atlasRegion,...)` creates a trimmed or rotated region. Linked meshes share the same geometry table.
- Read final world vertices, UVs, light/dark tint, texture, blend and indices from `character.frame.draws`. `frame:bounds(slot)`, `frame:contains(slot,x,y)` and `frame:intersect(slot,ax,ay,bx,by)` query visible geometry. `frame:clipping(slot,before)` returns the active clipping boundary. `character:point(slot)` reads an active point. `attachmentVertices` and `point(slot,attachment)` also work on explicitly selected base geometry.

The [v2 format and evaluation contract](../../specification/runtime/RUNTIME_V2.md) defines individual channel units, constraint options, skin activation, sequence modes and event semantics.
