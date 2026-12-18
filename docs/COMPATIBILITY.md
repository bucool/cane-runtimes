# Engine support

All adapters read `.json` and `.caneb` animations and the exported atlas pages. Asset paths remain relative to the export. Engine APIs, coordinate systems and rendering capabilities are documented per adapter.

| Engine | Integration |
| --- | --- |
| [PixiJS 8.18.1](../cane-pixi-v8/README.md) | WebGL 1 (gamma), WebGL 2 and WebGPU. Canvas2D has reduced color support. |
| [Three.js r184](../cane-three/README.md) | WebGLRenderer, native scene meshes and materials, bone and slot objects. |
| [Cocos Creator 3.8.8](../cane-cocos-3.8.8/README.md) | Prefab import, scene and UI rendering, WebGL2, WebGPU and Windows native GLES3. |
| [LayaAir 3.4.1](../cane-layaair-3.4.1/README.md) | Programmatic scene and UI rendering. The guide covers the WebGL2 profile. |
| [Unity 6000.3](../cane-unity/README.md) | MeshRenderer and Canvas with optional URP, UI Toolkit and Addressables packages. |
| [Unity 2022.3 LTS](../cane-unity2022/README.md) | Shares the C# Core and scene player. The 2022 package adds UI Toolkit and optional URP 14 and Addressables integrations. |
| [Godot 4.5](../cane-godot/README.md) | GDExtension, scene and Control nodes. The source targets Godot 4.5.2 on Windows x64. Match platform and precision when building for another host. |
| [Unreal Engine 5.8](../cane-unreal/README.md) | Scene and UMG rendering, Blueprint controls and an editor import module. The documented platform is Windows x64. |
| [TapTap Maker / UrhoX](../cane-urhox/README.md) | Lua 5.4, native scene meshes, resource loading and game-object mounts. |

The TypeScript adapters use `@cane-runtime/core`. Unity uses its native C# Core, Godot and Unreal link the C++ Core, and TapTap Maker uses the Lua Core. The [contract](../specification/runtime/RUNTIME.md) describes shared math, file layout and animation semantics.
