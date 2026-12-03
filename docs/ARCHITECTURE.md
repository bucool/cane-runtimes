# Runtime architecture

The TypeScript, C#, C++ and Lua Cores read the same exported [model and numeric buffers](../specification/runtime/RUNTIME.md). They implement the runtime independently of the editor and of each engine.

## Data and evaluation

Loading resolves names to indices and binds animation channels. Each character shares its compiled skeleton data and owns its pose, world matrices, track state and output buffers. A frame advances the tracks, applies animation, accepts host pose edits, solves the ordered bones and constraints, then evaluates geometry and tint. Events and queries use that evaluated state. Copy borrowed output when a game needs to retain an earlier frame.

## Engine integration

Engine adapters load textures, schedule updates, map coordinates and submit the Core's ordered output. They provide native scene or UI objects and integrate host resource lifetimes, picking and attachments as described by each engine guide. The C++ Core is linked into both the Godot GDExtension and the Unreal plugin. The Unity packages share the C# Core, and TapTap Maker loads the Lua Core directly.

The TypeScript Core can supply GPU skinning data for eligible meshes. The adapter uploads the prepared bindings and palette. CPU queries use the same evaluated matrices. See [evaluation and performance](PERFORMANCE.md) and [rendering color spaces](RENDER_COLOR_SPACES.md).
