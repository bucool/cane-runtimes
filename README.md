# Cane Runtimes

**English** | [简体中文](README.zh-CN.md)

Play skeletal animations exported by the Cane editor as UTF-8 `.json` or binary `.caneb` files with their atlas pages. The editor opens `project.cane`. Games load the exported skeleton file, for example `Hero.caneb`. Each language Core evaluates the animation. Each engine adapter displays the result using the engine's own rendering and resource APIs.

| Language Core | Engine adapters |
| --- | --- |
| [TypeScript](cane-ts/cane-core/README.md) | [PixiJS](cane-pixi-v8/README.md), [Three.js](cane-three/README.md), [Cocos Creator](cane-cocos-3.8.8/README.md), [LayaAir](cane-layaair-3.4.1/README.md) |
| [C#](cane-csharp/cane-core/README.md) | [Unity 6](cane-unity/README.md) and [Unity 2022.3](cane-unity2022/README.md), with optional [URP](cane-unity-urp/README.md), [UI Toolkit](cane-unity-uitoolkit/README.md) and [Addressables](cane-unity-addressables/README.md) |
| [C++](cane-cpp/docs/CORE.md) | [Godot](cane-godot/README.md), [Unreal Engine](cane-unreal/README.md) |
| [Lua](cane-lua/cane-core/README.md) | [TapTap Maker / UrhoX](cane-urhox/README.md) |

## Install from source

- **TypeScript**. Install the workspace with `pnpm install --frozen-lockfile`. All four adapters share `@cane-runtime/core`. The engine guides cover npm tarballs, browser bundles and engine extensions.
- **Unity**. In Package Manager, add `cane-csharp/cane-core/package.json` from disk, followed by `cane-unity/package.json`. Install the optional packages your project uses.
- **Godot and Unreal Engine**. Build the C++ Core for your target. Godot loads the GDExtension, while Unreal links the Core from its `Cane` plugin. Follow the engine guide for library placement.
- **TapTap Maker**. Copy the Lua modules, UrhoX scripts and render assets into the corresponding directories of your game.

Language and engine directories are siblings at the repository root. Projects that reference earlier local engine paths can run `node restore-install-paths.mjs` in their checkout.

See [source builds](docs/BUILDING.md), [engine support](docs/COMPATIBILITY.md) and the [runtime and file format specification](specification/README.md).

## License

Cane Runtimes is licensed under the [MIT License](LICENSE). Third-party components retain their own licenses. See the notices for [puff](cane-cpp/cane-core/src/puff/puff.h) and [godot-cpp](cane-godot/THIRD_PARTY.md).
