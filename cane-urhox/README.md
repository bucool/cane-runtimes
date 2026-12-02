# Cane for TapTap Maker

This Lua adapter plays Cane v2 JSON and `.cane2` exports in UrhoX. It uses the [Lua Core](../cane-lua/cane-core/README.md). Windows local verification used Maker 0.0.40 and UrhoX Runtime `20261030-1103-fefb855`.

## Install

1. Copy `../cane-lua/cane-core/cane.lua` and `../cane-lua/cane-core/cane/` into your Maker project's `scripts/`.
2. Copy the contents of this package's `scripts/` and `assets/` into the corresponding project directories.
3. Put your Cane export and atlas pages under `assets/`, preserving the exported paths. If the game uses selective build references, include these assets, `Shaders/Cane/` and `RenderPaths/Cane2D.xml` in its resource groups. The game can load the original files directly.

## Play a character

```lua
local Maker = require("cane_urhox")
local actor, asset, scene

function Start()
    scene = Scene()
    scene:CreateComponent("Octree")
    local node = scene:CreateChild("Camera")
    node.position = Vector3(0, 160, -100)
    local camera = node:CreateComponent("Camera")
    camera.orthographic = true
    camera.orthoSize = 450
    renderer:SetViewport(0, Maker.viewport(scene, camera))
    Maker.loadAsync("Actors/hero.cane2", function(loaded, err)
        if not loaded then print(err); return end
        asset = loaded
        actor = Maker.new(scene, asset)
        actor:play("walk", true)
    end)
    SubscribeToEvent("Update", "UpdateCharacter")
end

function UpdateCharacter(_, eventData)
    if actor then actor:update(eventData["TimeStep"]:GetFloat()) end
end
```

Use your character's animation name and camera framing. Use `Maker.load(path,options)` for installed or explicitly preloaded resources. `Maker.loadAsync(path,callback,options)` waits for the model and all atlas files through Maker's download cache. A locally available resource can complete synchronously. The callback receives the asset on success or `nil,error`. An optional `resolveTexture(info,index)` may return a Maker resource path or an existing `Image`. Loading multiple characters from the same asset shares its decoded data and texture pages.

## Drawing and game objects

`Maker.viewport(scene,camera)` provides a transparent unlit 2D viewport. The default sRGB working space retains the colors of the exported art. To integrate into a 3D viewport that composites in linear light, pass `{blendSpace="linear"}` when loading. Its exposure, lighting pipeline post-effects and display transform apply to the completed scene. Call `Maker.prepareViewport(viewport)` for a custom offscreen view that needs more than 256 ordered material batches.

For a UI portrait, assign the same viewport to a `Texture2D` render surface. Set a render-target size with `Graphics:GetRGBAFormat()`, call `surface:SetViewport(0, viewport)`, and queue the surface when the pose changes. Widgets can display the resulting texture through Maker's NanoVG image interface.

The adapter streams evaluated XY/UV data to shared native buffers and reuses topology while it stays the same. It honors atlas alpha association, separate minification/magnification, mip filters, wrapping, light/dark tint, clipping and all four blend modes. Texture images use UrhoX's normalized RGBA atlas upload. Replace a shared page with `asset:setTexture(index,imageOrPath)` and call `actor:sync()` to refresh immediately.

- `actor:play(name,loop,mixSeconds,track)` returns the entry. Use `actor.state` and `actor.skeleton` for all Core controls.
- Supply `beforeWorldUpdate`, `afterGeometryUpdate` or `onEvent` in the actor options. `actor:update(dt,editPose)` also accepts a one-frame pose edit between sampling and constraint solving. It returns the ordered events raised during that update when present.
- Parent scene objects to `actor:boneAnchor(name)`, `actor:slotAnchor(name,followAttachment)` or `actor:pointAnchor(slotName)`. The anchors inherit the character's evaluated transform, including shear and reflection. The slot anchor follows attachment visibility by default. A point anchor follows the selected point's position and angle. For an item that participates in slot tint, clipping and draw order, register a mesh or region with `actor.skeleton:addAttachment` and assign it with `setAttachment`.
- Use `actor.node` to place the character in the scene. Moving its node drives active physics. Call `actor:resetHostMotion()` after a teleport to start a fresh movement reference.
- Each actor owns its scene node, native mesh and anchors. Detach any game-owned children you want to keep before `actor:dispose()`. Dispose all actors using a shared asset before `asset:dispose()`.
